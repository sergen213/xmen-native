// The main loop: messages of Windows, then one step of the game or one picture.
#include "menus/original_program.h"
#include "world/pads.h"
#include "zge/engine.h"
#include "zge/math.h"
#include "zge/renderer.h"
#include <algorithm>
#include <limits>

namespace xmn::menus::program {
using zge::x87;
HostOptions& host_options() {
    static HostOptions o;
    return o;
}
namespace {
// 30.3 steps a second: one is due after 33 1/3 milliseconds, but only 33 are booked.
constexpr float kStepTime = 100.0f / 3, kLate = 500;
constexpr uint32_t kBookedPerStep = 33;
constexpr float kPerSecond = 1000;

// As the original loads a number without a sign: in two parts, whose sum is rounded.
x87 rounded(int64_t v) {
    constexpr int64_t kSign = std::numeric_limits<int64_t>::min();
    return x87(v & ~kSign) - x87(v & kSign);
}
float milliseconds_since(int64_t counter, float start) { return float(rounded(counter) * kPerSecond / rounded(original::engine().frequency) - start); }
void measure_rate(float now, uint32_t every, original::RateMeter& meter, float& rate) {
    if (meter.count > every) {
        const float milliseconds = float((x87(now) - meter.since) / x87(meter.count));
        if (milliseconds != 0) rate = 1000.0f / milliseconds;
        meter.since = now;
        meter.count = 0;
    }
    ++meter.count;
}
Pass choose_pass(float* now) {
    original::EngineState& e = original::engine();
    *now = milliseconds_since(e.counter, original::clock().start);
    if (*now - x87(e.booked) > kLate) e.booked = uint32_t(int64_t(x87(*now) - kStepTime)); // it was held up: the steps in between do not happen
    if (*now - x87(e.booked) < kStepTime) return Pass::Picture;
    e.booked += kBookedPerStep;
    return Pass::Step;
}
void draw_picture() {
    if (host_options().draw) host_options().draw();
    else zge::show_frame();
    ++original::engine().pictures;
    original::update_films();
}
void make_step() {
    constexpr float kSeconds = 1 / 30.0f;
    world::update_pads(original::step_time());
    zge::run_engine(kSeconds);
    original::device_is_new() = 0;
}
// The pointer of Windows stays in the middle during play. In the menus it cannot leave the picture to the right or below.
void hold_pointer() {
    constexpr int32_t kEdge = 10;
    const int32_t width = original::window_width(), height = original::window_height();
    if (!original::menu_has_pointer()) {
        original::call_windows<int32_t>(original::kSetPointer, width >> 1, height >> 1);
        return;
    }
    struct Place { int32_t x, y; };
    const port::Temporary<Place> at;
    original::call_windows<int32_t>(original::kPointerPlace, &*at);
    original::call_windows<int32_t>(original::kSetPointer, std::min(at->x, width - kEdge), std::min(at->y, height - kEdge));
}
} // namespace

void measure_picture_rate(float now) { measure_rate(now, 30, original::picture_meter(), original::picture_rate()); }
void measure_step_rate(float now) { measure_rate(now, 60, original::step_meter(), original::step_rate()); }
int run_pass() {
    original::EngineState& e = original::engine();
    original::Clock& clock = original::clock();
    original::call_windows<int32_t>(original::kCounter, &e.counter);
    float now = 0;
    if (!original::has_focus()) clock.is_step = 0;
    else if (clock.start > 0) {
        const Pass pass = host_options().choose ? host_options().choose(&now) : choose_pass(&now);
        if (pass == Pass::Nothing) return 1;
        e.step_time = kStepTime;
        clock.is_step = pass == Pass::Step;
    } else {
        clock.start = milliseconds_since(e.counter, 0);
        if (host_options().clock_starts) host_options().clock_starts();
    }
    if (!clock.run_time) {
        clock.run_time = e.booked;
        return 1;
    }
    if (clock.is_step) {
        measure_step_rate(now);
        make_step();
    } else if (e.draws) {
        measure_picture_rate(now);
        draw_picture();
    }
    clock.run_time += uint32_t(kStepTime * 10);
    return 1;
}
void run() {
    constexpr uint32_t kForever = ~0u;
    const port::Temporary<int32_t> count_before;
    while (!original::sounds_end() && !original::game_ends()) {
        if (const addr s = original::device_semaphore()) original::call_windows<uint32_t>(original::kWaitFor, s, kForever);
        restore_device();
        read_messages();
        if (original::has_focus()) hold_pointer();
        if (!original::is_paused()) {
            if (original::device_is_outdated()) {
                resize();
                original::device_is_outdated() = 0;
            }
            if (original::stores_keys()) {
                input::read_settings();
                input::read_keys();
                original::stores_keys() = 0;
            }
            if (!run_pass()) return;
        }
        if (const addr s = original::device_semaphore()) {
            original::call_windows<int32_t>(original::kReleaseSemaphore, s, 1, &*count_before);
            original::call_windows<void>(original::kSleep, 0u);
        }
    }
}
} // namespace xmn::menus::program
