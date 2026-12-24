#pragma once
// Game controllers. All of them drive the one controller the game sees (win32/input.h); the last one used is in charge.
#include "core/config.h"
#include "win32/input.h"
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_gamepad.h>
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace xmn::app {
// Where a binding leads: a button or a direction of an axis of the game's controller, or a key.
struct PadTarget {
    enum class Kind : uint8_t { Button, Axis, Key } kind;
    uint8_t index;                                // PadButton; 0 to 4 for x, y, z, rx, ry; DirectInput key code
    int8_t sign = 1;
    bool operator==(const PadTarget&) const = default;
};
std::optional<PadTarget> pad_target(const ActionInfo&);

class Gamepads {
public:
    // Everything the game gets to know passes here, so that it can be recorded and replayed.
    struct Sink {
        std::function<void(int slot, std::string name)> connect;
        std::function<void(int slot)> disconnect;
        std::function<void(int slot, const win32::input::PadState&)> state;
        std::function<void(uint8_t dik, bool down)> key;
    };
    Gamepads(const Settings&, Sink);
    ~Gamepads();
    Gamepads(const Gamepads&) = delete;
    Gamepads& operator=(const Gamepads&) = delete;

    void set_settings(const Settings&);
    // Main thread only from here on.
    bool open();                                  // starts SDL's gamepad support; controllers arrive as events
    bool handle(const SDL_Event&);                // true when the event was one of a controller
    void update();                                // once per loop: vibration
    void focus(bool);
    // In the original the right stick turns the view of Wolverine (0 in [0x8bda00]) the wrong way round, unlike that of Nightcrawler and
    // unlike the mouse. Call with true while he is played, except in the Classic profile.
    void mirror_camera(bool);
    bool any() const { return active_ != 0; }
    SDL_GamepadType type() const;                 // of the controller in charge, for button pictures
private:
    struct Pad {
        SDL_Gamepad* device;
        std::string name;
        std::array<int16_t, SDL_GAMEPAD_AXIS_COUNT> axes{};
        std::array<bool, SDL_GAMEPAD_BUTTON_COUNT> buttons{};
    };
    struct Route { uint8_t control; PadTarget target; }; // control: a button, or from kAxes on two directions per axis
    void add(SDL_JoystickID);
    void remove(SDL_JoystickID);
    void take_over(SDL_JoystickID);
    void send();
    void stop_motors(Pad&);

    Sink sink_;
    std::vector<Route> routes_;
    double dead_zone_[2]{}, trigger_dead_zone_ = 0, sensitivity_ = 1, vibration_ = 1;
    bool invert_x_ = false, invert_y_ = false, mirrored_ = false;
    bool open_ = false, focused_ = true;
    std::map<SDL_JoystickID, Pad> pads_;
    SDL_JoystickID active_ = 0;
    win32::input::PadState sent_;
    std::array<bool, 256> keys_{};
    uint16_t motors_[2]{};
    uint64_t motors_at_ = 0;
};
} // namespace xmn::app
