#pragma once
// Which functions of the original program does the game really enter? Development only.
//
//   XMN_COVERAGE=FILE                 where the result goes: "address caller", in the order of the first calls
//   XMN_COVERAGE_FUNCTIONS=LIST       the functions, one per line, beginning with the address in hexadecimal
//
// Every function begins with a breakpoint that is taken away when it is hit, so the game runs at full speed and plays the same course.
// "caller" is the return address of the first call: for virtual functions it is the only trace of who calls them.
namespace xmn::port {
void coverage_begin();                             // after everything else has changed the program, before it starts
void coverage_end();                               // writes the result
} // namespace xmn::port
