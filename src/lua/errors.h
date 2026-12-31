#pragma once
// Errors. The program's Lua leaves them with setjmp and longjmp. Here an error is a Failure, thrown and caught inside this module. Where
// code of the program (guest code) lies between the two, the frames of the program are dropped first (guarded_call, caught).
#include "lua/object.h"
#include "port/port.h"
#include <array>
#include <initializer_list>
#include <utility>

namespace xmn::lua {
enum Status : int32_t { kOk = 0, kRunError = 1, kFileError, kSyntaxError, kMemoryError, kHandlerError };

struct Failure {
    int32_t status;
};

// A call of guest code from inside Lua. An error raised further down, from whatever handler, comes back here as a Failure.
uint32_t guarded_call(addr function, std::initializer_list<uint32_t> args);
// For a handler that guest code calls: hands a Failure on to the innermost guarded_call. The guest frames above it are dropped, their
// exception handlers unwound as longjmp does.
[[noreturn]] void hand_over(int32_t status);
// Around a handler that may raise.
template <guest::Handler Run> void caught(guest::Call& c) {
    int32_t status = kOk;
    try {
        Run(c);
    } catch (const Failure& failure) {
        status = failure.status;
    }
    if (status != kOk) hand_over(status);
}

// The table of bindings with every handler so wrapped: every one of these may be called by code of the program and may raise.
namespace detail {
template <const auto& Table, size_t I> void raising(guest::Call& c) { caught<Table[I].run>(c); }
template <const auto& Table, size_t... I> constexpr std::array<port::Binding, sizeof...(I)> guard(std::index_sequence<I...>) {
    std::array<port::Binding, sizeof...(I)> all{Table[I]...};
    ((all[I].run = &raising<Table, I>), ...);
    return all;
}
}
template <const auto& Table> constexpr auto kGuarded = detail::guard<Table>(std::make_index_sequence<std::size(Table)>());

int32_t run_protected(State*, addr function, void* data);                        // luaD_rawrunprotected
[[noreturn]] void throw_status(State*, int32_t status);                          // luaD_throw
// ldebug.c's messages. `arguments` are words as in the va_list of a 32-bit caller: a text is given by its address.
[[noreturn]] void run_error(State*, addr text);                                  // luaG_runerror of a text without %
[[noreturn]] void run_error_list(State*, const char* format, const uint32_t* arguments);
[[noreturn]] void type_error(State*, const Value*, addr operation);              // luaG_typeerror: "attempt to <operation> ..."
[[noreturn]] void concat_error(State*, const Value*, const Value*);
[[noreturn]] void arithmetic_error(State*, const Value*, const Value*);
[[noreturn]] void order_error(State*, const Value*, const Value*);
[[noreturn]] void error_message(State*);                                         // luaG_errormsg: the handler of the protected call, then throw
}
