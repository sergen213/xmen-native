#pragma once
// In which order does a run enter functions of the original program? For two runs that part although they compute the same. Development only.
//
//   XMN_ORDER=FILE                a line for each step: number, entries, a hash of the sequence of functions
//   XMN_ORDER_FUNCTIONS=LIST      the functions, one per line, beginning with the address in hexadecimal
//   XMN_ORDER_FULL=FIRST:LAST     of these steps every entry goes to FILE.full as a line: step, function, caller, ecx, eax, two arguments
//
// Compare with tools/compare_order.py. Slow: two signals for every entry.
#include <cstdint>
namespace xmn::port {
void order_begin();                                // after everything else has changed the program, before it starts
void order_step(uint32_t step);                    // what follows belongs to this step
} // namespace xmn::port
