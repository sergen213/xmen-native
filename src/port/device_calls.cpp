#include "port/device_calls.h"
#include "runtime/internal.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <format>
#include <mutex>
#include <set>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

namespace xmn::port {
using namespace guest;
namespace {
struct Slot { uint32_t index, arguments; const char* name; bool of_buffer = false; }; // arguments without the object itself
constexpr Slot kSlots[] = { // IDirect3DDevice9
    {21, 3, "SetGammaRamp"}, {43, 6, "Clear"}, {44, 2, "SetTransform"}, {47, 1, "SetViewport"}, {49, 1, "SetMaterial"}, {51, 2, "SetLight"}, {53, 2, "LightEnable"}, {57, 2, "SetRenderState"}, {65, 2, "SetTexture"},
    {67, 3, "SetTextureStageState"}, {69, 3, "SetSamplerState"}, {81, 3, "DrawPrimitive"}, {82, 6, "DrawIndexedPrimitive"}, {83, 4, "DrawPrimitiveUP"}, {84, 8, "DrawIndexedPrimitiveUP"},
    {87, 1, "SetVertexDeclaration"}, {89, 1, "SetFVF"}, {92, 1, "SetVertexShader"}, {94, 3, "SetVertexShaderConstantF"}, {96, 3, "SetVertexShaderConstantI"}, {98, 3, "SetVertexShaderConstantB"},
    {100, 4, "SetStreamSource"}, {104, 1, "SetIndices"}, {107, 1, "SetPixelShader"}, {109, 3, "SetPixelShaderConstantF"}, {111, 3, "SetPixelShaderConstantI"}, {113, 3, "SetPixelShaderConstantB"},
    {26, 6, "CreateVertexBuffer"}, {27, 6, "CreateIndexBuffer"},
    // IDirect3DVertexBuffer9 and IDirect3DIndexBuffer9 begin alike
    {1, 0, "Buffer.AddRef", true}, {2, 0, "Buffer.Release", true}, {11, 4, "Buffer.Lock", true}, {12, 0, "Buffer.Unlock", true},
};
constexpr uint32_t kGetDesc = 13;
constexpr uint32_t kMethods = 119, kMost = 8, kUndefined = 0x7fedcba9; // the last one as in port.cpp
constexpr uint32_t kNoArgument = ~0u;
struct Data { uint32_t argument; std::vector<uint8_t> bytes; };
struct Record {
    const Slot* slot;
    std::array<uint32_t, kMost> arguments{};
    std::vector<Data> data;
    addr buffer = 0;                                       // of which it is a method
    uint32_t at = 0;                                       // Unlock: where the data lies in the buffer. Release: 1 for the last one. Create: 1 if the heap was another one
    // Arguments, with 0 or 1 for a pointer to data, then the data.
    std::vector<uint32_t> words() const {
        std::vector<uint32_t> w(arguments.begin(), arguments.begin() + slot->arguments);
        if (buffer || at) w.insert(w.end(), {buffer, at});
        for (const Data& d : data) {
            if (d.argument != kNoArgument) w[d.argument] = 1;
            const size_t at = w.size();
            w.resize(at + (d.bytes.size() + 3) / 4);
            if (!d.bytes.empty()) std::memcpy(&w[at], d.bytes.data(), d.bytes.size());
        }
        return w;
    }
};
using List = std::vector<Record>;
addr g_place = 0, g_device = 0, g_real = 0, g_table = 0, g_room = 0;
uint32_t g_room_bytes = 0, g_thread = 0;
List g_original, g_native, g_again;
std::array<std::string, std::size(kSlots)> g_names;        // of the calls: their own memory, so that no other name is the same pointer
List* g_list = nullptr;                                    // where calls go; null: to the device
std::set<std::pair<size_t, size_t>> g_excused;             // call and word

uint32_t vertices(uint32_t type, uint32_t primitives) {
    switch (type) {
    case 1: return primitives;
    case 2: return primitives * 2;
    case 3: return primitives + 1;
    case 4: return primitives * 3;
    default: return primitives + 2;
    }
}
// Which arguments point to data, and how much of it.
template <class F> void each_pointer(uint32_t slot, const uint32_t* a, F f) {
    switch (slot) {
    case 21: f(2, 3 * 256 * 2); break;
    case 43: f(1, a[0] * 16); break;
    case 44: f(1, 64); break;
    case 47: f(0, 24); break;
    case 49: f(0, 68); break;
    case 51: f(1, 104); break;
    case 83: f(2, vertices(a[0], a[1]) * a[3]); break;
    case 84:
        f(4, vertices(a[0], a[3]) * (a[5] == 101 ? 2 : 4));  // D3DFMT_INDEX16
        f(6, (a[1] + a[2]) * a[7]);
        break;
    case 94: case 96: case 109: case 111: f(1, a[2] * 16); break;
    case 98: case 113: f(1, a[2] * 4); break;
    }
}
bool g_sends = false;                                      // calls of the device that we make ourselves
uint32_t send(addr method, std::span<const uint32_t> stack) {
    CpuState f{};
    const bool outer = std::exchange(g_sends, current_thread_id() == g_thread);
    run_guest(method, f, stack);
    g_sends = outer;
    return f.r.eax;
}
const Slot* slot_named(const char* name) {
    const auto n = std::ranges::find_if(g_names, [name](const std::string& s) { return s.data() == name; });
    return n == g_names.end() ? nullptr : &kSlots[n - g_names.begin()];
}
// ---- buffers ----------------------------------------------------------------------------------------------------------------------
// A buffer of our device keeps one piece of guest memory for its whole life, and its count of users is in guest memory, too. So a comparison sees
// and restores both by itself. What the device keeps elsewhere are the locks and the buffer itself: while a comparison runs, locks are only
// written down, a buffer whose last user has gone stays until the end, and what the original creates is handed to the new function as well.
constexpr uint32_t kInvalidCall = 0x8876086c, kNoMemory = 0x8876017c, kReadOnly = 0x10;
struct Locks { uint32_t open = 0, low = ~0u, high = 0; };  // the bytes that they may change
struct Known : Locks { addr memory = 0; uint32_t size = 0; };
std::mutex g_mutex;                                        // for the next one: levels are loaded by another thread
std::unordered_map<addr, Known> g_known;                   // buffers whose locks we have seen
std::unordered_map<addr, Known> g_run, g_first;            // as the running function sees them; as the original left them
struct Created { HeapMark before, after; uint32_t result; addr object, memory; std::vector<uint8_t> object_bytes, memory_header; };
std::vector<Created> g_created;
size_t g_creates = 0;                                      // of the running function
struct Table { addr at; std::array<addr, 13> real; };
std::vector<Table> g_tables;                               // of vertex and index buffers, once they hold our methods
std::set<addr> g_new_tables;                               // from now on, but not in the middle of a comparison
std::array<addr, std::size(kSlots)> g_thunks{};
addr g_scratch = 0;                                        // for answers; always 0 between two calls
constexpr uint32_t kHeapHeader = 16;

const Table* table_of(addr buffer) {
    const auto t = std::ranges::find(g_tables, ref<addr>(buffer), &Table::at);
    return t == g_tables.end() ? nullptr : &*t;
}
addr method(addr buffer, uint32_t index) { const Table* const t = table_of(buffer); return t && index < t->real.size() ? t->real[index] : ref<addr>(ref<addr>(buffer) + index * 4); }
void measure(addr buffer, Known& k) {
    constexpr uint32_t kSizeWord = 4;
    send(method(buffer, kGetDesc), std::array{buffer, g_scratch});
    k.size = ref<uint32_t>(g_scratch + kSizeWord * 4);
    std::memset(ptr(g_scratch), 0, 32);
    send(method(buffer, 11), std::array{buffer, 0u, 0u, g_scratch, kReadOnly}); // changes nothing, even if it is locked now
    k.memory = ref<addr>(g_scratch);
    ref<addr>(g_scratch) = 0;
    send(method(buffer, 12), std::array{buffer});
}
void lock(Known& k, const uint32_t* a) {
    ++k.open;
    if (a[3] & kReadOnly) return;
    k.low = std::min(k.low, a[0]);
    k.high = std::max(k.high, a[1] && a[1] <= k.size - a[0] ? a[0] + a[1] : k.size);
}
bool unlock(Known& k) { return k.open && --k.open == 0 && k.low < k.high; } // true: the device takes the bytes
void pass_buffer_call(Call& c, const Slot& s) {
    const addr buffer = c.args[0];
    c.r.eax = send(method(buffer, s.index), {c.args, s.arguments + 1});
    std::lock_guard l(g_mutex);
    if (s.index == 2 && !c.r.eax) g_known.erase(buffer);
    if (s.index != 11 && s.index != 12) return;
    if (c.r.eax) return;
    Known& k = g_known[buffer];
    if (s.index == 12) { if (unlock(k)) k = {{}, k.memory, k.size}; return; }
    if (!k.size) measure(buffer, k);
    lock(k, c.args + 1);
}
void on_buffer_call(Call& c) {
    const Slot* const s = slot_named(c.name);
    const addr buffer = c.args[0];
    if (!g_list || current_thread_id() != g_thread) { pass_buffer_call(c, *s); return; }
    Record r{s, {}, {}, buffer};
    std::copy_n(c.args + 1, s->arguments, r.arguments.begin());
    uint32_t& users = ref<ComObject>(buffer).refs;
    if (s->index == 1) c.r.eax = ++users;
    if (s->index == 2) { c.r.eax = users ? --users : 0; r.at = !users; }
    if (s->index == 11 || s->index == 12) {
        const auto [state, is_new] = g_run.try_emplace(buffer);
        Known& k = state->second;
        if (is_new) {
            std::lock_guard l(g_mutex);
            const auto known = g_known.find(buffer);
            if (known != g_known.end()) k = known->second;
            else if (s->index == 12) k.open = ~0u;         // locked before we looked: nobody knows how
        }
        if (k.open == ~0u) {
            g_run.erase(buffer);
            device_calls::end_comparison(s->name);
            pass_buffer_call(c, *s);
            return;
        }
        if (!k.size) measure(buffer, k);
        if (s->index == 11) {
            r.arguments[2] = r.arguments[2] != 0;
            if (!c.args[3] || c.args[1] > k.size) c.r.eax = kInvalidCall;
            else {
                lock(k, c.args + 1);
                ref<addr>(c.args[3]) = k.memory + c.args[1];
                c.r.eax = 0;
            }
        } else {
            c.r.eax = k.open ? 0 : kInvalidCall;
            if (unlock(k)) {
                const uint8_t* const memory = ptr<uint8_t>(k.memory);
                r.data.push_back({kNoArgument, {memory + k.low, memory + k.high}});
                r.at = k.low;
                k = {{}, k.memory, k.size};
            }
        }
    }
    g_list->push_back(std::move(r));
}
bool same_heap(const HeapMark& a, const HeapMark& b) { return std::equal(std::begin(a.free), std::end(a.free), b.free) && a.bump == b.bump && a.bump_end == b.bump_end; }
void create(Call& c, const Slot& s) {
    Record r{&s, {}, {}};
    std::copy_n(c.args + 1, s.arguments, r.arguments.begin());
    r.arguments[4] = r.arguments[4] != 0;
    const addr out = c.args[5];
    if (g_list == &g_original) {
        Created n{mark_heap(), {}, 0, 0, 0, {}, {}};
        n.result = c.r.eax = send(ref<addr>(g_real + s.index * 4), {c.args, s.arguments + 1});
        if (!g_list) return;                               // the heap had to grow, and that ended the comparison
        n.after = mark_heap();
        if (!n.result) {
            n.object = ref<addr>(out);
            Known k;
            measure(n.object, k);
            n.memory = k.memory;
            const uint8_t* const o = ptr<uint8_t>(n.object - kHeapHeader), * const m = ptr<uint8_t>(n.memory - kHeapHeader);
            n.object_bytes = {o, o + kHeapHeader + sizeof(ComObject)};
            n.memory_header = {m, m + kHeapHeader};
            g_run[n.object] = k;
            if (!table_of(n.object)) g_new_tables.insert(ref<addr>(n.object));
        }
        g_created.push_back(std::move(n));
    } else {
        const bool too_many = g_creates >= g_created.size();
        const Created* const n = too_many ? nullptr : &g_created[g_creates++];
        r.at = !n || !same_heap(n->before, mark_heap());   // a difference: it would lie at another place
        c.r.eax = n ? n->result : kNoMemory;
        ref<addr>(out) = n ? n->object : 0;
        if (n) restore_heap(n->after);
        if (n && n->object) {                              // as new: all this has been restored since
            std::memcpy(ptr(n->object - kHeapHeader), n->object_bytes.data(), n->object_bytes.size());
            std::memcpy(ptr(n->memory - kHeapHeader), n->memory_header.data(), n->memory_header.size());
            const Known k{{}, n->memory, uint32_t(alloc_size(n->memory))};
            std::memset(ptr(k.memory), 0, k.size);
            g_run[n->object] = k;
        }
    }
    g_list->push_back(std::move(r));
}
void replay_buffer_call(const Record& r, std::unordered_map<addr, std::vector<uint8_t>>& finally) {
    const auto call = [&](std::initializer_list<uint32_t> stack) { send(method(r.buffer, r.slot->index), stack); };
    switch (r.slot->index) {
    case 2:
        if (!r.at) break;                                  // the count is right already
        ref<ComObject>(r.buffer).refs = 1;
        call({r.buffer});
        g_first.erase(r.buffer);
        finally.erase(r.buffer);
        { std::lock_guard l(g_mutex); g_known.erase(r.buffer); }
        break;
    case 11:
        call({r.buffer, r.arguments[0], r.arguments[1], r.arguments[2] ? g_scratch : 0, r.arguments[3]});
        ref<addr>(g_scratch) = 0;
        break;
    case 12:
        if (!r.data.empty()) {                             // what it held at that moment; at the end it gets its last contents again
            const Known& k = g_first[r.buffer];
            uint8_t* const memory = ptr<uint8_t>(k.memory);
            finally.try_emplace(r.buffer, memory, memory + k.size);
            std::ranges::copy(r.data[0].bytes, memory + r.at);
        }
        call({r.buffer});
        break;
    }
}
void take_tables() {
    for (const addr at : g_new_tables) {
        Table t{at, {}};
        std::memcpy(t.real.data(), ptr(at), sizeof t.real);
        for (size_t i = 0; i < std::size(kSlots); ++i) if (kSlots[i].of_buffer) ref<addr>(at + kSlots[i].index * 4) = g_thunks[i];
        g_tables.push_back(t);
    }
    g_new_tables.clear();
}

void on_call(Call& c) {
    const Slot* const s = slot_named(c.name);
    if (!g_list || current_thread_id() != g_thread) { c.r.eax = send(ref<addr>(g_real + s->index * 4), {c.args, s->arguments + 1}); return; }
    if (s->index == 26 || s->index == 27) { create(c, *s); return; }
    Record r{s, {}, {}};
    std::copy_n(c.args + 1, s->arguments, r.arguments.begin());
    each_pointer(s->index, c.args + 1, [&](uint32_t argument, uint32_t bytes) {
        const addr from = r.arguments[argument];
        if (from) r.data.push_back({argument, {ptr<uint8_t>(from), ptr<uint8_t>(from) + bytes}});
    });
    g_list->push_back(std::move(r));
    c.r.eax = 0;                                           // S_OK
}
void replay(const Record& r) {
    std::array<uint32_t, kMost + 1> stack{g_device};
    std::copy(r.arguments.begin(), r.arguments.end(), stack.begin() + 1);
    uint32_t bytes = 0;
    for (const Data& d : r.data) bytes += (uint32_t(d.bytes.size()) + 15) & ~15u;
    if (bytes > g_room_bytes) { g_room_bytes = bytes * 2; g_room = alloc(g_room_bytes); }
    addr to = g_room;
    for (const Data& d : r.data) {
        if (!d.bytes.empty()) std::memcpy(ptr(to), d.bytes.data(), d.bytes.size());
        stack[d.argument + 1] = to;
        to += (uint32_t(d.bytes.size()) + 15) & ~15u;
    }
    send(ref<addr>(g_real + r.slot->index * 4), {stack.data(), r.slot->arguments + 1});
}
std::string text(const Record& r) {
    constexpr size_t kShown = 12;
    const std::vector<uint32_t> words = r.words();
    std::string s = std::string(r.slot->name) + "(";
    for (size_t i = 0; i < std::min(words.size(), kShown); ++i) s += std::format("{}{:x}", i ? " " : "", words[i]);
    return s + (words.size() > kShown ? " ...)" : ")");
}
} // namespace

void compare_device_calls(addr place) {
    g_place = place;
    if (!place) {
        for (const Table& t : g_tables) std::memcpy(ptr(t.at), t.real.data(), sizeof t.real);
        g_tables.clear();
        g_known.clear();
    }
    if (g_table || !place) return;
    g_table = alloc(kMethods * 4);
    g_scratch = alloc(32);
}

namespace device_calls {
void begin() {
    g_original.clear();
    g_native.clear();
    g_excused.clear();
    g_created.clear();
    g_run.clear();
    g_device = g_place ? ref<addr>(g_place) : 0;
    if (!g_device) return;
    if (!g_thunks[0]) for (size_t i = 0; i < g_thunks.size(); ++i)
        g_thunks[i] = make_thunk((g_names[i] = kSlots[i].name).data(), kSlots[i].of_buffer ? &on_buffer_call : &on_call, (kSlots[i].arguments + 1) * 4);
    g_real = ref<addr>(g_device);
    std::memcpy(ptr(g_table), ptr(g_real), kMethods * 4);
    for (size_t i = 0; i < g_thunks.size(); ++i) if (!kSlots[i].of_buffer) ref<addr>(g_table + kSlots[i].index * 4) = g_thunks[i];
    ref<addr>(g_device) = g_table;
    g_thread = current_thread_id();
    g_list = &g_original;
}
void second() {
    if (!g_list) return;
    g_list = &g_native;
    g_first = std::exchange(g_run, {});
    g_creates = 0;
}
void again() {
    if (!g_list) return;
    g_again.clear();
    g_list = &g_again;
    g_run.clear();
    g_creates = 0;
}
uint32_t excuse() {
    uint32_t bytes = 0;
    if (g_again.size() != g_original.size()) return 0;
    for (size_t i = 0; i < g_original.size(); ++i) {
        const auto a = g_original[i].words(), b = g_again[i].words();
        if (g_original[i].slot != g_again[i].slot || a.size() != b.size()) return bytes;
        for (size_t k = 0; k < a.size(); ++k) if (a[k] != b[k] && g_excused.emplace(i, k).second) bytes += 4;
    }
    return bytes;
}
std::optional<std::string> difference() {
    for (size_t i = 0; i < std::max(g_original.size(), g_native.size()); ++i) {
        if (i >= g_native.size()) return std::format("device call {} is missing: {}", i + 1, text(g_original[i]));
        if (i >= g_original.size()) return std::format("device call {} is one too many: {}", i + 1, text(g_native[i]));
        const auto a = g_original[i].words(), b = g_native[i].words();
        bool same = g_original[i].slot == g_native[i].slot && a.size() == b.size();
        for (size_t k = 0; same && k < a.size(); ++k) same = a[k] == b[k] || b[k] == kUndefined || g_excused.contains({i, k});
        if (!same) return std::format("device call {}: {} instead of {}", i + 1, text(g_native[i]), text(g_original[i]));
    }
    return std::nullopt;
}
uint32_t count() { return uint32_t(g_original.size()); }
void finish() {
    if (!g_list) return;
    if (g_list == &g_original) g_first = std::exchange(g_run, {}); // it ended in the middle of the original
    g_list = nullptr;
    ref<addr>(g_device) = g_real;
    std::unordered_map<addr, std::vector<uint8_t>> finally;
    for (const Record& r : g_original) if (r.buffer) replay_buffer_call(r, finally); else if (r.slot->index != 26 && r.slot->index != 27) replay(r);
    for (const auto& [buffer, bytes] : finally) std::ranges::copy(bytes, ptr<uint8_t>(g_first[buffer].memory));
    take_tables();
    std::lock_guard l(g_mutex);
    for (const auto& [buffer, state] : g_first) g_known[buffer] = state;
}
// Our own calls do not count, but the heap may have to grow in one of them; those events have names of two words.
bool writes_down(const char* name) { return slot_named(name) || (g_sends && !std::strchr(name, ' ')); }
} // namespace device_calls
} // namespace xmn::port
