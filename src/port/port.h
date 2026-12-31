#pragma once
// Bridge for the rewrite: connects C++ functions to the places of the original functions they replace.
//
// It exists only while original code is left. A module of the rewrite lists its functions in a table of Binding; install() makes
// the running game call them. In check mode both versions run from the same state and everything they changed is compared.
//
//   XMN_PORT=native|check|original   native (default) uses the C++ functions, original leaves the game alone
//   XMN_PORT_ONLY=name,name          only these functions, and all library functions; of the others the original runs, whose watch() still hears of it;
//                                    @FILE: names from a file, one in a line
//   XMN_PORT_SAMPLES=64              comparisons for each doubling of the calls of a function; 4 is quick, 64 is for results that count
//   XMN_PORT_SKIP=name,name          check only: both versions of these functions return at once (Cdecl, without a result). The comparison then goes
//                                    past them: zge::DrawList.draw makes everything comparable that ends in drawing
//   XMN_PORT_REPORT=FILE             one line per function at the end: calls, compared, skipped, different
#include "image/start.h"
#include "runtime/guest.h"
#include <array>
#include <bit>
#include <functional>
#include <new>
#include <span>
#include <string_view>

namespace xmn::port {
using guest::addr;
template <class T> using Ptr = guest::Ptr<T>;

enum class Convention : uint8_t { Cdecl, Stdcall, Thiscall };
// Where a parameter or a result is. The original was linked with code generation over all files: inner functions often take registers.
// Order as in guest::Regs. A 64-bit integer result is in edx:eax and is called Eax.
enum class At : uint8_t { Eax, Ecx, Edx, Ebx, Esi, Edi, Ebp, Stack, St0, Xmm0, Xmm1, Xmm2, Xmm3, Xmm4, Xmm5, Xmm6, Xmm7, None };
// What the caller of the original can see of the result. The upper part of eax is garbage after a function that returns bool.
enum class Result : uint8_t { None, Byte, Word, Dword, Qword, Float };
struct Binding {
    const char* module;                            // nullptr: `at` is an address of this process
    addr at;                                       // at the module's preferred base, as a disassembler shows it
    const char* name;
    guest::Handler run;
    Convention convention;
    Result result;
    uint8_t slots;                                 // 4-byte arguments on the stack
    At gives;                                      // place of the result
    bool takes_st0;                                // one parameter is on the x87 stack
    bool library = false;                          // replaces part of the C library: always used and never compared
    const void* function = nullptr;                // image::fn of the C++ function: class tables name it so
};

const Binding& binding_of(const guest::Call&);     // for a handler that serves many places
void run_original(guest::Call&);                   // from a handler written by hand: the original answers this call after all

namespace detail {
template <class R> constexpr Result result_of() {
    if constexpr (std::is_void_v<R>) return Result::None;
    else if constexpr (std::is_floating_point_v<R>) return Result::Float;
    else return sizeof(R) == 1 ? Result::Byte : sizeof(R) == 2 ? Result::Word : sizeof(R) == 8 && !std::is_pointer_v<R> ? Result::Qword : Result::Dword;
}
inline void push_x87(long double v) { asm volatile("fldt %0" : : "m"(v)); }
inline long double pop_x87() { long double v; asm volatile("fstpt %0" : "=m"(v)); return v; }
constexpr bool is_general(At p) { return p <= At::Ebp; }
constexpr bool is_xmm(At p) { return p >= At::Xmm0 && p <= At::Xmm7; }
inline uint32_t& general(guest::Regs& r, At p) { return (&r.eax)[uint32_t(p)]; }
inline float& vector(float (&xmm)[8][4], At p) { return xmm[uint32_t(p) - uint32_t(At::Xmm0)][0]; }
template <class R> constexpr At usual_place() { return std::is_void_v<R> ? At::None : std::is_floating_point_v<R> ? At::St0 : At::Eax; }
template <size_t N, At... In> constexpr std::array<At, N> places() {
    static_assert(sizeof...(In) <= N, "more places than parameters");
    std::array<At, N> all;
    all.fill(At::Stack);
    [[maybe_unused]] size_t i = 0;
    ((all[i++] = In), ...);
    return all;
}
template <class T, At P> T fetch(guest::Call& c, [[maybe_unused]] const uint32_t*& stack, [[maybe_unused]] long double st0) {
    if constexpr (P == At::Stack) return guest::detail::take<T>(stack);
    else if constexpr (P == At::St0) return T(st0);
    else {
        static_assert(guest::detail::slots<T> == 1, "one register holds 4 bytes");
        uint32_t word;
        if constexpr (is_xmm(P)) std::memcpy(&word, &vector(c.xmm, P), 4);
        else word = general(c.r, P);
        const uint32_t* p = &word;
        return guest::detail::take<T>(p);
    }
}
template <auto Fn, Convention C, At Out, At... In> struct Glue;
template <class R, class... A, R (*Fn)(A...), Convention C, At Out, At... In> struct Glue<Fn, C, Out, In...> {
    static constexpr std::array<At, sizeof...(A)> from = places<sizeof...(A), In...>();
    static constexpr bool takes_st0 = ((In == At::St0) || ...);
    static_assert(((In == At::St0) + ... + 0) <= 1, "only the top of the x87 stack");
    static_assert(std::is_void_v<R> == (Out == At::None), "a result needs a place, and only a result");
    static constexpr Result result = result_of<R>();
    static constexpr Binding binding(const char* module, addr at, const char* name) {
        uint32_t slots = 0;
        [[maybe_unused]] size_t i = 0;
        ((slots += from[i++] == At::Stack ? guest::detail::slots<A> : 0), ...);
        return {module, at, name, &run, C, result, uint8_t(slots), Out, takes_st0};
    }
    static void run(guest::Call& c) { run(c, std::index_sequence_for<A...>()); }
    template <size_t... I> static void run(guest::Call& c, std::index_sequence<I...>) {
        [[maybe_unused]] const uint32_t* stack = c.args;
        [[maybe_unused]] const long double st0 = takes_st0 ? pop_x87() : 0;
        struct Pack { std::tuple<A...> t; } pack{std::tuple<A...>{fetch<A, from[I]>(c, stack, st0)...}}; // braces: from left to right
        if constexpr (Out == At::None) std::apply(Fn, pack.t);
        else {
            const R value = std::apply(Fn, pack.t);
            if constexpr (Out == At::St0) push_x87(value);
            else if constexpr (is_xmm(Out)) { static_assert(std::is_same_v<R, float>); vector(c.xmm, Out) = value; }
            else if constexpr (Out == At::Eax && !std::is_floating_point_v<R>) guest::detail::give<R>(c.r, value);
            else { static_assert(sizeof(R) == 4 || std::is_pointer_v<R>); uint32_t word[2]; std::memcpy(word, &value, sizeof(R)); general(c.r, Out) = word[0]; }
        }
    }
};
} // namespace detail

// The C++ function has the parameters of the original; the first one of a Thiscall is the object.
template <auto Fn, Convention C = Convention::Thiscall> constexpr Binding bind(const char* module, addr at, const char* name) {
    using R = decltype(std::function{Fn})::result_type;
    Binding b;
    if constexpr (C == Convention::Thiscall) b = detail::Glue<Fn, C, detail::usual_place<R>(), At::Ecx>::binding(module, at, name);
    else b = detail::Glue<Fn, C, detail::usual_place<R>()>::binding(module, at, name);
    b.function = &image::kKey<Fn>;                 // here: a member function is wrapped further down
    return b;
}

template <auto Fn, Convention C = Convention::Cdecl> constexpr Binding bind_library(const char* module, addr at, const char* name) {
    Binding b = bind<Fn, C>(module, at, name);
    b.library = true;
    return b;
}

// One line of a table. tools/port_inventory.py reads the address and the name, so keep them together in this form.
template <auto Fn> constexpr Binding function(addr at, const char* name) { return bind<Fn, Convention::Cdecl>("xmen", at, name); }
template <auto Fn> constexpr Binding function_std(addr at, const char* name) { return bind<Fn, Convention::Stdcall>("xmen", at, name); }
template <auto Fn> constexpr Binding method(addr at, const char* name) { return bind<Fn, Convention::Thiscall>("xmen", at, name); }
// Functions with a convention of their own: first the place of the result (At::None without one), then those of the parameters in
// the order of the C++ function. Parameters without a place are on the stack. registers_std removes them itself (ret N).
//   registers<&find, At::Eax, At::Edi>(0x401000, "zge::find")          Node* find(Table* edi, uint32_t key on the stack)
template <auto Fn, At Out, At... In> constexpr Binding registers(addr at, const char* name) {
    Binding b = detail::Glue<Fn, Convention::Cdecl, Out, In...>::binding("xmen", at, name);
    b.function = &image::kKey<Fn>;
    return b;
}
template <auto Fn, At Out, At... In> constexpr Binding registers_std(addr at, const char* name) { return detail::Glue<Fn, Convention::Stdcall, Out, In...>::binding("xmen", at, name); }

// ---- calls of functions that are still original code ----------------------------------------------------
addr place(const char* module, addr at);           // where the function is in this process

namespace detail {
// Runs the original with these registers and leaves them as it returned. st0 is passed on the x87 stack; `result` receives the top of it.
void invoke(addr function, guest::CpuState&, std::span<const uint32_t> stack, const long double* st0, long double* result);
struct Passing { guest::CpuState& f; uint32_t* stack; long double st0 = 0; };
template <class T> void pass(Passing& to, At p, T v) {
    uint32_t w[2] = {};
    if constexpr (std::is_pointer_v<T>) w[0] = guest::to_guest(v);
    else if constexpr (std::is_floating_point_v<T>) { if (p == At::St0) { to.st0 = v; return; } if constexpr (sizeof v <= sizeof w) std::memcpy(w, &v, sizeof v); }
    else std::memcpy(w, &v, sizeof v);
    if (p == At::Stack) for (uint32_t i = 0; i < guest::detail::slots<T>; ++i) *to.stack++ = w[i];
    else if (is_xmm(p)) std::memcpy(&vector(to.f.xmm, p), w, 4);
    else general(to.f.r, p) = w[0];
}
template <class R, At Out> R answer(guest::CpuState& f, long double st0) {
    if constexpr (std::is_void_v<R>) return;
    else if constexpr (Out == At::St0) return R(st0);
    else if constexpr (is_xmm(Out)) return vector(f.xmm, Out);
    else if constexpr (std::is_pointer_v<R>) return guest::ptr<std::remove_pointer_t<R>>(general(f.r, Out));
    else if constexpr (std::is_same_v<R, bool>) return uint8_t(general(f.r, Out)) != 0; // the rest is garbage
    else if constexpr (std::is_floating_point_v<R>) return std::bit_cast<R>(general(f.r, Out));
    else if constexpr (sizeof(R) == 8) return R(uint64_t(f.r.edx) << 32 | f.r.eax);
    else return R(general(f.r, Out));
}
template <class R, At Out, class... A> R call_original(addr function, const std::array<At, sizeof...(A)>& to, A... args) {
    uint32_t words[(1 + ... + guest::detail::slots<A>)];
    guest::CpuState f{};
    Passing p{f, words};
    [[maybe_unused]] size_t i = 0;
    [[maybe_unused]] bool takes_st0 = false;
    ((takes_st0 |= to[i] == At::St0, pass(p, to[i], args), ++i), ...);
    long double st0 = 0;
    invoke(function, f, {words, p.stack}, takes_st0 ? &p.st0 : nullptr, Out == At::St0 ? &st0 : nullptr);
    return answer<R, Out>(f, st0);
}
} // namespace detail
template <class Signature> struct Original;
// Original<int(Thing*, int)>{"logix", 0x10001000}(thing, 3)
template <class R, class... A> struct Original<R(A...)> {
    const char* module;
    addr at;
    Convention convention = Convention::Thiscall;
    R operator()(A... args) const { return call(place(module, at), convention, args...); }
    static R call(addr function, Convention c, A... args) {
        std::array<At, sizeof...(A)> to;
        to.fill(At::Stack);
        if constexpr (sizeof...(A) > 0) if (c == Convention::Thiscall) to[0] = At::Ecx;
        return detail::call_original<R, detail::usual_place<R>()>(function, to, args...);
    }
};
// The same with places as in registers<>: OriginalAt<Node*(Table*, uint32_t), At::Eax, At::Edi>{0x401000}(table, key)
template <class Signature, At Out, At... In> struct OriginalAt;
template <class R, class... A, At Out, At... In> struct OriginalAt<R(A...), Out, In...> {
    addr at;
    R operator()(A... args) const { return call(place("xmen", at), args...); }
    static R call(addr function, A... args) { return detail::call_original<R, Out>(function, detail::places<sizeof...(A), In...>(), args...); }
};
// An object on the guest's stack, for original functions that take the address of a local variable of their caller. Zeroed.
addr push_stack(uint32_t bytes);                   // returns the new end of the stack
void pop_stack(uint32_t bytes);
template <class T> class Temporary {
    static_assert(alignof(T) <= 4);
    static constexpr uint32_t kBytes = (sizeof(T) + 15) & ~15u;
    T* object_ = ::new (guest::ptr(push_stack(kBytes))) T{};
public:
    Temporary() = default;
    ~Temporary() { pop_stack(kBytes); }
    Temporary(const Temporary&) = delete;
    Temporary& operator=(const Temporary&) = delete;
    T& operator*() const { return *object_; }
    T* operator->() const { return object_; }
};

// Virtual function in the given slot of the object's table.
template <class R, class... A> R virtual_call(void* object, uint32_t slot, A... args) {
    const addr table = *static_cast<const addr*>(object);
    return Original<R(void*, A...)>::call(guest::ref<addr>(table + slot * 4), Convention::Thiscall, object, args...);
}

// The next call of original code finds its arguments this many bytes below those of the rewritten function, as in the original: count what
// that pushes, return address and arguments of the call included. Only for functions that call back into any part of the game: what the
// callback reads from old stack is then the same in both versions.
void call_at_depth(uint32_t bytes);
// The local variables of a function that begins with push ebp; mov ebp, esp; and esp, -alignment, where the original has them. For functions
// that call something which reads what they left on the stack.
class AlignedFrame {
    addr end_;
    uint32_t depth_;
public:
    AlignedFrame(uint32_t alignment, uint32_t bytes);  // bytes: what it takes after that, saved registers included
    uint32_t depth(uint32_t pushed) const { return depth_ + pushed; } // for call_at_depth and Deeper
    template <class T> T& at(uint32_t offset) const { return guest::ref<T>(end_ + offset); } // [esp + offset] of the original
};
// While it lives, one rewritten function calls another one, which counts its depth from its own arguments: these lie so many bytes lower.
class Deeper {
    uint32_t bytes_;
public:
    explicit Deeper(uint32_t bytes);
    ~Deeper();
    Deeper(const Deeper&) = delete;
    Deeper& operator=(const Deeper&) = delete;
};

// For a number that the original never sets and still hands to others, like the fourth one of a vector: 0, but in a comparison a NaN that
// marks every word it gets into, also by arithmetic, as garbage.
float undefined_number();

// For the allocators of the game: this memory is free from now on, or in use again. What a function leaves in memory that is free when it
// ends does not count as a difference. Leave out what the allocator itself keeps in a free block.
void block_released(addr first, uint32_t bytes);
void block_taken(addr first, uint32_t bytes);
// The same for an original allocator that runs inside a comparison: called in front of it, with the registers and arguments of the call,
// and behind it, when eax holds its result.
using Watch = void (*)(const guest::Call&, bool after);
void watch(addr at, Watch);                        // before the function is installed

// Memory where the original leaves what happened to be on its stack: the fourth word of a vector, padding. Write 0 there and say so with
// this; the comparison then skips it, and the report counts the bytes. No effect outside check mode.
void garbage(const void*, uint32_t bytes);

// ---- installing ---------------------------------------------------------------------------------------
enum class Mode : uint8_t { Native, Check, Original };
Mode mode_from_environment();
bool skipped(std::string_view name);               // named in XMN_PORT_SKIP. A function that C++ code calls directly has to ask for itself
void install(std::span<const Binding>, Mode);      // after the modules are mapped, before the game starts; may be called for each table
// Instead of a module that is not loaded any more: the other modules import these functions by name, and Original finds them by the old
// address. "library" are those that change something outside the memory of the game: a comparison ends there. Before the other modules are loaded.
void provide(std::span<const Binding>);
struct Total { uint32_t functions = 0, library = 0, compared = 0, different = 0, never_compared = 0, never_called = 0, undeclared = 0, changing = 0; uint64_t device_calls = 0, sound_calls = 0; }; // functions: without library
Total report();                                    // logs the summary of check mode and writes XMN_PORT_REPORT
} // namespace xmn::port
