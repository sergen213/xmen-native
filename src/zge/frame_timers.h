#pragma once
// Stopwatches around the parts of a picture. In missions none is ever started; they are only closed and emptied after each picture.
// Comparisons end where the performance counter is asked, so these are proven by reading and by the course of the missions only.
#include "zge/math.h"
#include <cstddef>

namespace xmn::zge {
struct Ticks { uint32_t low, high; };                   // of the performance counter
struct FrameTimers {
    struct Timer { uint8_t unknown_00[0x1c]; float total; Ticks start; uint8_t running, unknown_29[7]; } timers[24];
    struct { uint32_t timer; float milliseconds; } open[24];
    Ticks start;                                        // +540, of the innermost one since it was entered or left
    uint32_t count, depth;
};
static_assert(sizeof(FrameTimers::Timer) == 0x30 && offsetof(FrameTimers, open) == 0x480 && offsetof(FrameTimers, start) == 0x540);

x87 milliseconds_of(uint32_t ticks, float scale);       // scale: 1000
bool close_timer(FrameTimers*);                         // the innermost one; false: none was open
void end_frame_timers(FrameTimers*);                    // closes all; every 240 pictures forgets them
} // namespace xmn::zge
