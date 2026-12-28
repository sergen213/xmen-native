// The main loop: one step or one picture per pass (0x449840), and what depends on the number of pictures.
#include "core/log.h"
#include "game/internal.h"
#include "menus/program.h"
#include "win32/host.h"
#include "zge/material.h"
#include "zge/scene_view.h"
#include <chrono>
#include <thread>

namespace xmn::game {
namespace {
std::atomic<uint64_t> g_step{0};
std::atomic<void (*)(uint64_t)> g_step_hook{nullptr};
std::atomic<bool> g_lockstep{false}, g_draw_once{false};
std::atomic<int> g_picture_every{1};
int g_undrawn = 1;                                // steps since the last picture, in lockstep
StepClock g_clock;
int64_t g_start = 0, g_last_picture = 0;

constexpr guest::addr kBooked = 0x49cf1fc, kDue = 0x4ab6b44, kStart = 0x4ab6b48;
constexpr guest::addr kDecide = 0x449a00, kLeave = 0x449aa5;

// Films are decoded once per pass, and the loading threads share the device with this one.
bool may_wait() {
    if (global<uint32_t>(0x4aaf464) || global<uint32_t>(at::state) == 4) return false;
    const guest::addr films = global<guest::addr>(0x4aadd48) ? global<guest::addr>(0x4aadd4c) : 0;
    return !films || !global<guest::addr>(films);
}

void begin_step() {
    const uint64_t n = ++g_step;
    interface_update();
    state_step();
    physics_probe_step();
    if (const auto hook = g_step_hook.load()) hook(n);
}

// The first pass.
void start_clock() {
    g_start = win32::clock_ns();
    g_clock = {global<uint32_t>(kBooked)};
}
// What is due now. Books the time of a step; returns shortly before the next one, so that it gets the newest input. The original keeps the time
// in 32 bit floats, which lose whole milliseconds after some hours.
StepClock::Pass choose_pass(float* milliseconds) {
    const double now = double(win32::clock_ns() - g_start) / 1e6;
    *milliseconds = float(now);
    g_clock.booked = global<uint32_t>(kBooked);   // set to 0 when the device was lost
    StepClock::Pass pass;
    if (g_lockstep) {
        pass = g_undrawn < (may_wait() ? g_picture_every.load() : 1) ? StepClock::Pass::Step : StepClock::Pass::Picture;
        g_undrawn = pass == StepClock::Pass::Step ? g_undrawn + 1 : 0;
        if (pass == StepClock::Pass::Step) { g_clock.booked += 33; win32::advance_clock(33'000'000); }
    } else {
        pass = g_clock.next(now, (options().draw_once || g_draw_once) && may_wait());
    }
    if (pass == StepClock::Pass::Wait) {
        const double ms = g_clock.due_in(now);
        if (ms > 0.05) std::this_thread::sleep_for(std::chrono::duration<double, std::milli>(std::min(ms, 33.0)));
        return pass;
    }
    global<uint32_t>(kBooked) = g_clock.booked;
    if (pass == StepClock::Pass::Step) begin_step();
    return pass;
}
uint32_t draw_picture() {
    const int64_t now = win32::clock_ns();
    const double elapsed = double(now - g_last_picture) / 1e6;
    cells().material_rate = global<float>(0x4bdf174) * material_factor(elapsed);
    g_last_picture = now;
    zge::view_options().detail_scale = float(1 / std::max(options().draw_distance, 1.0));
    interface_update();
    const ViewForPicture view(elapsed);
    return guest::call(0x422f30);
}

// The same for the original loop: inside 0x449840, where it has read the counter and is about to compute the time.
void decide(guest::Call& c) {
    if (global<float>(kStart) <= 0) return start_clock(); // the original stores its start
    float now = 0;
    const StepClock::Pass pass = choose_pass(&now);
    if (pass == StepClock::Pass::Wait) {
        c.r.eip = kLeave;
        return;
    }
    global<uint8_t>(kDue) = pass == StepClock::Pass::Step;
    global<float>(0x49cf200) = global<float>(0x800c94);
    float* locals = reinterpret_cast<float*>(c.args); // esp
    locals[2] = now;
    locals[3] = global<float>(0x800c94);
    c.r.eax = g_clock.booked;
    c.r.eip = kDecide;
}
void draw(guest::Call& c) { c.r.eax = draw_picture(); }
} // namespace

uint64_t step() { return g_step.load(std::memory_order_relaxed); }
void set_step_hook(void (*hook)(uint64_t)) { g_step_hook = hook; }
void set_lockstep(bool on) { g_lockstep = on; }
void set_draw_steps_once(bool on) { g_draw_once = on; }
void set_picture_every(int steps) { g_picture_every = std::max(steps, 1); }

void plan_loop(Plan& plan) {
    menus::program::HostOptions& host = menus::program::host_options();
    host.clock_starts = &start_clock;
    host.choose = [](float* milliseconds) {
        using menus::program::Pass;
        switch (choose_pass(milliseconds)) {
        case StepClock::Pass::Step: return Pass::Step;
        case StepClock::Pass::Picture: return Pass::Picture;
        default: return Pass::Nothing;
        }
    };
    host.draw = [] { draw_picture(); };
    plan.before(0x449875, "f30f1005486bab04", "game step", &decide);
    plan.call(0x449a29, 0x422f30, "game picture", &draw, 0);
    // zge::update_material, and the original of it as long as the two are compared
    cells().material_random = 0xdeadbeef;
    const uint32_t rate = address(cells().material_rate), random = address(cells().material_random);
    zge::set_material_clock(rate, random);
    plan.operand(0x43e0e6, "f30f590574f1bd04", rate);
    plan.operand(0x43e651, "8b1578f1bd04", random);
    plan.operand(0x43e6a1, "891578f1bd04", random);
    plan.operand(0x43e6c6, "8b0d78f1bd04", random);
    plan.operand(0x43e6d8, "8b1578f1bd04", random);
    plan.operand(0x43e6fb, "890d78f1bd04", random);
}
} // namespace xmn::game
