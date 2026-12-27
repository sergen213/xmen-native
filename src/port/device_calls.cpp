#include "port/device_calls.h"
#include "runtime/internal.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <format>
#include <set>
#include <span>
#include <utility>
#include <vector>

namespace xmn::port {
using namespace guest;
namespace {
struct Slot { uint32_t index, arguments; const char* name; }; // arguments without the device itself
constexpr Slot kSlots[] = { // IDirect3DDevice9
    {43, 6, "Clear"}, {44, 2, "SetTransform"}, {47, 1, "SetViewport"}, {49, 1, "SetMaterial"}, {51, 2, "SetLight"}, {53, 2, "LightEnable"}, {57, 2, "SetRenderState"}, {65, 2, "SetTexture"},
    {67, 3, "SetTextureStageState"}, {69, 3, "SetSamplerState"}, {81, 3, "DrawPrimitive"}, {82, 6, "DrawIndexedPrimitive"}, {83, 4, "DrawPrimitiveUP"}, {84, 8, "DrawIndexedPrimitiveUP"},
    {87, 1, "SetVertexDeclaration"}, {89, 1, "SetFVF"}, {92, 1, "SetVertexShader"}, {94, 3, "SetVertexShaderConstantF"}, {96, 3, "SetVertexShaderConstantI"}, {98, 3, "SetVertexShaderConstantB"},
    {100, 4, "SetStreamSource"}, {104, 1, "SetIndices"}, {107, 1, "SetPixelShader"}, {109, 3, "SetPixelShaderConstantF"}, {111, 3, "SetPixelShaderConstantI"}, {113, 3, "SetPixelShaderConstantB"},
};
constexpr uint32_t kMethods = 119, kMost = 8, kUndefined = 0x7fedcba9; // the last one as in port.cpp
struct Data { uint32_t argument; std::vector<uint8_t> bytes; };
struct Record {
    const Slot* slot;
    std::array<uint32_t, kMost> arguments{};
    std::vector<Data> data;
    // Arguments, with 0 or 1 for a pointer to data, then the data.
    std::vector<uint32_t> words() const {
        std::vector<uint32_t> w(arguments.begin(), arguments.begin() + slot->arguments);
        for (const Data& d : data) {
            w[d.argument] = 1;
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
void send(addr method, std::span<const uint32_t> stack, Regs* r) {
    CpuState f{};
    run_guest(method, f, stack);
    if (r) r->eax = f.r.eax;
}
const Slot* slot_named(const char* name) {
    const auto n = std::ranges::find_if(g_names, [name](const std::string& s) { return s.data() == name; });
    return n == g_names.end() ? nullptr : &kSlots[n - g_names.begin()];
}
void on_call(Call& c) {
    const Slot* const s = slot_named(c.name);
    if (!g_list || current_thread_id() != g_thread) { send(ref<addr>(g_real + s->index * 4), {c.args, s->arguments + 1}, &c.r); return; }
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
    send(ref<addr>(g_real + r.slot->index * 4), {stack.data(), r.slot->arguments + 1}, nullptr);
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
    if (g_table || !place) return;
    g_table = alloc(kMethods * 4);
}

namespace device_calls {
void begin() {
    g_original.clear();
    g_native.clear();
    g_excused.clear();
    g_device = g_place ? ref<addr>(g_place) : 0;
    if (!g_device) return;
    static const auto thunks = [] {
        std::array<addr, std::size(kSlots)> t{};
        for (size_t i = 0; i < t.size(); ++i) t[i] = make_thunk((g_names[i] = kSlots[i].name).data(), &on_call, (kSlots[i].arguments + 1) * 4);
        return t;
    }();
    g_real = ref<addr>(g_device);
    std::memcpy(ptr(g_table), ptr(g_real), kMethods * 4);
    for (size_t i = 0; i < thunks.size(); ++i) ref<addr>(g_table + kSlots[i].index * 4) = thunks[i];
    ref<addr>(g_device) = g_table;
    g_thread = current_thread_id();
    g_list = &g_original;
}
void second() { if (g_list) g_list = &g_native; }
void again() {
    if (!g_list) return;
    g_again.clear();
    g_list = &g_again;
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
    g_list = nullptr;
    ref<addr>(g_device) = g_real;
    for (const Record& r : g_original) replay(r);
}
bool writes_down(const char* name) { return slot_named(name) != nullptr; }
} // namespace device_calls
} // namespace xmn::port
