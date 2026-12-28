#pragma once
// Errors. The program's Lua leaves them with setjmp and longjmp. Here an error is a Failure, thrown and caught inside this module. Where
// code of the program (guest code) lies between the two, the frames of the program are dropped first (guarded_call, caught).
#include "lua/object.h"
#include <initializer_list>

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

int32_t run_protected(State*, addr function, void* data);                        // luaD_rawrunprotected
[[noreturn]] void throw_status(State*, int32_t status);                          // luaD_throw
void run_error(State*, addr text);                                               // luaG_runerror of the program; does not return
void error_message(State*);                                                      // luaG_errormsg: the handler of the protected call, then throw
}
