#include "zge/frame_timers.h"
#include "port/port.h"

namespace xmn::zge {
namespace {
using guest::addr;
using guest::ref;
constexpr addr kQueryCounter = 0x7aa13c, kQueryFrequency = 0x7aa0e0, kPictures = 0x4ab6c90; // the first two: of the imports
Ticks ask(addr question) {
    const port::Temporary<Ticks> answer;
    port::Original<int(Ticks*)>::call(ref<addr>(question), port::Convention::Stdcall, &*answer);
    return *answer;
}
} // namespace

x87 milliseconds_of(uint32_t ticks, float scale) {
    const Ticks f = ask(kQueryFrequency);
    return x87(scale) / x87(uint64_t(f.high) << 32 | f.low) * x87(ticks);
}

bool close_timer(FrameTimers* t) {
    const Ticks now = ask(kQueryCounter);
    const float spent = float(milliseconds_of(now.low - t->start.low, 1000));
    if (t->depth) t->open[t->depth - 1].milliseconds += spent;
    if (!t->depth) return false;
    const auto& left = t->open[--t->depth];
    const float total = left.milliseconds;
    t->timers[left.timer].total += total;
    if (t->depth) t->open[t->depth - 1].milliseconds += total;
    t->start = ask(kQueryCounter);
    return true;
}

void end_frame_timers(FrameTimers* t) {
    constexpr uint32_t kKept = 240;
    while (close_timer(t)) {}
    for (uint32_t i = 0; i < t->count; ++i) {
        FrameTimers::Timer& timer = t->timers[i];
        if (timer.running) {
            timer.running = 0;
            timer.total = 0;
            timer.start = ask(kQueryCounter);
        } else {
            ask(kQueryCounter);                          // the original makes a time of it that nothing takes (0x4b0410)
        }
    }
    if (++ref<uint32_t>(kPictures) == kKept) {
        t->count = 0;
        ref<uint32_t>(kPictures) = 0;
    }
}
} // namespace xmn::zge
