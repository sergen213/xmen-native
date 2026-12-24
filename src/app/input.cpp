#include "app/input.h"
#include "app/keys.h"
#include "core/log.h"
#include "win32/host.h"
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_mouse.h>
#include <algorithm>
#include <cmath>
#include <format>
#include <sstream>
#include <utility>

namespace xmn::app {
namespace {
using Kind = InputEvent::Kind;
struct KindInfo { std::string_view name; int numbers; bool text; };
// In the order of Kind. Motion is in thousandths of a count, the wheel in thousandths of a notch.
constexpr KindInfo kKinds[] = {
    {"key", 5, false},          // virtual key, scan code, extended, down, repeat
    {"text", 0, true},
    {"control", 1, false},      // 1 to 26 for Ctrl+letter
    {"pointer", 2, false},      // x, y in the game's picture
    {"button", 4, false},       // 0 left, 1 right, 2 middle; down; x, y
    {"wheel", 3, false},        // 120 per notch; x, y
    {"game_key", 2, false},     // DirectInput code, down
    {"game_tap", 1, false},
    {"game_motion", 2, false},
    {"game_button", 2, false},  // number, down
    {"game_wheel", 1, false},
    {"pad_connect", 1, true},   // slot, name
    {"pad_disconnect", 1, false},
    {"pad_state", 6, false},    // slot; x and y, z and rx, ry and direction in degrees, in pairs; buttons; 1 = no direction
};
constexpr std::string_view kHeader = "xmen-native-input 1";

int32_t pack(int32_t a, int32_t b) { return int32_t(uint32_t(uint16_t(int16_t(a))) << 16 | uint16_t(int16_t(b))); }
int32_t high(int32_t v) { return int16_t(uint32_t(v) >> 16); }
int32_t low(int32_t v) { return int16_t(uint16_t(uint32_t(v))); }
// SDL counts left, middle, right; Windows and DirectInput left, right, middle.
int windows_button(int sdl) { return sdl == SDL_BUTTON_MIDDLE ? 2 : sdl == SDL_BUTTON_RIGHT ? 1 : sdl - 1; }
} // namespace

std::string to_line(uint64_t step, const InputEvent& e) {
    const KindInfo& k = kKinds[size_t(e.kind)];
    std::string out = std::format("{} {}", step, k.name);
    for (int i = 0; i < k.numbers; ++i) out += std::format(" {}", e.v[size_t(i)]);
    if (k.text) out += " " + e.text;
    return out;
}
bool from_line(std::string_view line, uint64_t& step, InputEvent& e) {
    std::istringstream in{std::string(line)};
    std::string name;
    if (!(in >> step >> name)) return false;
    const auto k = std::ranges::find(kKinds, name, &KindInfo::name);
    if (k == std::end(kKinds)) return false;
    e = {Kind(k - std::begin(kKinds)), {}, {}};
    for (int i = 0; i < k->numbers; ++i) if (!(in >> e.v[size_t(i)])) return false;
    if (k->text) { in.get(); std::getline(in, e.text); }
    return true;
}

void deliver_to_game(const InputEvent& e) {
    namespace di = win32::input;
    const auto& v = e.v;
    switch (e.kind) {
    case Kind::Key: win32::post_key(uint32_t(v[0]), uint32_t(v[1]), v[2], v[3], v[4]); break;
    case Kind::Text: win32::post_text(e.text); break;
    case Kind::Control: win32::post_control_char(uint32_t(v[0])); break;
    case Kind::Pointer: win32::post_mouse_move(v[0], v[1]); break;
    case Kind::Button: win32::post_mouse_button(win32::Button(v[0]), v[1], v[2], v[3]); break;
    case Kind::Wheel: win32::post_mouse_wheel(v[0], v[1], v[2]); break;
    case Kind::GameKey: di::key(uint8_t(v[0]), v[1]); break;
    case Kind::GameTap: di::tap_key(uint8_t(v[0])); break;
    case Kind::GameMotion: di::mouse_motion(v[0] / 1000.0, v[1] / 1000.0); break;
    case Kind::GameButton: di::mouse_button(v[0], v[1]); break;
    case Kind::GameWheel: di::mouse_wheel(v[0] / 1000.0); break;
    case Kind::PadConnect: di::connect_pad(v[0], e.text); break;
    case Kind::PadDisconnect: di::disconnect_pad(v[0]); break;
    case Kind::PadState: {
        di::PadState p;
        p.x = high(v[1]); p.y = low(v[1]); p.z = high(v[2]); p.rx = low(v[2]); p.ry = high(v[3]);
        p.pov = v[5] ? -1 : low(v[3]) * 100;
        p.buttons = uint16_t(v[4]);
        di::pad_state(v[0], p);
        break;
    }
    }
}

int host_control(std::string_view name) {
    if (name.starts_with("Mouse ") && name.size() == 7 && name[6] >= '1' && name[6] <= '5') return kMouse1 + name[6] - '1';
    if (name == "Wheel Up") return kWheelUp;
    if (name == "Wheel Down") return kWheelDown;
    if (name.empty()) return -1;
    const SDL_Scancode s = SDL_GetScancodeFromName(std::string(name).c_str());
    return s == SDL_SCANCODE_UNKNOWN ? -1 : int(s);
}

Input::Input(const Settings& s, std::function<InputMode()> mode, std::function<void(const InputEvent&)> deliver)
    : mode_(std::move(mode)), deliver_(std::move(deliver)) { compile(s); }

void Input::compile(const Settings& s) {
    for (auto& b : bound_) b.clear();
    taken_.fill(false);
    sensitivity_ = s.mouse_sensitivity;
    for (size_t i = 0; i < kActionCount; ++i) {
        const int game = host_control(kActions[i].game_key);
        const auto dik = game >= 0 && game < kMouse1 ? dik_code(SDL_Scancode(game)) : std::nullopt;
        if (!dik) { log::warn(log::Cat::Input, "no key code for {}", kActions[i].game_key); continue; }
        taken_[*dik] = true;
        for (const std::string& name : {s.bindings[i].key, s.bindings[i].key2}) {
            const int control = host_control(name);
            if (control < 0) { if (!name.empty()) log::warn(log::Cat::Input, "unknown key '{}' for {}", name, kActions[i].name); continue; }
            auto& list = bound_[size_t(control)];
            if (std::ranges::find(list, *dik) == list.end()) list.push_back(*dik);
        }
    }
}
void Input::set_settings(const Settings& s) { std::lock_guard l(mutex_); release_locked(); compile(s); }

void Input::emit(InputEvent e) {
    if (playing_) return;
    if (recording_.is_open()) waiting_.push_back(std::move(e));
    else deliver_(e);
}
void Input::hold(uint8_t dik, bool down) {
    int& n = count_[dik];
    if (down ? n++ == 0 : n > 0 && --n == 0) emit({Kind::GameKey, {dik, down}, {}});
}
// raw: the key itself, which the game gets when it means nothing else.
void Input::press(int control, std::optional<uint8_t> raw, bool down) {
    if (!down) {
        const auto it = held_.find(control);
        if (it == held_.end()) return;
        for (const uint8_t dik : it->second) hold(dik, false);
        held_.erase(it);
        return;
    }
    if (held_.contains(control)) return;
    std::vector<uint8_t> keys;
    if (mode_() == InputMode::Play) keys = bound_[size_t(control)];
    if (keys.empty() && raw && (mode_() != InputMode::Play || !taken_[*raw])) keys.push_back(*raw);
    for (const uint8_t dik : keys) hold(dik, true);
    held_[control] = std::move(keys);
}

void Input::key(SDL_Scancode s, bool down, bool repeat, bool control_held) {
    if (s <= SDL_SCANCODE_UNKNOWN || s >= SDL_SCANCODE_COUNT) return;
    const auto win = from_scancode(s);
    std::lock_guard l(mutex_);
    if (!repeat) press(s, dik_code(s), down);
    if (!win) return;
    const auto pressed = std::ranges::find(down_keys_, s);
    if (down && pressed == down_keys_.end()) down_keys_.push_back(s);
    if (!down) { if (pressed == down_keys_.end()) return; down_keys_.erase(pressed); } // released by a change of focus
    emit({Kind::Key, {int32_t(win->vk), int32_t(win->scan), win->extended, down, repeat}, {}});
    // Ctrl+letter arrives as a control character in Windows; SDL sends no text for it.
    if (down && control_held && win->vk >= 'A' && win->vk <= 'Z') emit({Kind::Control, {int32_t(win->vk - 'A' + 1)}, {}});
}
void Input::text(std::string_view utf8) { std::lock_guard l(mutex_); emit({Kind::Text, {}, std::string(utf8)}); }
void Input::pointer(int x, int y) {
    std::lock_guard l(mutex_);
    if (x == x_ && y == y_) return;
    x_ = x; y_ = y;
    emit({Kind::Pointer, {x, y}, {}});
}
std::pair<int, int> Input::pointer() const { std::lock_guard l(mutex_); return {x_, y_}; }
void Input::motion(double dx, double dy) {
    std::lock_guard l(mutex_);
    const auto fixed = [&](double v) { return int32_t(std::lround(std::clamp(v * sensitivity_, -1e6, 1e6) * 1000)); };
    emit({Kind::GameMotion, {fixed(dx), fixed(dy)}, {}});
}
void Input::button(int number, bool down) {
    if (number < 1 || number > 5) return;
    std::lock_guard l(mutex_);
    const int control = kMouse1 + number - 1, index = windows_button(number);
    const uint32_t bit = 1u << index;
    const bool bound = mode_() == InputMode::Play && !bound_[size_t(control)].empty();
    press(control, std::nullopt, down);
    log::debug(log::Cat::Input, "button {} {} at {},{}", number, down ? "down" : "up", x_, y_);
    if (index < 3 && bool(buttons_ & bit) != down) { buttons_ ^= bit; emit({Kind::Button, {index, down, x_, y_}, {}}); }
    if (down ? !bound && !(game_buttons_ & bit) : bool(game_buttons_ & bit)) { game_buttons_ ^= bit; emit({Kind::GameButton, {index, down}, {}}); }
}
void Input::wheel(double notches) {
    std::lock_guard l(mutex_);
    const auto& bound = bound_[size_t(notches > 0 ? kWheelUp : kWheelDown)];
    const bool keys = mode_() == InputMode::Play && !bound.empty();
    if (!keys) emit({Kind::GameWheel, {int32_t(std::lround(notches * 1000))}, {}});
    if (notch_ * notches < 0) notch_ = 0;
    notch_ += notches;                                 // high-resolution wheels report fractions of a notch
    for (; std::abs(notch_) >= 1; notch_ -= std::copysign(1, notch_)) {
        if (keys) for (const uint8_t dik : bound) emit({Kind::GameTap, {dik}, {}});
        emit({Kind::Wheel, {notch_ > 0 ? 120 : -120, x_, y_}, {}});
    }
}
void Input::game_key(uint8_t dik, bool down) { std::lock_guard l(mutex_); hold(dik, down); }
void Input::pad_connect(int slot, std::string name) { std::lock_guard l(mutex_); emit({Kind::PadConnect, {slot}, std::move(name)}); }
void Input::pad_disconnect(int slot) { std::lock_guard l(mutex_); emit({Kind::PadDisconnect, {slot}, {}}); }
void Input::pad_state(int slot, const win32::input::PadState& p) {
    std::lock_guard l(mutex_);
    emit({Kind::PadState, {slot, pack(p.x, p.y), pack(p.z, p.rx), pack(p.ry, p.pov < 0 ? 0 : p.pov / 100), p.buttons, p.pov < 0}, {}});
}
void Input::release_all() { std::lock_guard l(mutex_); release_locked(); }
void Input::release_locked() {
    held_.clear();
    for (size_t dik = 0; dik < count_.size(); ++dik) if (std::exchange(count_[dik], 0)) emit({Kind::GameKey, {int32_t(dik), 0}, {}});
    for (const SDL_Scancode s : std::exchange(down_keys_, {}))
        if (const auto win = from_scancode(s)) emit({Kind::Key, {int32_t(win->vk), int32_t(win->scan), win->extended, 0, 0}, {}});
    for (int i = 0; i < 5; ++i) {
        const uint32_t bit = 1u << i;
        if (buttons_ & bit) emit({Kind::Button, {i, 0, x_, y_}, {}});
        if (game_buttons_ & bit) emit({Kind::GameButton, {i, 0}, {}});
    }
    buttons_ = game_buttons_ = 0;
    notch_ = 0;
}

// ---- recording and playback --------------------------------------------------------------------------------------
bool Input::record(const std::filesystem::path& file, int width, int height, std::string& error) {
    std::lock_guard l(mutex_);
    recording_.open(file);
    recording_ << kHeader << "\nscreen " << width << ' ' << height << '\n';
    if (recording_) return true;
    error = "cannot write " + file.string();
    recording_.close();
    return false;
}
bool Input::play(const std::filesystem::path& file, int width, int height, std::string& error) {
    std::ifstream in(file);
    std::string line, word;
    int w = 0, h = 0;
    if (!in) { error = "cannot read " + file.string(); return false; }
    if (!std::getline(in, line) || line != kHeader) { error = file.string() + " is not a recording of this version"; return false; }
    if (!std::getline(in, line) || !(std::istringstream(line) >> word >> w >> h) || word != "screen" || w <= 0 || h <= 0) { error = file.string() + ": the screen size is missing"; return false; }
    std::deque<std::pair<uint64_t, InputEvent>> script;
    for (int number = 3; std::getline(in, line); ++number) {
        uint64_t step = 0;
        InputEvent e;
        if (!from_line(line, step, e) || (!script.empty() && step < script.back().first)) { error = std::format("{}: line {} is damaged", file.string(), number); return false; }
        // Another picture size: the pointer goes to the same place of the picture.
        const auto place = [&](size_t x, size_t y) { e.v[x] = int32_t(int64_t(e.v[x]) * width / w); e.v[y] = int32_t(int64_t(e.v[y]) * height / h); };
        if (e.kind == Kind::Pointer) place(0, 1);
        else if (e.kind == Kind::Button) place(2, 3);
        else if (e.kind == Kind::Wheel) place(1, 2);
        script.emplace_back(step, std::move(e));
    }
    std::lock_guard l(mutex_);
    script_ = std::move(script);
    playing_ = true;
    ended_ = false;
    return true;
}
void Input::before_step(uint64_t step) {
    std::lock_guard l(mutex_);
    last_step_ = step;
    if (playing_) {
        for (; !script_.empty() && script_.front().first <= step; script_.pop_front()) deliver_(script_.front().second);
        if (script_.empty()) { playing_ = false; ended_ = true; log::info(log::Cat::Input, "playback ended at step {}", step); }
        return;
    }
    if (!recording_.is_open()) return;
    for (const InputEvent& e : waiting_) { recording_ << to_line(step, e) << '\n'; deliver_(e); }
    if (!waiting_.empty()) recording_.flush();         // a crash must not lose what led to it
    waiting_.clear();
}
bool Input::playing() const { std::lock_guard l(mutex_); return playing_; }
bool Input::playback_ended() const { std::lock_guard l(mutex_); return ended_; }
void Input::finish() {
    std::lock_guard l(mutex_);
    if (!recording_.is_open()) return;
    recording_.close();
    log::info(log::Cat::Input, "recording ended at step {}", last_step_);
}
} // namespace xmn::app
