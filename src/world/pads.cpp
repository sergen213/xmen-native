#include "world/pads.h"
#include <algorithm>
#include <iterator>

namespace xmn::world {
namespace {
namespace old = original;
constexpr uint32_t kPads = 4, kNoButtons = 0xffffffff;
std::span<PadState> all_pads() { return {old::pads(), kPads}; }
// A button that was down when a menu closed must be let go before the game hears of it.
void wait_for(PadState& p, uint32_t flag, uint32_t button) {
    if (!(p.flags & flag)) return;
    const bool was_down = p.ignored != kNoButtons && p.ignored & button;
    if (was_down && p.held & button) {
        p.flags &= ~flag;
        return;
    }
    p.changed &= ~button;
    if (p.held & button) p.held &= ~button;
    else p.flags &= ~flag;
}
}
int prepare_pads() {
    uint32_t number = 0;
    for (PadState& p : all_pads()) {
        p.number = number;
        p.input = to_ptr(old::create_pad_input(0));     // not the number: each input finds the next free controller itself
        p.held = p.changed = 0;
        std::fill(std::begin(p.now), std::end(p.now), 0.0f);
        std::fill(std::begin(p.before), std::end(p.before), 0.0f);
        p.ignored = kNoButtons;
        p.flags = 0;
        if (old::pad_may_vibrate(p.input.get())) p.flags |= PadState::MayVibrate;
        old::set_pad_of_gui(old::screen_gui(), number, p.input.get());
        ++number;
    }
    return 1;
}
void set_pad_input(uint8_t pad, PadInput* input) { old::pads()[pad].input = to_ptr(input); }
void stop_vibrating() { for (PadState& p : all_pads()) old::vibrate(p.input.get(), 0, 0, 0, 0); }
bool is_held(uint32_t mask, uint8_t pad) { return old::pads()[pad].held & mask; }
bool has_changed(uint32_t mask, uint8_t pad) { return old::pads()[pad].changed & mask; }
x87 strength_of(uint32_t button, uint8_t pad) {
    const PadState& p = old::pads()[pad];
    return p.input->is_moved & 1u << (button & 31) ? p.now[button] : 0.0f;
}
int update_pads(float) {
    constexpr uint32_t kBack = 0x10, kAccept = 0x80, kStart = 0x4000; // INFERENCE: the first
    old::read_pads();
    for (PadState& p : all_pads()) {
        const PadInput& input = *p.input;
        p.held = input.held & input.wanted;
        p.changed = input.changed & input.wanted;
        p.unknown_c0 = input.unknown_70;
        std::copy(std::begin(p.now), std::end(p.now), p.before);
        for (uint32_t i = 0; i < kPadButtons; ++i) p.now[i] = input.is_moved & 1u << i ? input.buttons[i] : 0.0f;
        if (p.flags & PadState::IgnoresHeld) {
            p.ignored = p.held;
            if (p.flags & PadState::WaitsForBack) p.ignored &= ~kBack;
            if (p.flags & PadState::WaitsForAccept) p.ignored &= ~kAccept;
            if (p.flags & PadState::WaitsForStart) p.ignored &= ~kStart;
            p.flags &= ~PadState::IgnoresHeld;
        }
        wait_for(p, PadState::WaitsForBack, kBack);
        wait_for(p, PadState::WaitsForAccept, kAccept);
        wait_for(p, PadState::WaitsForStart, kStart);
        if (p.flags & PadState::ComparesWithIgnored) {
            if (p.ignored != kNoButtons) {
                p.changed = p.held ^ p.ignored;
                p.ignored = kNoButtons;
            }
            p.flags &= ~PadState::ComparesWithIgnored;
        }
        if (input.flags & 1) p.flags |= PadState::IsThere;
        else p.flags &= ~PadState::IsThere;
    }
    return 1;
}
} // namespace xmn::world
