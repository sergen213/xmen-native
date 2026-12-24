#pragma once
// From the user's keys, mouse and controllers to what the game reads: bindings, and recording and playback by simulation step.
// The window, test scripts and playback all end in the same list of events.
#include <SDL3/SDL_scancode.h>
#include <array>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "core/config.h"
#include "win32/input.h"

namespace xmn::app {
enum class InputMode {
    Play,
    Menu,       // the game shows its pointer; bindings are off, so that arrows, Return and Escape always work
    Text        // the player types a name; the game reads letters as key codes
};

// What reaches the game. The numbers are listed in input.cpp beside the names used in recordings.
struct InputEvent {
    enum class Kind : uint8_t { Key, Text, Control, Pointer, Button, Wheel, GameKey, GameTap, GameMotion, GameButton, GameWheel, PadConnect, PadDisconnect, PadState };
    Kind kind{};
    std::array<int32_t, 7> v{};
    std::string text;
    bool operator==(const InputEvent&) const = default;
};
std::string to_line(uint64_t step, const InputEvent&);
bool from_line(std::string_view line, uint64_t& step, InputEvent&);
void deliver_to_game(const InputEvent&);

// A key or button of the host. Mouse buttons and the wheel follow the scancodes.
constexpr int kMouse1 = SDL_SCANCODE_COUNT, kWheelUp = kMouse1 + 5, kWheelDown = kMouse1 + 6, kHostControls = kMouse1 + 7;
int host_control(std::string_view name);              // as in Binding; -1 when unknown or empty

class Input {
public:
    Input(const Settings&, std::function<InputMode()> mode, std::function<void(const InputEvent&)> deliver = deliver_to_game);
    void set_settings(const Settings&);               // releases everything

    // ---- from the host; any thread ----
    void key(SDL_Scancode, bool down, bool repeat = false, bool control_held = false);
    void text(std::string_view utf8);
    void pointer(int x, int y);                       // in the game's picture
    void motion(double dx, double dy);                // turns the camera; pixels
    void button(int number, bool down);               // SDL's number: 1 left, 2 middle, 3 right, 4, 5
    void wheel(double notches);                       // positive = away from the user
    void game_key(uint8_t dik, bool down);            // a gamepad control that stands for a key
    void pad_connect(int slot, std::string name);
    void pad_disconnect(int slot);
    void pad_state(int slot, const win32::input::PadState&);
    void release_all();
    std::pair<int, int> pointer() const;

    // ---- recording and playback ----
    // While recording, events wait for the next step of the game, so that playback can give them at the same moment.
    // While playing, everything from the host is ignored.
    bool record(const std::filesystem::path&, int screen_width, int screen_height, std::string& error);
    bool play(const std::filesystem::path&, int screen_width, int screen_height, std::string& error);
    void before_step(uint64_t step);                  // the game's thread
    bool playing() const;
    bool playback_ended() const;
    void finish();                                    // ends a recording

private:
    void emit(InputEvent);                            // with the lock held, like the next two
    void hold(uint8_t dik, bool down);
    void press(int control, std::optional<uint8_t> raw, bool down);
    void release_locked();
    void compile(const Settings&);

    mutable std::mutex mutex_;
    std::function<InputMode()> mode_;
    std::function<void(const InputEvent&)> deliver_;
    std::array<std::vector<uint8_t>, kHostControls> bound_; // DirectInput codes that a host control stands for
    std::array<bool, 256> taken_{};                   // keys of the game that belong to an action
    std::map<int, std::vector<uint8_t>> held_;        // what each pressed host control has sent
    std::vector<SDL_Scancode> down_keys_;           // for user32
    std::array<int, 256> count_{};
    uint32_t buttons_ = 0, game_buttons_ = 0;
    double notch_ = 0;
    double sensitivity_ = 1;
    int x_ = 0, y_ = 0;

    std::ofstream recording_;
    std::vector<InputEvent> waiting_;
    std::deque<std::pair<uint64_t, InputEvent>> script_;
    bool playing_ = false, ended_ = false;
    uint64_t last_step_ = 0;
};
} // namespace xmn::app
