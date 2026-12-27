#pragma once
// The four controllers as the game itself sees them; menus read the inputs directly.
#include "world/original.h"

namespace xmn::world {
constexpr uint32_t kPadButtons = 22;                       // and axes; each has a strength
struct PadInput {                                          // what the device says
    uint32_t pad, flags;                                   // flags: 1 there is a controller
    uint32_t held, changed;                                // masks of buttons
    uint32_t unknown_10, wanted;                           // wanted: only these count
    float buttons[kPadButtons];
    uint32_t unknown_70, is_moved;                         // the second: buttons whose strength counts
};
static_assert(offsetof(PadInput, buttons) == 0x18 && offsetof(PadInput, is_moved) == 0x74);
struct PadState {
    enum : uint32_t { ComparesWithIgnored = 1, IgnoresHeld = 2, WaitsForAccept = 4, WaitsForBack = 8, WaitsForStart = 0x10, MayVibrate = 0x20, IsThere = 0x40 };
    uint32_t number;
    Ptr<PadInput> input;
    uint32_t held, changed;
    float now[kPadButtons], before[kPadButtons];
    uint32_t unknown_c0, ignored, flags;                   // ignored: buttons that were down when the game went on; all ones: none
};
static_assert(sizeof(PadState) == 0xcc && offsetof(PadState, before) == 0x68 && offsetof(PadState, ignored) == 0xc4);

int prepare_pads();
void set_pad_input(uint8_t pad, PadInput*);
void stop_vibrating();
bool is_held(uint32_t mask, uint8_t pad);
bool has_changed(uint32_t mask, uint8_t pad);              // together with is_held: was pressed just now
x87 strength_of(uint32_t button, uint8_t pad);
int update_pads(float dt);
} // namespace xmn::world
