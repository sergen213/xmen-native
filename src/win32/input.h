#pragma once
// Host side of DirectInput (dinput8.cpp). The main thread reports what the user does, the game reads it through its
// DirectInput devices. Every function is safe on any thread.
#include <array>
#include <cstdint>
#include <string>

namespace xmn::win32::input {
constexpr int kMaxPads = 4;

struct Options {
    // Slot 0 is listed even without a controller, so the game loads its gamepad bindings at the start and a controller
    // that is plugged in later works at once. Off: only connected controllers are listed, as Windows does.
    bool pad_always_listed = true;
    // The game looks for controllers only when its window gets the focus (0x623ddd). On: a new one is announced to it.
    bool announce_pads = true;
    // The game reads the state 30 times a second and misses a key that goes down and up in between. On: it is seen once.
    bool keep_short_presses = true;
};
inline constexpr Options kClassic{false, false, false};
void configure(const Options&);

// Call focus(true) before the game's window is told about its focus: it acquires the devices while handling that message.
// focus(false) releases all keys and buttons, and the game loses its devices until it acquires them again.
void focus(bool);

void key(uint8_t dik, bool down);                 // DirectInput key code, see dik_code() in app/keys.h
void tap_key(uint8_t dik);                        // one press that the game sees exactly once, however short
void mouse_motion(double dx, double dy);          // counts; fractions are kept for the next call
void mouse_button(int button, bool down);         // 0 left, 1 right, 2 middle, up to 7
void mouse_wheel(double notches);                 // positive = away from the user

// Controllers look like an Xbox 360 controller under Windows, the model the game has its own default bindings for.
enum PadButton : uint8_t { A, B, X, Y, LB, RB, Back, Start, LeftStick, RightStick, kPadButtons };
struct PadState {
    // Left stick, triggers (left positive, right negative), right stick; -32767 to 32767, positive = right and down.
    int32_t x = 0, y = 0, z = 0, rx = 0, ry = 0;
    int32_t pov = -1;                             // hundredths of a degree clockwise from up, -1 = centred
    uint16_t buttons = 0;                         // bit n = PadButton n
    bool operator==(const PadState&) const = default;
};
void connect_pad(int slot, std::string name);
void disconnect_pad(int slot);
void pad_state(int slot, const PadState&);

struct Rumble { float low = 0, high = 0; };       // 0 to 1: heavy motor on the left, light motor on the right
Rumble rumble(int slot);                          // what the game's effects ask for at this moment
} // namespace xmn::win32::input
