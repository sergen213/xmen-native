#include "port/device_calls.h"
#include "port/port.h"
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
enum class Of : uint8_t { Device, Buffer, System };
struct Slot { uint32_t index, arguments; const char* name; Of of = Of::Device; }; // arguments without the object itself
constexpr Slot kSlots[] = { // IDirect3DDevice9
    {21, 3, "SetGammaRamp"}, {43, 6, "Clear"}, {44, 2, "SetTransform"}, {47, 1, "SetViewport"}, {49, 1, "SetMaterial"}, {51, 2, "SetLight"}, {53, 2, "LightEnable"}, {57, 2, "SetRenderState"}, {65, 2, "SetTexture"},
    {67, 3, "SetTextureStageState"}, {69, 3, "SetSamplerState"}, {81, 3, "DrawPrimitive"}, {82, 6, "DrawIndexedPrimitive"}, {83, 4, "DrawPrimitiveUP"}, {84, 8, "DrawIndexedPrimitiveUP"},
    {87, 1, "SetVertexDeclaration"}, {89, 1, "SetFVF"}, {92, 1, "SetVertexShader"}, {94, 3, "SetVertexShaderConstantF"}, {96, 3, "SetVertexShaderConstantI"}, {98, 3, "SetVertexShaderConstantB"},
    {100, 4, "SetStreamSource"}, {104, 1, "SetIndices"}, {107, 1, "SetPixelShader"}, {109, 3, "SetPixelShaderConstantF"}, {111, 3, "SetPixelShaderConstantI"}, {113, 3, "SetPixelShaderConstantB"},
    {26, 6, "CreateVertexBuffer"}, {27, 6, "CreateIndexBuffer"}, {86, 2, "CreateVertexDeclaration"}, {91, 2, "CreateVertexShader"}, {106, 2, "CreatePixelShader"},
    {34, 5, "StretchRect"}, {37, 2, "SetRenderTarget"}, {39, 1, "SetDepthStencilSurface"}, {75, 1, "SetScissorRect"},
    {48, 1, "GetViewport"}, {38, 2, "GetRenderTarget"}, {40, 1, "GetDepthStencilSurface"}, // answers: of the calls so far, or of the device
    // IDirect3DVertexBuffer9 and IDirect3DIndexBuffer9 begin alike
    {1, 0, "Buffer.AddRef", Of::Buffer}, {2, 0, "Buffer.Release", Of::Buffer}, {11, 4, "Buffer.Lock", Of::Buffer}, {12, 0, "Buffer.Unlock", Of::Buffer},
    // kernel32: the assembler of the shaders takes its memory there
    {0, 4, "Pages.VirtualAlloc", Of::System}, {1, 3, "Pages.VirtualFree", Of::System},
};
constexpr uint32_t kGetDesc = 13, kSetTarget = 37, kGetTarget = 38, kSetDepth = 39, kGetDepth = 40, kSetViewport = 47, kGetViewport = 48, kViewportBytes = 24;
bool answers(uint32_t slot) { return slot == kGetViewport || slot == kGetTarget || slot == kGetDepth; }
bool creates_from_data(uint32_t slot) { return slot == 86 || slot == 91 || slot == 106; }
bool creates(uint32_t slot) { return slot == 26 || slot == 27 || creates_from_data(slot); }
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
uint32_t shader_bytes(addr code) {                         // up to the token that ends it; a comment tells how long it is
    constexpr uint32_t kEnd = 0xffff, kComment = 0xfffe;
    const uint32_t* const first = ptr<const uint32_t>(code), * t = first;
    while (*t != kEnd) t += (*t & 0xffff) == kComment ? 1 + (*t >> 16 & 0x7fff) : 1;
    return uint32_t(t + 1 - first) * 4;
}
uint32_t declaration_bytes(addr elements) {                // up to the one with stream 0xff
    constexpr uint32_t kElement = 8;
    uint32_t n = 0;
    while (ref<uint16_t>(elements + n * kElement) != 0xff) ++n;
    return (n + 1) * kElement;
}
// Which arguments point to data, and how much of it.
template <class F> void each_pointer(uint32_t slot, const uint32_t* a, F f) {
    switch (slot) {
    case 21: f(2, 3 * 256 * 2); break;
    case 34: f(1, 16); f(3, 16); break;                    // the rectangles, when there are any
    case 43: f(1, a[0] * 16); break;
    case 44: f(1, 64); break;
    case 47: f(0, 24); break;
    case 75: f(0, 16); break;
    case 49: f(0, 68); break;
    case 51: f(1, 104); break;
    case 83: f(2, vertices(a[0], a[1]) * a[3]); break;
    case 84:
        f(4, vertices(a[0], a[3]) * (a[5] == 101 ? 2 : 4));  // D3DFMT_INDEX16
        f(6, (a[1] + a[2]) * a[7]);
        break;
    case 94: case 96: case 109: case 111: f(1, a[2] * 16); break;
    case 98: case 113: f(1, a[2] * 4); break;
    case 86: f(0, declaration_bytes(a[0])); break;
    case 91: case 106: f(0, shader_bytes(a[0])); break;
    default: break;
    }
}
bool g_sends = false, g_takes_pages = false;               // calls of the device that we make ourselves; and one that may take pages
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
void add_data(Record& r, const uint32_t* arguments) {
    each_pointer(r.slot->index, arguments, [&](uint32_t argument, uint32_t bytes) {
        const addr from = r.arguments[argument];
        if (from) r.data.push_back({argument, {ptr<uint8_t>(from), ptr<uint8_t>(from) + bytes}});
    });
}
bool same_heap(const HeapMark& a, const HeapMark& b) { return std::equal(std::begin(a.free), std::end(a.free), b.free) && a.bump == b.bump && a.bump_end == b.bump_end; }
void create(Call& c, const Slot& s) {
    const bool from_data = creates_from_data(s.index);
    const uint32_t result_at = from_data ? 1 : 4;
    Record r{&s, {}, {}};
    std::copy_n(c.args + 1, s.arguments, r.arguments.begin());
    r.arguments[result_at] = r.arguments[result_at] != 0;
    add_data(r, c.args + 1);
    const addr out = c.args[1 + result_at];
    if (g_list == &g_original) {
        Created n{mark_heap(), {}, 0, 0, 0, {}, {}};
        n.result = c.r.eax = send(ref<addr>(g_real + s.index * 4), {c.args, s.arguments + 1});
        if (!g_list) return;                               // the heap had to grow, and that ended the comparison
        n.after = mark_heap();
        if (!n.result) {
            n.object = ref<addr>(out);
            const uint8_t* const o = ptr<uint8_t>(n.object - kHeapHeader);
            n.object_bytes = {o, o + kHeapHeader + sizeof(ComObject)};
            if (!from_data) {
                Known k;
                measure(n.object, k);
                n.memory = k.memory;
                const uint8_t* const m = ptr<uint8_t>(n.memory - kHeapHeader);
                n.memory_header = {m, m + kHeapHeader};
                g_run[n.object] = k;
                if (!table_of(n.object)) g_new_tables.insert(ref<addr>(n.object));
            }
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
            if (n->memory) {
                std::memcpy(ptr(n->memory - kHeapHeader), n->memory_header.data(), n->memory_header.size());
                const Known k{{}, n->memory, uint32_t(alloc_size(n->memory))};
                std::memset(ptr(k.memory), 0, k.size);
                g_run[n->object] = k;
            }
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
    default: break;
    }
}
void take_tables() {
    for (const addr at : g_new_tables) {
        Table t{at, {}};
        std::memcpy(t.real.data(), ptr(at), sizeof t.real);
        for (size_t i = 0; i < std::size(kSlots); ++i) if (kSlots[i].of == Of::Buffer) ref<addr>(at + kSlots[i].index * 4) = g_thunks[i];
        g_tables.push_back(t);
    }
    g_new_tables.clear();
}

// ---- pages of memory ----------------------------------------------------------------------------------------------------------------
// The new function gets the same ones, empty again, for the journal has restored them; they are given back at the end.
struct Import { addr real; std::vector<addr> places; };    // places: where the program keeps the address
std::array<Import, 2> g_imports;                           // VirtualAlloc, VirtualFree
struct TakenPages { uint32_t bytes, protect; addr at; };
std::vector<TakenPages> g_pages;                           // by the original
size_t g_takes = 0;                                        // of the running function
constexpr uint32_t kReserve = 0x2000, kDecommit = 0x4000, kExecutable = 0xf0;
void find_imports() {
    static constexpr const char* kNames[] = {"VirtualAlloc", "VirtualFree"};
    for (size_t i = 0; i < g_imports.size(); ++i) {
        Import& m = g_imports[i];
        if (m.real || !(m.real = find_export("kernel32", kNames[i]))) continue;
        for (const char* name : {"xmen", "msvcr71"})
            if (const Module* const module = find_module(name))
                for (addr a = module->base; a + 4 <= module->base + module->size; a += 4) if (ref<addr>(a) == m.real) m.places.push_back(a);
    }
}
void set_imports(bool ours) {
    for (size_t i = 0; i < std::size(kSlots); ++i) {
        if (kSlots[i].of != Of::System) continue;
        const Import& m = g_imports[kSlots[i].index];
        for (const addr a : m.places) ref<addr>(a) = ours ? g_thunks[i] : m.real;
    }
}
void on_system_call(Call& c) {
    const Slot* const s = slot_named(c.name);
    const auto real = [&] { return send(g_imports[s->index].real, {c.args, s->arguments}); };
    if (!g_list || current_thread_id() != g_thread) { c.r.eax = real(); return; }
    Record r{s, {}, {}};
    std::copy_n(c.args, s->arguments, r.arguments.begin());
    const uint32_t* const a = r.arguments.data();
    if (s->index == 1) {
        if (a[2] & kDecommit) std::memset(ptr(a[0] & ~0xfffu), 0, a[1]);
        else for (const TakenPages& p : g_pages) if (p.at == a[0]) block_released(p.at, p.bytes); // nobody reads them any more
        c.r.eax = 1;
    } else if (a[0] && !(a[2] & kReserve)) c.r.eax = real(); // part of what is reserved: nothing happens
    else if (a[3] & kExecutable) {
        device_calls::end_comparison(s->name);
        c.r.eax = real();
        return;
    } else if (g_list == &g_original) {
        g_takes_pages = true;
        c.r.eax = real();
        g_takes_pages = false;
        g_pages.push_back({a[1], a[3], c.r.eax});
    } else {
        const TakenPages* const p = g_takes < g_pages.size() ? &g_pages[g_takes++] : nullptr;
        r.at = !p || p->bytes != a[1] || p->protect != a[3];
        c.r.eax = p ? p->at : 0;
    }
    g_list->push_back(std::move(r));
}

// What the device would say if it had got the calls so far.
uint32_t answer(Call& c, uint32_t slot) {
    const auto last = [&](auto fits) {
        const auto r = std::ranges::find_if(g_list->rbegin(), g_list->rend(), [&](const Record& before) { return before.slot->of == Of::Device && fits(before); });
        return r == g_list->rend() ? nullptr : &*r;
    };
    const auto real = [&](uint32_t arguments) { return send(ref<addr>(g_real + slot * 4), {c.args, arguments + 1}); };
    if (slot == kGetViewport) {
        const Record* const r = last([](const Record& before) { return (before.slot->index == kSetViewport && !before.data.empty()) || (before.slot->index == kSetTarget && !before.arguments[0]); });
        if (!r) return real(1);
        if (r->slot->index == kSetViewport) std::memcpy(ptr(c.args[1]), r->data[0].bytes.data(), kViewportBytes);
        else {                                             // a new target sets it to its whole size
            constexpr uint32_t kSurfaceDesc = 12, kWidth = 6, kHeight = 7;
            const addr surface = r->arguments[1];
            send(ref<addr>(ref<addr>(surface) + kSurfaceDesc * 4), std::array{surface, g_scratch});
            const uint32_t view[] = {0, 0, ref<uint32_t>(g_scratch + kWidth * 4), ref<uint32_t>(g_scratch + kHeight * 4), 0, 0x3f800000};
            std::memcpy(ptr(c.args[1]), view, sizeof view);
            std::memset(ptr(g_scratch), 0, 32);
        }
        return 0;
    }
    const bool target = slot == kGetTarget;
    const Record* const r = last([&](const Record& before) { return before.slot->index == (target ? kSetTarget : kSetDepth) && (!target || before.arguments[0] == c.args[1]); });
    if (!r) return real(target ? 2 : 1);
    constexpr uint32_t kNotFound = 0x88760866;
    const addr surface = r->arguments[target ? 1 : 0];
    ref<addr>(c.args[target ? 2 : 1]) = surface;
    if (!surface) return kNotFound;
    send(ref<addr>(ref<addr>(surface) + 4), std::array{surface}); // AddRef
    return 0;
}

void on_call(Call& c) {
    const Slot* const s = slot_named(c.name);
    if (!g_list || current_thread_id() != g_thread) { c.r.eax = send(ref<addr>(g_real + s->index * 4), {c.args, s->arguments + 1}); return; }
    if (creates(s->index)) { create(c, *s); return; }
    Record r{s, {}, {}};
    std::copy_n(c.args + 1, s->arguments, r.arguments.begin());
    if (answers(s->index)) {
        c.r.eax = answer(c, s->index);
        r.arguments[s->arguments - 1] = 1;                 // where the answer goes
        g_list->push_back(std::move(r));
        return;
    }
    add_data(r, c.args + 1);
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

void compare_page_calls(uint32_t which, addr place) {
    find_imports();
    g_imports[which].places.push_back(place);
}

namespace device_calls {
void begin() {
    g_original.clear();
    g_native.clear();
    g_excused.clear();
    g_created.clear();
    g_pages.clear();
    g_run.clear();
    g_device = g_place ? ref<addr>(g_place) : 0;
    if (!g_device) return;
    if (!g_thunks[0]) for (size_t i = 0; i < g_thunks.size(); ++i)
        g_thunks[i] = make_thunk((g_names[i] = kSlots[i].name).data(), kSlots[i].of == Of::Buffer ? &on_buffer_call : kSlots[i].of == Of::System ? &on_system_call : &on_call, (kSlots[i].arguments + (kSlots[i].of != Of::System)) * 4);
    g_real = ref<addr>(g_device);
    std::memcpy(ptr(g_table), ptr(g_real), kMethods * 4);
    for (size_t i = 0; i < g_thunks.size(); ++i) if (kSlots[i].of == Of::Device) ref<addr>(g_table + kSlots[i].index * 4) = g_thunks[i];
    ref<addr>(g_device) = g_table;
    find_imports();
    set_imports(true);
    g_thread = current_thread_id();
    g_list = &g_original;
}
void second() {
    if (!g_list) return;
    g_list = &g_native;
    g_first = std::exchange(g_run, {});
    g_creates = g_takes = 0;
}
void again() {
    if (!g_list) return;
    g_again.clear();
    g_list = &g_again;
    g_run.clear();
    g_creates = g_takes = 0;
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
    set_imports(false);
    for (const Record& r : g_original) if (r.slot->of == Of::System) {
        if (r.slot->index == 1 && !(r.arguments[2] & kDecommit)) send(g_imports[1].real, {r.arguments.data(), r.slot->arguments});
    } else if (r.buffer) replay_buffer_call(r, finally); else if (!creates(r.slot->index) && !answers(r.slot->index)) replay(r);
    for (const auto& [buffer, bytes] : finally) std::ranges::copy(bytes, ptr<uint8_t>(g_first[buffer].memory));
    take_tables();
    std::lock_guard l(g_mutex);
    for (const auto& [buffer, state] : g_first) g_known[buffer] = state;
}
// Our own calls do not count, but the heap may have to grow in one of them; those events have names of two words.
bool writes_down(const char* name) { return slot_named(name) || (g_sends && (g_takes_pages || !std::strchr(name, ' '))); }
} // namespace device_calls
} // namespace xmn::port
