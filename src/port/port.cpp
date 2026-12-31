#include "port/port.h"
#include "core/log.h"
#include "port/device_calls.h"
#include "port/sound_calls.h"
#include "port/journal.h"
#include "runtime/internal.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace xmn::port {
namespace {
using namespace guest;
struct Entry {
    std::array<char, 96> name;                             // first: Call::name points here
    Binding binding;
    addr where = 0;
    std::array<uint8_t, 5> original{}, jump{};
    Watch watch = nullptr;
    bool original_only = false;                            // watched, but XMN_PORT_ONLY leaves it out: its C++ function never runs
    bool wrong_stack = false;                              // it removes another number of arguments than the binding says
    uint32_t running = 0;                                  // how often the original is on the stack
    uint64_t calls = 0, compared = 0, outside = 0, foreign = 0, different = 0, garbage = 0, device_calls = 0, sound_calls = 0;
    uint64_t depth = 0;                                    // bytes that the original writes the same when it runs a little deeper
    std::string first_outside;
    uint64_t answers = 0, yes = 0, no = 0;                 // only without a declared result: runs of the original, and al after them
    uint32_t changed = 0;                                  // registers that the original changed although they are no declared result; bits as in At
    // The original may return a bool that the C++ function does not know about. Garbage would not always be 0 or 1.
    bool looks_like_bool() const { return answers >= 2 && yes && yes + no == answers; }
};
std::deque<Entry> g_entries;                               // stable addresses
std::unordered_set<addr> g_bound;
std::unordered_map<addr, Watch> g_watches;                 // by address in the program
std::unordered_set<const char*> g_names;                   // Call::name of our own entries
enum class Phase : uint8_t { None, Original, Native };
bool g_first_run = false;                                  // of the original in this comparison
Phase g_phase = Phase::None;                               // only the thread that checks changes it
std::atomic<Thread*> g_checking{nullptr};
struct Comparison {
    const char* outside = nullptr;                         // host call of the original that ended it
    const char* extra = nullptr;                           // host call of the C++ function, although the original made none
};
Comparison* g_comparison = nullptr;
int g_fill = -1;                                           // what the free stack is filled with, while the original shows which words are garbage
uint64_t g_garbage = 0;                                    // bytes left out of the running comparison

// Rewritten functions round as the original does: Direct3D 9 sets the x87 of the game's thread to 24 bits. Handlers of Windows calls do not.
void load_word(uint16_t word) { asm volatile("fldcw %0" : : "m"(word)); }
struct GuestPrecision {
    GuestPrecision() { load_word(current()->guest_cw); }
    ~GuestPrecision() { load_word(current()->host_cw); }
};
thread_local uint32_t t_deeper = 0;                        // see Deeper
struct OwnDepth {                                          // each rewritten function that original code calls counts from its own arguments
    uint32_t outer = std::exchange(t_deeper, 0);
    ~OwnDepth() { t_deeper = outer; }
};

Entry& entry_of(const Call& c) { return *reinterpret_cast<Entry*>(const_cast<char*>(c.name)); }

constexpr uint32_t kUndefined = 0x7fedcba9;                // a quiet NaN: arithmetic hands it on as it is

// Host calls that change nothing but guest memory and the heap, which a comparison restores.
// The condition for a name in this list: our version of the call gives a constant or writes only guest memory, which the journal sees and takes back.
bool harmless(std::string_view name) {
    static constexpr std::string_view kNames[] = {"EnterCriticalSection", "LeaveCriticalSection", "HeapAlloc", "HeapFree", "HeapReAlloc", "HeapSize", "GetLastError",
        "SetLastError", "TlsGetValue", "TlsSetValue", "GetCurrentThreadId", "InterlockedIncrement", "InterlockedDecrement", "InterlockedExchange",
        "IsBadReadPtr", "GetACP", "GetOEMCP", "GetCPInfo", "InterlockedCompareExchange", "InitializeCriticalSection", "DeleteCriticalSection", "HeapCreate",
        "HeapDestroy", "IsProcessorFeaturePresent", "GetModuleHandleA", "GetVersion", "GetVersionExA", "InterlockedExchangeAdd", "GetCurrentProcess",
        "GetProcAddress", "LoadLibraryA", "FreeLibrary", "GetSystemInfo",
        "obj_add_ref", "obj_release", "device_add_ref", "t_GetLevelDesc", "t_GetSurfaceLevel", "s_GetDesc" /* on_host_event() sees when they do more */,
        "shader_code_release", "shader_code_words", "power_in_place"};
    return std::ranges::find(kNames, name) != std::end(kNames);
}
// A function may begin with a jump of its own, but that stays inside the module. Hooks and patches jump to our code.
bool changed(addr where) {
    if (ref<uint8_t>(where) != 0xe9) return false;
    return module_at(where + 5 + ref<uint32_t>(where + 1)) != module_at(where);
}
void on_host_call(const char* name) {
    if (g_checking.load(std::memory_order_relaxed) != current() || g_phase == Phase::None || harmless(name) || g_names.contains(name) || device_calls::writes_down(name) || sound_calls::takes_part(name)) return;
    if (g_phase == Phase::Native) {
        if (!g_comparison->extra) g_comparison->extra = name;
        return;
    }
    g_comparison->outside = name;                          // before the call: it may write to guest memory from the kernel, and it cannot be undone
    Journal::stop();
    g_phase = Phase::None;
    device_calls::finish();
    sound_calls::finish();
    g_checking = nullptr;                                  // the function goes on, perhaps to the end of the game; what it calls can be compared
}
// Only the first run of the original may do such a thing, and it ends the comparison. Afterwards the journal puts the guest's side back, and what
// stands on the host's side would no longer fit.
bool on_host_event(const char* name) {
    if (g_checking.load(std::memory_order_relaxed) != current() || g_phase == Phase::None) return true;
    if (g_first_run) { on_host_call(name); return true; }
    if (!g_comparison->extra) g_comparison->extra = name;
    return false;
}

} // namespace
void device_calls::end_comparison(const char* name) { on_host_call(name); }
namespace {

// What a caller sees: the declared result. Registers that hold no result are compared with nothing.
struct Outcome { uint32_t eax = 0, edx = 0; long double st0 = 0; float xmm = 0; };
Outcome outcome(const Binding& b, Regs& r, float (&xmm)[8][4], long double st0) {
    if (b.gives == At::None) return {};
    if (b.gives == At::St0) return {.st0 = st0};
    if (detail::is_xmm(b.gives)) return {.xmm = detail::vector(xmm, b.gives)};
    return {.eax = detail::general(r, b.gives), .edx = r.edx};
}
void give(Call& c, const Binding& b, const Outcome& o) {
    if (b.gives == At::None) return;
    if (b.gives == At::St0) detail::push_x87(o.st0);
    else if (detail::is_xmm(b.gives)) detail::vector(c.xmm, b.gives) = o.xmm;
    else detail::general(c.r, b.gives) = o.eax;
    if (b.result == Result::Qword) c.r.edx = o.edx;
}
constexpr const char* kPlaces[] = {"eax", "ecx", "edx", "ebx", "esi", "edi", "ebp", "stack", "st0", "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7"};
std::string places_of(uint32_t mask) {
    std::string s;
    for (uint32_t i = 0; i < std::size(kPlaces); ++i) if (mask >> i & 1) s += (s.empty() ? "" : ",") + std::string(kPlaces[i]);
    return s.empty() ? "-" : s;
}
// f: registers of the caller, afterwards those the original left. A result in st0 stays on the x87 stack.
void run_original(Entry& e, const Call& c, CpuState& f, const long double* st0) {
    if (e.running++ == 0) std::memcpy(ptr(e.where), e.original.data(), 5);
    current()->call_depth = 1;                             // where the caller put the arguments: the stack is as without a bridge
    detail::invoke(e.where, f, {c.args, e.binding.slots}, st0, nullptr);
    if (--e.running == 0) std::memcpy(ptr(e.where), e.jump.data(), 5);
    const uint32_t removes = f.r.esp - push_stack(0), declared = e.binding.convention == Convention::Cdecl ? 0 : e.binding.slots * 4u;
    if (removes != declared && !std::exchange(e.wrong_stack, true)) {
        ++e.different;
        log::error(log::Cat::Compat, "{} ({:#x}): the original removes {} bytes of arguments, the binding {}: its callers break", e.name.data(), e.binding.at, removes, declared);
    }
    uint32_t changed = 0;
    for (uint32_t i = 0; i <= uint32_t(At::Ebp); ++i) changed |= uint32_t((&f.r.eax)[i] != (&c.r.eax)[i]) << i;
    for (uint32_t i = 0; i < 8; ++i) changed |= uint32_t(std::memcmp(f.xmm[i], c.xmm[i], 16) != 0) << (uint32_t(At::Xmm0) + i);
    if (e.binding.gives != At::None) changed &= ~(1u << uint32_t(e.binding.gives));
    if (e.binding.result == Result::Qword) changed &= ~(1u << uint32_t(At::Edx));
    e.changed |= changed;
    if (e.binding.result == Result::None) {
        ++e.answers;
        e.yes += uint8_t(f.r.eax) == 1;
        e.no += uint8_t(f.r.eax) == 0;
    }
}
CpuState frame_of(const Call& c) {
    CpuState f;
    std::memcpy(f.xmm, c.xmm, sizeof f.xmm);
    f.r = c.r;
    return f;
}

// All of the first calls, then fewer and fewer: about g_samples for every doubling of the count.
uint64_t g_samples = 64;                                   // a power of two
bool wanted(uint64_t call) { return call <= 4 * g_samples || call % (uint64_t(1) << (std::bit_width(call) - std::bit_width(g_samples))) == 0; }

bool same(Result r, const Outcome& a, const Outcome& b) {
    switch (r) {
    case Result::None: return true;
    case Result::Byte: return uint8_t(a.eax) == uint8_t(b.eax);
    case Result::Word: return uint16_t(a.eax) == uint16_t(b.eax);
    case Result::Dword: return a.eax == b.eax;
    case Result::Qword: return a.eax == b.eax && a.edx == b.edx;
    case Result::Float: { // no caller keeps more than a double
        const double x = double(a.st0), y = double(b.st0);
        return std::memcmp(&x, &y, 8) == 0 && std::memcmp(&a.xmm, &b.xmm, 4) == 0 && a.eax == b.eax;
    }
    }
    return false;
}
void tell(Entry& e, const Call& c, const Outcome& a, const Outcome& b, const std::vector<Difference>& memory, const char* extra, const std::optional<std::string>& device, bool unsteady) {
    if (++e.different > 5) return;
    std::string text = std::format("{} differs in call {} from {}: this {:#x}, arguments", e.name.data(), e.calls, describe(c.r.eip), c.r.ecx);
    for (uint32_t i = 0; i < e.binding.slots; ++i) text += std::format(" {:#x}", c.args[i]);
    if (e.binding.result == Result::Float) text += std::format("; result {} instead of {}", double(b.st0) + b.xmm + std::bit_cast<float>(b.eax), double(a.st0) + a.xmm + std::bit_cast<float>(a.eax)); // one of them
    else if (e.binding.result != Result::None) text += std::format("; result {:#x} instead of {:#x}", b.eax, a.eax);
    if (unsteady) text += "; the new function does not repeat this itself: uninitialised, or garbage of a function that it calls?";
    if (extra) text += std::format("; calls {}, the original does not", extra);
    if (device) text += "; " + *device;
    for (const Difference& d : std::span(memory).first(std::min<size_t>(memory.size(), 24))) text += std::format("\n  {:#x}: {:02x} instead of {:02x}", d.at, d.native, d.original);
    log::error(log::Cat::Compat, "{}", text);
}

// As if there were no C++ function, but its watch hears about the call.
void pass_to_original(Entry& e, Call& c) {
    CpuState f = frame_of(c);
    if (e.watch) e.watch(c, false);
    run_original(e, c, f, nullptr);                        // st0 is still where the caller put it, and the result stays there
    std::memcpy(&c.r, &f.r, offsetof(Regs, esp));          // everything as it left it
    std::memcpy(c.xmm, f.xmm, sizeof f.xmm);
    if (Thread* const self = current(); g_fill >= 0 && g_checking.load(std::memory_order_relaxed) == self) { // what this call left there is garbage for the next one
        const addr bottom = std::max(self->stack_base, c.r.esp - 0x1000);
        std::memset(ptr(bottom), g_fill, c.r.esp - bottom);
    }
    if (e.watch) e.watch(c, true);
}
void native(Call& c) {
    const GuestPrecision precision;
    const OwnDepth depth;
    Entry& e = entry_of(c);
    if (e.original_only) { pass_to_original(e, c); return; }
    ++e.calls;
    e.binding.run(c);
}

void check(Call& c) {
    const GuestPrecision precision;
    const OwnDepth depth;
    Entry& e = entry_of(c);
    Thread* const self = current();
    const auto run_native = [&](const long double* st0) {
        ref<uint32_t>(c.r.esp - 12) = e.where;             // as the way into the original leaves it below the return address, where a function may read it as garbage
        if (st0) detail::push_x87(*st0);
        e.binding.run(c);
    };
    // Called by original code inside a function that is being compared: the original on both sides, so only one function differs. The
    // rewritten one leaves other garbage on the stack, and what is called later may read it.
    if (e.original_only || g_checking.load(std::memory_order_relaxed) == self) { pass_to_original(e, c); return; }
    ++e.calls;
    Thread* nobody = nullptr;
    if (!wanted(e.calls) || !g_checking.compare_exchange_strong(nobody, self)) { e.binding.run(c); return; }
    const long double argument = e.binding.takes_st0 ? detail::pop_x87() : 0;
    const long double* const st0 = e.binding.takes_st0 ? &argument : nullptr;
    const HeapMark heap = mark_heap();
    const Range unused{self->stack_base, c.r.esp};         // up to the arguments: the return address is spent
    const CpuState before = frame_of(c);
    Comparison comparison;
    g_comparison = &comparison;
    g_phase = Phase::Original;
    g_first_run = true;
    constexpr uint32_t kOldStack = 0x8000;                 // what earlier calls left there is part of the state, too
    static uint8_t old_stack[kOldStack], first_stack[kOldStack];
    const uint32_t old_bytes = std::min(kOldStack, unused.last - unused.first);
    std::memcpy(old_stack, ptr(unused.last - old_bytes), old_bytes);
    device_calls::begin();
    sound_calls::begin();
    if (!Journal::begin(unused)) { g_phase = Phase::None; device_calls::finish(); sound_calls::finish(); g_checking = nullptr; run_native(st0); return; }
    CpuState f = before;
    run_original(e, c, f, st0);
    const Outcome first = outcome(e.binding, f.r, f.xmm, e.binding.gives == At::St0 ? detail::pop_x87() : 0);
    if (comparison.outside) {
        ++e.outside;
        if (e.first_outside.empty()) e.first_outside = comparison.outside;
        give(c, e.binding, first);
        return;
    }
    const HeapMark heap_after = mark_heap();
    std::memcpy(first_stack, ptr(unused.last - old_bytes), old_bytes);
    Journal::rewind();
    Journal::ignore({c.r.esp, c.r.esp + e.binding.slots * 4u}); // a function may use the place of its arguments
    restore_heap(heap);
    std::memcpy(ptr(unused.last - old_bytes), old_stack, old_bytes);
    g_garbage = 0;
    device_calls::second();
    sound_calls::second();
    g_phase = Phase::Native;
    g_first_run = false;
    run_native(st0);
    const Outcome second = outcome(e.binding, c.r, c.xmm, e.binding.gives == At::St0 ? detail::pop_x87() : 0);
    g_phase = Phase::None;
    const bool foreign = Journal::foreign_write();
    std::vector<Difference> memory = foreign ? std::vector<Difference>{} : Journal::compare();
    g_garbage += std::erase_if(memory, [](const Difference& d) { return ref<uint32_t>(d.at & ~3u) == kUndefined; });
    // Does the original repeat these words when its stack lies elsewhere and holds other garbage? The alignment changes, too: functions
    // that align their stack then find other places. Only the original can excuse a word. The new function is run again as a hint.
    bool unsteady = false;
    const auto calls_differ = [] {
        auto text = device_calls::difference();
        return text ? text : sound_calls::difference();
    };
    std::optional<std::string> device = foreign ? std::nullopt : calls_differ();
    for (uint32_t i = 0; (!memory.empty() || device) && i < 7; ++i) {
        const uint32_t shift = (i / 2 + 1) * 0x1234;
        const bool original = i % 2 == 0;
        Journal::restart();
        restore_heap(heap);
        std::memcpy(&c.r, &before.r, offsetof(Regs, esp));
        std::memcpy(c.xmm, before.xmm, sizeof before.xmm);
        push_stack(shift);
        const addr top = c.r.esp & ~3u, bottom = std::max(self->stack_base, top - 0x4000);
        g_fill = i == 6 ? 0 : int(uint8_t(shift >> 4)) | (i == 4 ? 0x80 : 0); // once a negative number: the smaller one of 0 and a positive one stays 0. Once 0: "if (!name) name = ..." on a name that was never set
        std::memset(ptr(bottom), g_fill, top - bottom);
        device_calls::again();
        sound_calls::again();
        g_phase = original ? Phase::Original : Phase::Native;
        f = before;
        original ? run_original(e, c, f, st0) : run_native(st0);
        g_phase = Phase::None;
        g_fill = -1;
        if (e.binding.gives == At::St0) detail::pop_x87();
        pop_stack(shift);
        std::unordered_set<addr> words;                    // garbage comes in words, and one of its bytes may be equal by chance
        for (const Difference& d : memory) if (ref<uint8_t>(d.at) != (original ? d.original : d.native)) words.insert(d.at / 4);
        if (original) {
            g_garbage += std::erase_if(memory, [&](const Difference& d) { return words.contains(d.at / 4); }) + device_calls::excuse() + sound_calls::excuse();
            device = calls_differ();
        } else unsteady |= !words.empty();
    }
    // A word may also depend on one particular leftover, which no filling imitates. The new function is entered at another depth and so
    // finds other leftovers. Excused only if the original, a little deeper above the same leftovers, writes exactly what the new one wrote.
    for (uint32_t shift = 4; !memory.empty() && !device && shift <= 0x200; shift += 4) {
        Journal::restart();
        restore_heap(heap);
        std::memcpy(&c.r, &before.r, offsetof(Regs, esp));
        std::memcpy(c.xmm, before.xmm, sizeof before.xmm);
        std::memcpy(ptr(unused.last - old_bytes), old_stack, old_bytes);
        push_stack(shift);
        device_calls::again();
        sound_calls::again();
        g_phase = Phase::Original;
        f = before;
        run_original(e, c, f, st0);
        g_phase = Phase::None;
        if (e.binding.gives == At::St0) detail::pop_x87();
        pop_stack(shift);
        if (!std::ranges::all_of(memory, [](const Difference& d) { return ref<uint8_t>(d.at) == d.native; })) continue;
        if (!e.depth) log::info(log::Cat::Compat, "{}, call {}: the original writes {} bytes as the new function does when it runs {:#x} bytes deeper", e.name.data(), e.calls, memory.size(), shift);
        e.depth += memory.size();
        memory.clear();
    }
    unsteady &= !memory.empty();
    Journal::finish();
    restore_heap(heap_after);
    device_calls::finish();
    sound_calls::finish();
    std::memcpy(ptr(unused.last - old_bytes), first_stack, old_bytes); // the game goes on as after the original: it reads leftovers
    if (foreign) ++e.foreign;
    else {
        ++e.compared;
        e.garbage += g_garbage;
        e.device_calls += device_calls::count();
        e.sound_calls += sound_calls::count();
        if (!same(e.binding.result, first, second) || !memory.empty() || comparison.extra || device) tell(e, c, first, second, memory, comparison.extra, device, unsteady);
    }
    g_checking = nullptr;
    give(c, e.binding, first);
}
} // namespace

AlignedFrame::AlignedFrame(uint32_t alignment, uint32_t bytes) {
    const addr arguments = push_stack(0) - t_deeper;
    end_ = ((arguments - 8) & ~(alignment - 1)) - bytes;
    depth_ = arguments - end_;
}
void call_at_depth(uint32_t bytes) { current()->call_depth = bytes + t_deeper + 1; }
Deeper::Deeper(uint32_t bytes) : bytes_(bytes) { t_deeper += bytes; }
Deeper::~Deeper() { t_deeper -= bytes_; }
void garbage(const void* p, uint32_t bytes) {
    if (g_phase != Phase::Native || g_checking.load(std::memory_order_relaxed) != current()) return;
    Journal::ignore({to_guest(p), to_guest(p) + bytes});
    g_garbage += bytes;
}
namespace { bool compares_now() { return g_phase != Phase::None && g_checking.load(std::memory_order_relaxed) == current(); } }
float undefined_number() { return compares_now() && g_phase == Phase::Native ? std::bit_cast<float>(kUndefined) : 0.0f; }
void block_released(addr first, uint32_t bytes) { if (compares_now()) Journal::released({first, first + bytes}); }
void block_taken(addr first, uint32_t bytes) { if (compares_now()) Journal::taken({first, first + bytes}); }
void watch(addr at, Watch w) { g_watches[at] = w; }
void detail::invoke(addr function, CpuState& f, std::span<const uint32_t> stack, const long double* st0, long double* result) {
    if (st0) push_x87(*st0);
    run_guest(function, f, stack);
    if (result) *result = pop_x87();
}
namespace { Regs& interrupted() { return interrupted_frame(current()).r; } }
addr push_stack(uint32_t bytes) { return interrupted().esp -= bytes; }
void pop_stack(uint32_t bytes) { interrupted().esp += bytes; }
namespace {
std::unordered_map<std::string_view, std::unordered_map<addr, addr>> g_provided; // by module and old address
const std::unordered_map<addr, addr>* provided(const char* module) {
    const auto it = module ? g_provided.find(module) : g_provided.end();
    return it == g_provided.end() ? nullptr : &it->second;
}
} // namespace
void provide(std::span<const Binding> table) {
    for (const Binding& b : table) {
        const addr thunk = make_thunk(b.name, b.run, b.convention == Convention::Cdecl ? 0u : b.slots * 4u);
        g_provided[b.module][b.at] = thunk;
        export_symbol(b.module, b.name, thunk);
        if (!b.library) g_names.insert(b.name);
    }
}
addr place(const char* module, addr at) {
    if (!module) return at;
    if (const auto* const functions = provided(module)) {
        const auto it = functions->find(at);
        return it == functions->end() ? 0 : it->second;
    }
    const Module* const m = find_module(module);
    return m ? m->base + (at - m->preferred) : 0;
}
const Binding& binding_of(const Call& c) { return entry_of(c).binding; }
void run_original(Call& c) { pass_to_original(entry_of(c), c); }
Mode mode_from_environment() {
    const char* const v = std::getenv("XMN_PORT");
    const std::string_view s = v ? v : "";
    return s == "check" ? Mode::Check : s == "original" ? Mode::Original : Mode::Native;
}
bool skipped(std::string_view name) {
    const char* const names = std::getenv("XMN_PORT_SKIP");
    return names && mode_from_environment() == Mode::Check && ("," + std::string(names) + ",").contains("," + std::string(name) + ",");
}
void install(std::span<const Binding> table, Mode mode) {
    if (mode == Mode::Original) return;
    if (mode == Mode::Check) Journal::prepare();
    const char* const samples = std::getenv("XMN_PORT_SAMPLES");
    g_samples = samples ? std::bit_floor(uint64_t(std::clamp(std::strtol(samples, nullptr, 10), 1l, 1l << 20))) : 64;
    const char* const only = std::getenv("XMN_PORT_ONLY");
    std::string list = only ? only : "";
    if (list.starts_with('@')) {                           // more names than fit into the environment
        std::ifstream file(list.substr(1));
        if (!file) { log::error(log::Cat::Compat, "XMN_PORT_ONLY: cannot read {}", list.substr(1)); return; }
        list.assign(std::istreambuf_iterator<char>(file), {});
        std::ranges::replace(list, '\n', ',');
    }
    list = "," + list + ",";
    for (const Binding& b : table) {
        const auto watch = g_watches.find(b.at);
        const bool wanted = !only || b.library || list.contains("," + std::string(b.name) + ","); // both sides need the same library
        const bool skips = skipped(b.name) && b.convention == Convention::Cdecl;
        if (!wanted && !skips && watch == g_watches.end()) continue;
        const addr where = place(b.module, b.at);
        if (skips) {
            if (where) ref<uint8_t>(where) = 0xc3;        // ret
            continue;
        }
        if (provided(b.module)) continue;         // inner functions of a module that is gone
        if (!where) { log::error(log::Cat::Compat, "{}: module {} is not loaded", b.name, b.module ? b.module : "-"); continue; }
        if (g_bound.contains(where)) { log::error(log::Cat::Compat, "{}: {:#x} is bound twice", b.name, b.at); continue; }
        if (changed(where)) { log::error(log::Cat::Compat, "{}: something else already changed {:#x}", b.name, b.at); continue; }
        Entry& e = g_entries.emplace_back();
        std::snprintf(e.name.data(), e.name.size(), "%s", b.name);
        std::ranges::replace(e.name, ' ', '_');           // one word in the report
        e.binding = b;
        e.where = where;
        if (watch != g_watches.end()) e.watch = watch->second;
        e.original_only = !wanted;
        g_bound.insert(where);
        g_names.insert(e.name.data());
        const addr thunk = make_thunk(e.name.data(), mode == Mode::Check && !b.library ? &check : &native, b.convention == Convention::Cdecl ? 0u : b.slots * 4u);
        const uint32_t distance = thunk - (where + 5);
        std::memcpy(e.original.data(), ptr(where), 5);
        e.jump[0] = 0xe9;
        std::memcpy(e.jump.data() + 1, &distance, 4);
        std::memcpy(ptr(where), e.jump.data(), 5);
    }
    if (mode == Mode::Check) {
        set_host_call_observer(&on_host_call);
        set_host_event_filter(&on_host_event);
    }
}
Total report() {
    Total t;
    const char* const path = std::getenv("XMN_PORT_REPORT");
    std::FILE* const f = path ? std::fopen(path, "w") : nullptr;
    for (const Entry& e : g_entries) {
        if (e.original_only) continue;
        if (f) std::fprintf(f, "%s %08x %s library=%d calls=%llu compared=%llu different=%llu outside=%llu foreign=%llu garbage=%llu changed=%s device=%llu sound=%llu depth=%llu %s\n", e.binding.module ? e.binding.module : "-", e.binding.at, e.name.data(), int(e.binding.library),
            static_cast<unsigned long long>(e.calls), static_cast<unsigned long long>(e.compared), static_cast<unsigned long long>(e.different),
            static_cast<unsigned long long>(e.outside), static_cast<unsigned long long>(e.foreign), static_cast<unsigned long long>(e.garbage), places_of(e.changed).c_str(), static_cast<unsigned long long>(e.device_calls), static_cast<unsigned long long>(e.sound_calls), static_cast<unsigned long long>(e.depth), e.first_outside.c_str());
        if (e.binding.library) { ++t.library; continue; }
        ++t.functions;
        t.compared += e.compared > 0;
        t.device_calls += e.device_calls;
        t.sound_calls += e.sound_calls;
        t.different += e.different > 0;
        t.never_compared += e.compared == 0;
        t.never_called += e.calls == 0;
        if (e.changed) {
            ++t.changing;
            // Not for the thousands that make one global object each at the start.
            if (e.calls > 1) log::warn(log::Cat::Compat, "{} ({:#x}): the original also changed {}. Garbage, or does a caller use one of them?", e.name.data(), e.binding.at, places_of(e.changed));
        }
        if (e.looks_like_bool()) {
            ++t.undeclared;
            log::warn(log::Cat::Compat, "{} ({:#x}) is declared without a result, but the original left {} times 1 and {} times 0 in al: does a caller use it?", e.name.data(), e.binding.at, e.yes, e.no);
        }
    }
    if (f) std::fclose(f);
    if (mode_from_environment() == Mode::Check)
        log::info(log::Cat::Compat, "rewritten functions: {}, compared with the original: {}, different: {}, never compared: {}, of these never called: {}; device calls compared: {}, sound calls: {}", t.functions, t.compared, t.different, t.never_compared, t.never_called, t.device_calls, t.sound_calls);
    return t;
}
} // namespace xmn::port
