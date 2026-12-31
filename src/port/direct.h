#pragma once
// Direct calls (runtime/guest.h) as a choice of the player or developer, and what they leave over.
//
//   XMN_DIRECT=off|on|strict   on: a call of a rewritten function runs it at once. strict: the same, and every call that still enters the
//                              32-bit segment is logged when first seen, with its count at the end. off (default) and check and original mode: through the segment
//   XMN_DIRECT_STATS=FILE      one line per step: step, entries into the segment, calls out of it, microseconds since the step before
#include "port/port.h"

namespace xmn::port {
void direct_begin(Mode);            // before the game is set up
void direct_step(uint32_t step);    // before every step of the game
void direct_report();               // at the end
} // namespace xmn::port
