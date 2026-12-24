#include "app/script.h"
#include "app/autopilot.h"
#include "app/session.h"
#include "core/log.h"
#include "d3d9/frame.h"
#include "game/game.h"
#include "runtime/guest.h"
#include "win32/host.h"
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_keyboard.h>
#include <algorithm>
#include <atomic>
#include <charconv>
#include <cmath>
#include <chrono>
#include <fstream>
#include <sstream>
#include <thread>
#include <unistd.h>

namespace fs = std::filesystem;
namespace xmn::app {
namespace {
struct Command { std::string_view name; int least, most; }; // words behind the command
constexpr Command kCommands[] = {
    {"wait_steps", 1, 1}, {"wait_frames", 1, 1}, {"wait_state", 1, 1}, {"wait_not_state", 1, 1}, {"wait_stable", 1, 1}, {"limit", 1, 1},
    {"key", 1, 4}, {"text", 1, 99}, {"mouse", 2, 2}, {"look", 2, 2}, {"click", 0, 3}, {"pad", 1, 2}, {"shot", 1, 1}, {"window", 1, 1},
    {"dump", 1, 1}, {"state", 0, 0}, {"log", 1, 99}, {"expect_state", 1, 1}, {"auto", 1, 99}, {"quit", 0, 0}};

std::vector<std::string> words(const std::string& text) {
    std::istringstream in(text);
    std::vector<std::string> out;
    for (std::string w; in >> w;) out.push_back(w);
    return out;
}
template <class T> bool number(std::string_view text, T& out) {
    const auto [p, ec] = std::from_chars(text.data(), text.data() + text.size(), out);
    return ec == std::errc{} && p == text.data() + text.size();
}
// "320" or "50%"
bool coordinate(std::string_view text, int extent, int& out) {
    double v = 0;
    const bool percent = text.ends_with('%');
    if (!number(text.substr(0, text.size() - percent), v)) return false;
    out = percent ? int(std::lround(v * (extent - 1) / 100)) : int(v);
    return true;
}
enum class Press { Tap, Down, Up };
// Takes a last word such as "down" off the text.
Press take_press(std::string& text) {
    for (const auto& [word, press] : {std::pair{" down", Press::Down}, {" up", Press::Up}, {" tap", Press::Tap}})
        if (text.ends_with(word)) { text.resize(text.size() - std::string_view(word).size()); return press; }
    return Press::Tap;
}
int mouse_button(std::string_view name) { return name == "left" ? 1 : name == "middle" ? 2 : name == "right" ? 3 : 0; }
} // namespace

bool parse_script(std::istream& in, std::vector<ScriptLine>& out, std::string& error) {
    std::string line;
    for (int n = 1; std::getline(in, line); ++n) {
        while (!line.empty() && std::isspace(uint8_t(line.back()))) line.pop_back();
        const auto start = line.find_first_not_of(" \t");
        if (start == line.npos || line[start] == '#') continue;
        const auto space = line.find_first_of(" \t", start);
        ScriptLine l{n, line.substr(start, space - start), {}};
        if (space != line.npos) l.rest = line.substr(line.find_first_not_of(" \t", space));
        const auto bad = [&](const std::string& why) { error = std::format("line {}: {}", n, why); return false; };
        const auto c = std::ranges::find(kCommands, l.command, &Command::name);
        if (c == std::end(kCommands)) return bad("unknown command " + l.command);
        const auto w = words(l.rest);
        if (int(w.size()) < c->least || int(w.size()) > c->most) return bad(l.command + ": wrong number of values");
        uint32_t whole = 0;
        double value = 0;
        int place = 0;
        if ((l.command.starts_with("wait_") && !l.command.ends_with("state")) || l.command == "limit") { if (!number(w[0], whole) || !whole) return bad("expected a number above 0"); }
        else if (l.command == "key") {
            std::string name = l.rest;
            take_press(name);
            if (host_control(name) < 0) return bad("unknown key " + name);
        }
        else if (l.command == "mouse") { if (!coordinate(w[0], 1, place) || !coordinate(w[1], 1, place)) return bad("expected two places, in pixels or percent"); }
        else if (l.command == "look") { if (!number(w[0], value) || !number(w[1], value)) return bad("expected two numbers"); }
        else if (l.command == "auto") { if (std::string why; !autopilot::check(w, why)) return bad(why); }
        else if (l.command == "click") {
            const bool named = w.size() == 1 || w.size() == 3;
            if ((named && !mouse_button(w.back())) || (w.size() >= 2 && (!coordinate(w[0], 1, place) || !coordinate(w[1], 1, place)))) return bad("click [X Y] [left|right|middle]");
        }
        else if (l.command == "pad") {
            win32::input::PadState p;
            if (!pad_control(w[0], 0, p)) return bad("unknown control " + w[0]);
            if (w.size() == 2 && w[1] != "down" && w[1] != "up" && w[1] != "tap" && !number(w[1], value)) return bad("expected down, up, tap or a number");
        }
        out.push_back(std::move(l));
    }
    return true;
}

bool pad_control(std::string_view name, double value, win32::input::PadState& p) {
    const std::string text(name);
    const int32_t v = int32_t(std::lround(std::clamp(value, -1.0, 1.0) * 32767));
    switch (SDL_GetGamepadAxisFromString(text.c_str())) {
    case SDL_GAMEPAD_AXIS_LEFTX: p.x = v; return true;
    case SDL_GAMEPAD_AXIS_LEFTY: p.y = v; return true;
    case SDL_GAMEPAD_AXIS_RIGHTX: p.rx = v; return true;
    case SDL_GAMEPAD_AXIS_RIGHTY: p.ry = v; return true;
    case SDL_GAMEPAD_AXIS_LEFT_TRIGGER: p.z = std::max(v, 0); return true;
    case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER: p.z = -std::max(v, 0); return true;
    default: break;
    }
    const SDL_GamepadButton b = SDL_GetGamepadButtonFromString(text.c_str());
    using enum win32::input::PadButton;
    int bit = -1, direction = -1;
    switch (b) {
    case SDL_GAMEPAD_BUTTON_SOUTH: bit = A; break;
    case SDL_GAMEPAD_BUTTON_EAST: bit = B; break;
    case SDL_GAMEPAD_BUTTON_WEST: bit = X; break;
    case SDL_GAMEPAD_BUTTON_NORTH: bit = Y; break;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: bit = LB; break;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: bit = RB; break;
    case SDL_GAMEPAD_BUTTON_BACK: bit = Back; break;
    case SDL_GAMEPAD_BUTTON_START: bit = Start; break;
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: bit = LeftStick; break;
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: bit = RightStick; break;
    case SDL_GAMEPAD_BUTTON_DPAD_UP: direction = 0; break;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: direction = 9000; break;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: direction = 18000; break;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: direction = 27000; break;
    default: return false;
    }
    if (direction >= 0) p.pov = value > 0 ? direction : -1;
    else if (value > 0) p.buttons |= uint16_t(1u << bit);
    else p.buttons &= uint16_t(~(1u << bit));
    return true;
}

bool wait_until(const std::function<bool()>& done, int seconds) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (!done()) {
        if (guest::has_exited() || std::chrono::steady_clock::now() > end) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return true;
}

void StepGate::close() { std::lock_guard l(mutex_); closed_ = true; }
void StepGate::open() { { std::lock_guard l(mutex_); closed_ = false; } changed_.notify_all(); }
void StepGate::arrive(uint64_t step) {
    std::unique_lock l(mutex_);
    step_ = step;
    changed_.notify_all();
    while (closed_ && goal_ <= step_ && !guest::has_exited()) changed_.wait_for(l, std::chrono::milliseconds(100));
}
bool StepGate::wait_for(uint64_t step, int seconds) {
    std::unique_lock l(mutex_);
    goal_ = step;
    changed_.notify_all();
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (step_ < step) {
        if (guest::has_exited() || std::chrono::steady_clock::now() > end) return false;
        changed_.wait_for(l, std::chrono::milliseconds(100));
    }
    return true;
}
uint64_t StepGate::step() { std::lock_guard l(mutex_); return step_; }

ScriptResult run_script(const std::vector<ScriptLine>& script, const fs::path& folder, Input& input, render::Renderer* renderer, Size screen, StepGate* gate) {
    struct Opener { StepGate* gate; ~Opener() { if (gate) gate->open(); } } opener{gate};
    std::error_code ec;
    fs::create_directories(folder, ec);
    int limit = 120;
    win32::input::PadState pad;
    bool pad_connected = false;
    const auto steps = [&](uint64_t n) {
        if (gate) return gate->wait_for(gate->step() + n, limit);
        const uint64_t goal = game::step() + n;
        return wait_until([&] { return game::step() >= goal; }, limit);
    };
    const auto until = [&](const std::function<bool()>& done) {
        if (!gate) return wait_until(done, limit);
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(limit);
        while (!done()) if (std::chrono::steady_clock::now() > end || !gate->wait_for(gate->step() + 1, limit)) return false;
        return true;
    };
    // The next picture. In lockstep the game may go on for exactly a few steps meanwhile, enough for one to come out.
    const auto next_picture = [&](const std::function<bool()>& save) {
        if (!gate) return save();
        std::atomic<bool> done{false};
        bool ok = false;
        std::jthread saver([&] { ok = save(); done = true; });
        const uint64_t goal = gate->step() + 6;
        gate->wait_for(goal, limit);
        for (int i = 0; !done && i < 2000 && !guest::has_exited(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        if (!done) { log::warn(log::Cat::App, "script: a picture came late, this run is not repeatable"); gate->open(); }
        saver.join();
        return ok;
    };
    const auto save = [&](const fs::path& file, bool window) { 
        // In lockstep the picture of the step that the script stands at, however many older ones the renderer still has to draw.
        const uint64_t from = gate ? d3d9::counters().frames : 0;
        return next_picture([&, from] { return renderer->save_picture(file, window, from); });
    };
    // Pressed for two updates: the game reads its input once in each.
    const auto press = [&](Press p, const std::function<void(bool)>& set) {
        if (p == Press::Up) { set(false); return true; }
        set(true);
        if (p == Press::Down) return true;
        const bool ok = steps(2);
        set(false);
        return steps(2) && ok;
    };
    const auto place = [&](const std::string& x, const std::string& y) {
        if (renderer) screen = {renderer->picture().game_width, renderer->picture().game_height};
        int px = 0, py = 0;
        if (screen.width <= 0 || !coordinate(x, screen.width, px) || !coordinate(y, screen.height, py)) return false;
        input.pointer(px, py);
        return true;
    };
    for (const ScriptLine& l : script) {
        const auto failed = [&](const std::string& why) { return ScriptResult{false, false, std::format("line {}: {}: {} ({})", l.number, l.command, guest::has_exited() ? "the game has ended" : why, game::describe_state())}; };
        if (guest::has_exited()) return failed("");
        log::debug(log::Cat::App, "script line {}: {} {}", l.number, l.command, l.rest);
        const auto w = words(l.rest);
        const auto count = [&] { uint64_t n = 0; number(w[0], n); return n; };
        const std::string& op = l.command;
        if (!renderer && (op == "shot" || op == "window" || op == "dump" || op == "wait_stable")) return failed("there are no pictures in this run");
        if (op == "wait_steps") { if (!steps(count())) return failed("the simulation stands still"); }
        else if (op == "wait_frames") {
            const uint64_t goal = d3d9::counters().frames + count();
            if (!until([&] { return d3d9::counters().frames >= goal; })) return failed("no pictures");
        }
        else if (op == "wait_state" || op == "wait_not_state") { if (!until([&] { return game::in_state(w[0]) == (op == "wait_state"); })) return failed(w[0] + " did not come"); }
        else if (op == "wait_stable") {
            const fs::path file = fs::temp_directory_path(ec) / std::format("xmn-stable-{}.png", ::getpid());
            const auto picture = [&] {
                std::string bytes;
                if (save(file, false)) { std::ifstream in(file, std::ios::binary); bytes.assign(std::istreambuf_iterator<char>(in), {}); }
                return bytes;
            };
            std::string last = picture();
            uint64_t since = game::step();
            const bool ok = until([&] {
                if (std::string now = picture(); now != last) { last = std::move(now); since = game::step(); }
                return !last.empty() && game::step() >= since + count();
            });
            fs::remove(file, ec);
            if (!ok) return failed("the picture keeps changing");
        }
        else if (op == "limit") number(w[0], limit);
        else if (op == "key") {
            std::string name = l.rest;
            const Press p = take_press(name);
            const int control = host_control(name);
            if (control >= kWheelUp) input.wheel(control == kWheelUp ? 1 : -1);
            else if (!press(p, [&](bool down) { if (control >= kMouse1) input.button(control - kMouse1 + 1, down); else input.key(SDL_Scancode(control), down); })) return failed("the simulation stands still");
        }
        else if (op == "text") {
            for (const char c : l.rest) {
                const char one[2] = {c, 0};
                SDL_Keymod shift = SDL_KMOD_NONE;
                const SDL_Scancode s = c == ' ' ? SDL_SCANCODE_SPACE : SDL_GetScancodeFromKey(SDL_Keycode(std::tolower(uint8_t(c))), &shift);
                const bool upper = std::isupper(uint8_t(c)) != 0;
                if (upper) input.key(SDL_SCANCODE_LSHIFT, true);
                const bool ok = press(Press::Tap, [&](bool down) { if (s != SDL_SCANCODE_UNKNOWN) input.key(s, down); if (down) input.text(one); });
                if (upper) input.key(SDL_SCANCODE_LSHIFT, false);
                if (!ok) return failed("the simulation stands still");
            }
        }
        else if (op == "mouse") { if (!place(w[0], w[1])) return failed("there is no picture yet"); }
        else if (op == "look") { double x = 0, y = 0; number(w[0], x); number(w[1], y); input.motion(x, y); }
        else if (op == "click") {
            if (w.size() >= 2) { if (!place(w[0], w[1])) return failed("there is no picture yet"); if (!steps(2)) return failed("the simulation stands still"); }
            const int button = w.size() % 2 ? mouse_button(w.back()) : 1;
            if (!press(Press::Tap, [&](bool down) { input.button(button, down); })) return failed("the simulation stands still");
        }
        else if (op == "pad") {
            if (!std::exchange(pad_connected, true)) { input.pad_connect(0, "Script"); input.pad_state(0, pad); }
            double value = 0;
            if (w.size() == 2 && number(w[1], value)) { pad_control(w[0], value, pad); input.pad_state(0, pad); }
            else if (!press(w.size() < 2 || w[1] == "tap" ? Press::Tap : w[1] == "down" ? Press::Down : Press::Up, [&](bool down) { pad_control(w[0], down, pad); input.pad_state(0, pad); })) return failed("the simulation stands still");
        }
        else if (op == "shot" || op == "window") {
            fs::create_directories((folder / w[0]).parent_path(), ec);
            if (!save(folder / w[0], op == "window")) return failed("no picture was saved");
        }
        else if (op == "dump") { if (!next_picture([&] { return renderer->dump_frame(folder / w[0]); })) return failed("nothing was written"); }
        else if (op == "auto") {
            if (!gate) return failed("needs --lockstep");
            if (const std::string why = autopilot::run(w, input, folder, [&] { return gate->wait_for(gate->step() + 1, limit); }); !why.empty()) return failed(why);
        }
        else if (op == "state") log::info(log::Cat::App, "script: step {}: {}", game::step(), game::describe_state());
        else if (op == "log") log::info(log::Cat::App, "script: {}", l.rest);
        else if (op == "expect_state") { if (!game::in_state(w[0])) return failed("the game is in another state than " + w[0]); }
        else if (op == "quit") return {true, true, {}};
    }
    return {true, false, {}};
}
} // namespace xmn::app
