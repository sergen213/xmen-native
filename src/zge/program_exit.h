#pragma once
// The end of the program: what atexit() was told is run, the newest first, and the process ends. In the place of msvcr71's list, so that
// what is left of the original (Havok) registers here, too.
#include "port/port.h"

namespace xmn::zge {
int at_exit(port::addr function);                       // a destructor of a static object, cdecl without arguments; 0
void run_exit_functions();                              // each one once
[[noreturn]] void exit_program(int32_t code);           // on a guest thread
} // namespace xmn::zge
