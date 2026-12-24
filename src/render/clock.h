#pragma once
#include <cstdint>
#include <ctime>

namespace xmn::render {
inline int64_t now_ns() { // CLOCK_MONOTONIC, as Frame::recorded_ns
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1'000'000'000ll + t.tv_nsec;
}
inline int64_t thread_cpu_ns() { // time this thread was running; unlike the clock, it does not count other programs
    timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return t.tv_sec * 1'000'000'000ll + t.tv_nsec;
}

// Spaces pictures evenly. Deadlines follow each other at the exact interval, so one late picture does not shift the rest;
// after a longer stall the count starts anew instead of catching up.
class Pacer {
public:
    // The time at which the next picture may appear, given that it is ready now.
    int64_t next(int64_t now, int64_t interval) {
        if (interval <= 0) { deadline_ = 0; return now; }
        deadline_ += interval;
        if (deadline_ < now - interval / 2 || deadline_ > now + interval) deadline_ = now;
        return deadline_;
    }
    void wait(int64_t interval) { // sleeps without spinning; the thread's timer slack should be small
        const int64_t until = next(now_ns(), interval);
        const timespec t{until / 1'000'000'000, until % 1'000'000'000};
        while (interval > 0 && clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, nullptr) != 0) {}
    }
private:
    int64_t deadline_ = 0;
};
} // namespace xmn::render
