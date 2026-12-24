#include "app/gamepad.h"
#include "app/keys.h"
#include "core/log.h"
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_timer.h>
#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>
#include <utility>

namespace xmn::app {
namespace {
using log::Cat;
using win32::input::PadState;
enum : uint8_t { AxisX, AxisY, AxisZ, AxisRx, AxisRy, kAxisCount };
constexpr uint8_t kAxes = SDL_GAMEPAD_BUTTON_COUNT;
constexpr size_t kControls = size_t(kAxes) + 2 * size_t(SDL_GAMEPAD_AXIS_COUNT);
// The game itself treats less than a quarter of the way as centred, on every axis alone (0x623ef0, 0x62b400). What leaves our own
// dead zone starts there, or a slow walk would need almost half the way.
constexpr double kGameDeadZone = 0.25;
constexpr uint32_t kMotorTime = 500, kMotorRefresh = 200;   // ms: the motors stop by themselves when the program hangs

std::optional<uint8_t> control_from_name(const std::string& name) {
    if (name.empty()) return std::nullopt;
    if (const auto b = SDL_GetGamepadButtonFromString(name.c_str()); b != SDL_GAMEPAD_BUTTON_INVALID) return uint8_t(b);
    const char last = name.back();
    const bool sign = last == '+' || last == '-';
    const auto a = SDL_GetGamepadAxisFromString(sign ? name.substr(0, name.size() - 1).c_str() : name.c_str());
    if (a == SDL_GAMEPAD_AXIS_INVALID) return std::nullopt;
    return uint8_t(kAxes + 2 * int(a) + (last == '-' ? 1 : 0));
}

struct Named { std::string_view action; PadTarget target; };
constexpr PadTarget button(uint8_t b) { return {PadTarget::Kind::Button, b}; }
constexpr PadTarget axis(uint8_t a, int8_t sign) { return {PadTarget::Kind::Axis, a, sign}; }
using namespace win32::input;
// The game's default bindings for an Xbox 360 controller. It has the camera turn against the stick; as actions are bound here and
// not axes, that has no effect.
constexpr Named kTargets[] = {
    {"move_forward", axis(AxisY, -1)}, {"move_backward", axis(AxisY, 1)}, {"move_left", axis(AxisX, -1)}, {"move_right", axis(AxisX, 1)},
    {"jump", button(A)}, {"area_attack", button(B)}, {"quick_attack", button(X)}, {"heavy_attack", button(Y)},
    {"fury", button(LB)}, {"block", button(RB)}, {"claws", axis(AxisZ, -1)}, {"special", axis(AxisZ, -1)}, {"teammate", axis(AxisZ, 1)},
    {"camera_up", axis(AxisRy, 1)}, {"camera_down", axis(AxisRy, -1)}, {"camera_left", axis(AxisRx, 1)}, {"camera_right", axis(AxisRx, -1)},
    {"center_camera", button(RightStick)}, {"start", button(Start)},
};
} // namespace

std::optional<PadTarget> pad_target(const ActionInfo& a) {
    for (const auto& n : kTargets) if (n.action == a.name) return n.target;
    if (const auto s = SDL_GetScancodeFromName(std::string(a.game_key).c_str()))
        if (const auto dik = dik_code(s)) return PadTarget{PadTarget::Kind::Key, *dik};
    return std::nullopt;
}
uint32_t registry_code(const PadTarget& t) {
    if (t.kind == PadTarget::Kind::Key) return 1u << 16 | t.index;                    // 1 = keyboard
    const uint32_t first_controller = 3u << 16;
    if (t.kind == PadTarget::Kind::Button) return first_controller | (0x15u + t.index);
    return first_controller | (1u + 2u * t.index + (t.sign < 0 ? 1 : 0));
}

Gamepads::Gamepads(const Settings& s, Sink sink) : sink_(std::move(sink)) { set_settings(s); }
Gamepads::~Gamepads() {
    for (auto& [id, p] : pads_) { stop_motors(p); SDL_CloseGamepad(p.device); }
    if (open_) SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
}

void Gamepads::set_settings(const Settings& s) {
    routes_.clear();
    std::array<bool, kControls> used{};
    const auto bind = [&](const std::string& name, const PadTarget& t) {
        if (const auto c = control_from_name(name)) { routes_.push_back({*c, t}); used[*c] = true; }
        else if (!name.empty()) log::warn(Cat::Input, "unknown gamepad control \"{}\" in the settings", name);
    };
    for (size_t i = 0; i < kActionCount; ++i)
        if (const auto t = pad_target(kActions[i])) { bind(s.bindings[i].pad, *t); bind(s.bindings[i].pad2, *t); }
    // This stick button stands for no action, but the game's own control screen can use it.
    if (!used[SDL_GAMEPAD_BUTTON_LEFT_STICK]) routes_.push_back({SDL_GAMEPAD_BUTTON_LEFT_STICK, button(LeftStick)});
    dead_zone_[0] = s.left_dead_zone / 100.0; dead_zone_[1] = s.right_dead_zone / 100.0; trigger_dead_zone_ = s.trigger_dead_zone / 100.0;
    sensitivity_ = s.stick_sensitivity; vibration_ = s.vibration / 100.0;
    invert_x_ = s.invert_x; invert_y_ = s.invert_y;
    if (active_) send();
}

bool Gamepads::open() {
    if (open_) return true;
    // Whether the game listens is decided by its window's focus; SDL must not hold back the state on its own.
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) { log::warn(Cat::Input, "no gamepad support: {}", SDL_GetError()); return false; }
    return open_ = true;
}

void Gamepads::add(SDL_JoystickID id) {
    if (pads_.contains(id)) return;
    if (!SDL_IsGamepad(id)) {
        // Unknown to SDL: assume the common order of a generic gamepad. The user can correct it with SDL_GAMECONTROLLERCONFIG.
        SDL_Joystick* j = SDL_OpenJoystick(id);
        if (!j) return;
        const int axes = SDL_GetNumJoystickAxes(j), buttons = SDL_GetNumJoystickButtons(j), hats = SDL_GetNumJoystickHats(j);
        const auto type = SDL_GetJoystickType(j);
        const char* raw_name = SDL_GetJoystickName(j);
        std::string name = raw_name ? raw_name : "Gamepad";
        std::ranges::replace(name, ',', ' ');             // separates the fields of a mapping
        char guid[33];
        SDL_GUIDToString(SDL_GetJoystickGUID(j), guid, sizeof guid);
        const bool usable = (type == SDL_JOYSTICK_TYPE_UNKNOWN || type == SDL_JOYSTICK_TYPE_GAMEPAD || type == SDL_JOYSTICK_TYPE_ARCADE_STICK) && axes >= 2 && buttons >= 4;
        if (usable) {
            std::string m = std::format("{},{},leftx:a0,lefty:a1,", guid, name);
            if (axes >= 4) m += "rightx:a2,righty:a3,";
            static constexpr const char* names[] = {"a", "b", "x", "y", "leftshoulder", "rightshoulder", "back", "start", "leftstick", "rightstick"};
            for (int b = 0; b < std::min(buttons, 10); ++b) m += std::format("{}:b{},", names[b], b);
            if (hats) m += "dpup:h0.1,dpright:h0.2,dpdown:h0.4,dpleft:h0.8,";
            if (SDL_AddGamepadMapping(m.c_str()) < 0) log::warn(Cat::Input, "{}: {}", name, SDL_GetError());
        }
        SDL_CloseJoystick(j);
        if (!usable) return;
    }
    Pad p{SDL_OpenGamepad(id), {}};
    if (!p.device) { log::warn(Cat::Input, "cannot open the controller: {}", SDL_GetError()); return; }
    const char* name = SDL_GetGamepadName(p.device);
    p.name = name ? name : "Gamepad";
    for (int a = 0; a < SDL_GAMEPAD_AXIS_COUNT; ++a) p.axes[size_t(a)] = SDL_GetGamepadAxis(p.device, SDL_GamepadAxis(a));
    for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b) p.buttons[size_t(b)] = SDL_GetGamepadButton(p.device, SDL_GamepadButton(b));
    log::info(Cat::Input, "controller connected: {}", p.name);
    pads_.emplace(id, std::move(p));
    if (!active_) take_over(id);
}
void Gamepads::remove(SDL_JoystickID id) {
    const auto i = pads_.find(id);
    if (i == pads_.end()) return;
    log::info(Cat::Input, "controller disconnected: {}", i->second.name);
    SDL_CloseGamepad(i->second.device);
    pads_.erase(i);
    if (active_ != id) return;
    active_ = 0;
    motors_[0] = motors_[1] = 0;
    if (!pads_.empty()) { take_over(pads_.begin()->first); return; }
    for (size_t k = 0; k < keys_.size(); ++k) if (std::exchange(keys_[k], false) && sink_.key) sink_.key(uint8_t(k), false);
    sent_ = {};
    if (sink_.disconnect) sink_.disconnect(0);
}
void Gamepads::take_over(SDL_JoystickID id) {
    if (const auto old = pads_.find(active_); old != pads_.end()) stop_motors(old->second);
    active_ = id;
    if (sink_.connect) sink_.connect(0, pads_.at(id).name);
    send();
}

void Gamepads::send() {
    PadState out;
    std::array<bool, 256> keys{};
    const auto found = pads_.find(active_);
    if (focused_ && found != pads_.end()) {
        const Pad& p = found->second;
        std::array<double, kControls> value{};
        for (size_t b = 0; b < p.buttons.size(); ++b) value[b] = p.buttons[b];
        const auto set = [&](int a, double v) { value[kAxes + 2 * size_t(a) + (v < 0)] = std::abs(v); };
        for (const int side : {0, 1}) {                     // round dead zone, then the full way again
            const int ax = side ? SDL_GAMEPAD_AXIS_RIGHTX : SDL_GAMEPAD_AXIS_LEFTX;
            const double x = p.axes[size_t(ax)] / 32767.0, y = p.axes[size_t(ax) + 1] / 32767.0, way = std::hypot(x, y), dead = dead_zone_[side];
            if (way <= dead || way == 0) continue;
            double part = std::min((std::min(way, 1.0) - dead) / (1 - dead) * (side ? sensitivity_ : 1), 1.0);
            part = kGameDeadZone + (1 - kGameDeadZone) * part;
            set(ax, x / way * part); set(ax + 1, y / way * part);
        }
        for (const int a : {SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER}) {
            const double way = p.axes[size_t(a)] / 32767.0;
            if (way > trigger_dead_zone_) set(a, kGameDeadZone + (1 - kGameDeadZone) * std::min((way - trigger_dead_zone_) / (1 - trigger_dead_zone_), 1.0));
        }
        double axes[kAxisCount][2]{};                       // positive, negative
        for (const Route& r : routes_) {
            const double v = value[r.control];
            if (r.target.kind == PadTarget::Kind::Axis) { double& to = axes[r.target.index][r.target.sign < 0]; to = std::max(to, v); }
            else if (v < 0.5) continue;
            else if (r.target.kind == PadTarget::Kind::Button) out.buttons |= uint16_t(1u << r.target.index);
            else keys[r.target.index] = true;
        }
        if (invert_x_) std::swap(axes[AxisRx][0], axes[AxisRx][1]);
        if (invert_y_) std::swap(axes[AxisRy][0], axes[AxisRy][1]);
        int32_t* to[] = {&out.x, &out.y, &out.z, &out.rx, &out.ry};
        for (size_t a = 0; a < kAxisCount; ++a) *to[a] = int32_t(std::lround((axes[a][0] - axes[a][1]) * 32767));
        // A direction pad without bindings still works in menus.
        const auto pad = [&](SDL_GamepadButton b) { return p.buttons[b] && std::ranges::none_of(routes_, [b](const Route& r) { return r.control == b; }); };
        const int right = int(pad(SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) - int(pad(SDL_GAMEPAD_BUTTON_DPAD_LEFT));
        const int up = int(pad(SDL_GAMEPAD_BUTTON_DPAD_UP)) - int(pad(SDL_GAMEPAD_BUTTON_DPAD_DOWN));
        if (right || up) out.pov = (int(std::lround(std::atan2(right, up) * 4 / std::numbers::pi)) + 8) % 8 * 4500;
    }
    for (size_t k = 0; k < keys.size(); ++k) if (keys[k] != keys_[k] && sink_.key) sink_.key(uint8_t(k), keys[k]);
    keys_ = keys;
    if (out == sent_) return;
    sent_ = out;
    if (sink_.state && active_) sink_.state(0, out);
}

bool Gamepads::handle(const SDL_Event& e) {
    switch (e.type) {
    case SDL_EVENT_JOYSTICK_ADDED: add(e.jdevice.which); return true;
    case SDL_EVENT_JOYSTICK_REMOVED: remove(e.jdevice.which); return true;
    case SDL_EVENT_GAMEPAD_ADDED: add(e.gdevice.which); return true;
    case SDL_EVENT_GAMEPAD_REMOVED: remove(e.gdevice.which); return true;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN: case SDL_EVENT_GAMEPAD_BUTTON_UP: {
        const auto p = pads_.find(e.gbutton.which);
        if (p == pads_.end() || e.gbutton.button >= SDL_GAMEPAD_BUTTON_COUNT) return true;
        p->second.buttons[e.gbutton.button] = e.gbutton.down;
        if (e.gbutton.which == active_) send();
        else if (e.gbutton.down && focused_) take_over(e.gbutton.which);
        return true;
    }
    case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
        const auto p = pads_.find(e.gaxis.which);
        if (p == pads_.end() || e.gaxis.axis >= SDL_GAMEPAD_AXIS_COUNT) return true;
        p->second.axes[e.gaxis.axis] = e.gaxis.value;
        if (e.gaxis.which == active_) send();
        else if (std::abs(int(e.gaxis.value)) > 16384 && focused_) take_over(e.gaxis.which); // not for a stick that drifts
        return true;
    }
    default: return e.type >= SDL_EVENT_JOYSTICK_AXIS_MOTION && e.type <= SDL_EVENT_GAMEPAD_STEAM_HANDLE_UPDATED;
    }
}

void Gamepads::stop_motors(Pad& p) {
    if (motors_[0] || motors_[1]) SDL_RumbleGamepad(p.device, 0, 0, 0);
    motors_[0] = motors_[1] = 0;
}
void Gamepads::update() {
    const auto p = pads_.find(active_);
    if (p == pads_.end()) return;
    const auto r = focused_ ? win32::input::rumble(0) : win32::input::Rumble{};
    const uint16_t low = uint16_t(std::lround(r.low * vibration_ * 65535)), high = uint16_t(std::lround(r.high * vibration_ * 65535));
    const uint64_t now = SDL_GetTicks();
    if (low == motors_[0] && high == motors_[1] && ((!low && !high) || now - motors_at_ < kMotorRefresh)) return;
    SDL_RumbleGamepad(p->second.device, low, high, low || high ? kMotorTime : 0); // false for controllers without motors
    motors_[0] = low; motors_[1] = high; motors_at_ = now;
}
void Gamepads::focus(bool on) {
    if (focused_ == on) return;
    focused_ = on;
    if (active_) send();
    if (!on) update();
}
SDL_GamepadType Gamepads::type() const {
    const auto p = pads_.find(active_);
    return p == pads_.end() ? SDL_GAMEPAD_TYPE_UNKNOWN : SDL_GetGamepadType(p->second.device);
}
} // namespace xmn::app
