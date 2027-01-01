#include "menus/original_input.h"
#include "zge/memory.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace xmn::menus::input {
using original::call_object, original::call_windows;

// ---- places of an action ----------------------------------------------------------------------------------------------------------------
ControlTable* ControlTable::clear() {
    std::memset(this, 0, sizeof *this);
    return this;
}
void ControlTable::look_up(uint32_t action, uint32_t place, uint32_t* device, uint32_t* code) const {
    if (device) *device = places[action][place].device;
    if (code) *code = places[action][place].code;
}
void ControlTable::first_of(uint32_t action, uint32_t* device, uint32_t* code) const {
    if (code) *code = 0;
    if (device) *device = 0;
    const Place* const first = std::ranges::find_if(places[action], [](const Place& p) { return p.device != NoDevice; });
    if (first != std::end(places[action])) look_up(action, uint32_t(first - places[action]), device, code);
}
void ControlTable::add(uint32_t action, uint32_t device, uint32_t code) {
    count = std::max(count, action + 1);
    Place* free = std::ranges::find_if(places[action], [](const Place& p) { return p.device == NoDevice; });
    if (free == std::end(places[action])) free = places[action];
    *free = {device, code, 0};
}
void ControlTable::set(uint32_t action, uint32_t place, uint32_t device, uint32_t code) {
    count = std::max(count, action + 1);
    places[action][place] = {device, code, 0};
}
float ControlTable::strongest(uint32_t action) const {
    if (action >= count) return 0;
    float best = 0;
    for (const Place& p : places[action])
        if (p.device != NoDevice && std::fabs(p.value) > std::fabs(best)) best = p.value;
    return best;
}
Controls* Controls::construct() {
    only_cleared = 0, centres_pointer = 1, smooths_mouse = 0;
    mouse_factor = 0.99f, mouse_limit = 10, last_x = 0, last_y = 0, kept = 1;
    table.clear();
    return this;
}

void make_controls(Ptr<Controls>* made) {
    void* const memory = zge::c_malloc(sizeof(Controls));
    *made = zge::ptr_to(memory ? static_cast<Controls*>(memory)->construct() : nullptr);
}

// ---- start and end ----------------------------------------------------------------------------------------------------------------------
Devices* Devices::construct() {
    smooths_mouse = 0, dead_zone = 0, waits_for_release = 0;
    least_strength = 0, is_ready = 0, mouse_scale = 0.01f, players = kPlayers;
    if (!original::library_is_loaded()) {
        const port::Temporary<std::array<char, 0x104>> folder;
        const port::Temporary<std::array<char, 0x114>> file;
        if (call_windows<uint32_t>(original::kSystemFolder, folder->data(), uint32_t(folder->size()))) {
            std::snprintf(file->data(), file->size(), "%s\\dinput8.dll", folder->data());
            const addr library_ = original::input_library() = call_windows<addr>(original::kLoadLibrary, file->data());
            const port::Temporary<std::array<char, 0x20>> name;
            std::strcpy(name->data(), "DirectInput8Create");
            original::create_input() = library_ ? call_windows<addr>(original::kFunctionOfLibrary, library_, name->data()) : 0;
        }
        original::library_is_loaded() = 1;
    }
    keyboard = 0, mouse = 0, library = 0;
    mouse_now = mouse_before = mouse_held = {};
    std::ranges::fill(pads_now, PadState{});
    std::ranges::fill(pads_before, PadState{});
    std::ranges::fill(pads_held, PadState{});
    std::ranges::fill(pads, 0);
    std::ranges::fill(effects, 0);
    std::ranges::fill(force_axes, 0);
    std::memset(force_steps, 0, sizeof force_steps);
    std::ranges::fill(instances, Guid{});
    std::ranges::fill(products, Guid{});
    std::ranges::fill(controls, Ptr<Controls>{});
    pads_there = 0;
    return this;
}
bool Devices::start(addr window_) {
    if (is_ready) return true;
    if (!window_) return false;
    if (library) return true;
    if (!original::create_input()) return false;
    window = window_;
    constexpr uint32_t kVersion = 0x800;
    port::Original<int32_t(addr, uint32_t, addr, addr*, uint32_t)>::call(original::create_input(), port::Convention::Stdcall, call_windows<addr>(original::kModule, 0u), kVersion, original::kInputInterface,
        &library, 0u);
    find(false);
    enum Mapping : uint32_t { ToVirtualKey = 1, ToLetter = 2 };
    constexpr uint32_t kIsAccent = 0x8000;
    for (uint32_t i = 0; i < kKeys; ++i) {
        const uint32_t letter = call_windows<uint32_t>(original::kMapKey, call_windows<uint32_t>(original::kMapKey, i, ToVirtualKey), ToLetter);
        if (!letter || letter & kIsAccent) continue;
        key_names[i][0] = char(std::toupper(int(letter & 0xff)));
        key_names[i][1] = 0;
    }
    constexpr struct { uint8_t key; const char* name; } kNames[] = {{0x01, "ESC"}, {0x0e, "BACK"}, {0x0f, "TAB"}, {0x1c, "ENTER"}, {0x9d, "RCTRL"}, {0x1d, "LCTRL"}, {0x2a, "LSHIFT"}, {0x36, "RSHIFT"},
        {0x39, "SPACE"}, {0x3a, "CAPSL"}, {0x46, "SCROLL"}, {0x38, "LALT"}, {0xb8, "RALT"}, {0xc5, "PAUSE"}, {0xc7, "HOME"}, {0xc9, "PGUP"}, {0xc8, "UP"}, {0xcb, "LEFT"}, {0xd0, "DOWN"}, {0xcd, "RIGHT"},
        {0xd3, "DEL"}, {0xd2, "INS"}, {0xcf, "END"}, {0xd1, "PGDWN"}, {0xb3, "KP,"}, {0x53, "KP."}, {0x9c, "KPEnter"}, {0xb5, "/"}, {0x4a, "-"}, {0x45, "NumL"}, {0x4e, "+"}, {0x37, "*"}, {0x52, "KP0"},
        {0x4f, "KP1"}, {0x50, "KP2"}, {0x51, "KP3"}, {0x4b, "KP4"}, {0x4c, "KP5"}, {0x4d, "KP6"}, {0x47, "KP7"}, {0x48, "KP8"}, {0x49, "KP9"}, {0x3b, "F1"}, {0x3c, "F2"}, {0x3d, "F3"}, {0x3e, "F4"},
        {0x3f, "F5"}, {0x40, "F6"}, {0x41, "F7"}, {0x42, "F8"}, {0x43, "F9"}, {0x44, "F10"}, {0x57, "F11"}, {0x58, "F12"}, {0x64, "F13"}, {0x65, "F14"}, {0x66, "F15"}};
    for (const auto& n : kNames) std::strcpy(key_names[n.key], n.name);
    is_ready = 1;
    return true;
}
namespace {
void end_object(addr& object) {
    if (object) call_object(object, original::Release);
    object = 0;
}
void end_device(addr& device) {
    if (device) call_object(device, original::Unacquire);
    end_object(device);
}
enum Sharing : uint32_t { Exclusive = 1, Shared = 2, InFront = 4, NoWindowsKey = 0x10 };
constexpr uint32_t kForceAxes = 2, kStrongest = 10000;
struct Effect {                                             // DIEFFECT
    enum Flag : uint32_t { ByOffset = 2, Cartesian = 0x10 };
    uint32_t bytes = 0x38, flags = ByOffset | Cartesian, length = 0, sample_period = 0, gain = 0, trigger = 0, trigger_repeat = 0, axis_count = kForceAxes;
    addr axes = 0, directions = 0, envelope = 0;
    uint32_t kind_bytes = 4;                                // a constant force has one number
    addr kind = 0;
    uint32_t delay = 0;
};
static_assert(sizeof(Effect) == 0x38);
} // namespace
void Devices::release() {
    for (uint32_t i = 0; i < 4; ++i) {                      // of the ten
        end_device(pads[i]);
        end_object(effects[i]);
    }
    end_device(keyboard);
    end_device(mouse);
    end_object(library);
    is_ready = 0;
}

// ---- which pads there are ---------------------------------------------------------------------------------------------------------------
void Devices::find(bool adds) {
    may_add = adds;
    std::fill_n(is_found, kPads - 1, 0);                    // the last one stays
    enum Search : uint32_t { Pads = 4, Attached = 1 };
    call_object(library, original::EnumDevices, Pads, original::kPadFound, this, Attached);
    const auto make = [this](addr& device, addr guid, addr format, uint32_t sharing) {
        const port::Temporary<addr> made;
        if (device || call_object(library, original::CreateDevice, guid, &*made, 0u) < 0) return;
        device = *made;
        call_object(device, original::SetDataFormat, format);
        call_object(device, original::SetCooperativeLevel, window, sharing);
        call_object(device, original::Acquire);
    };
    make(keyboard, original::kSystemKeyboard, original::kKeyboardFormat, Shared | InFront | NoWindowsKey);
    make(mouse, original::kSystemMouse, original::kMouseFormat, Shared | InFront);
    for (uint32_t i = 0; i < kPads; ++i) {
        if (is_found[i] || !pads[i]) continue;
        pads_now[i] = pads_before[i] = {};
        end_device(pads[i]);
        end_object(effects[i]);
        force_steps[i][0] = force_steps[i][1] = 0;
        force_axes[i] = 0;
    }
    for (uint32_t to = 0; to < kPads; ++to) {               // without gaps
        if (is_found[to]) continue;
        uint32_t from = to + 1;
        while (from < kPads && !is_found[from]) ++from;
        if (from < kPads) move_pad(to, from);
    }
    may_add = 0;
}
void Devices::move_pad(uint32_t to, uint32_t from) {
    is_found[to] = 1, is_found[from] = 0;
    pads_now[to] = pads_before[to] = {};
    std::strcpy(names[to], names[from]);
    std::memset(names[from], 0, sizeof names[from]);
    instances[to] = instances[from], instances[from] = {};
    products[to] = products[from], products[from] = {};
    pads[to] = pads[from], pads[from] = 0;
    effects[to] = effects[from], effects[from] = 0;
    force_axes[to] = force_axes[from], force_axes[from] = 0;
    for (uint32_t axis = 0; axis < kForceAxes; ++axis) force_steps[to][axis] = force_steps[from][axis], force_steps[from][axis] = 0;
}
uint32_t Devices::add_pad(const DeviceInstance* d) {
    constexpr uint32_t kGoOn = 1;
    uint32_t i = 0;
    while (i < kPads && std::memcmp(&instances[i], &d->instance, sizeof(Guid)) != 0) ++i;
    if (i == kPads) {
        if (!may_add) return kGoOn;
        i = uint32_t(std::ranges::find(pads, 0u) - pads);
        if (i == kPads) return kGoOn;
        instances[i] = d->instance;
        products[i] = d->product;
    }
    if (!pads[i]) {
        const port::Temporary<addr> made;
        if (call_object(library, original::CreateDevice, &d->instance, &*made, 0u) < 0) return kGoOn;
        const addr device = pads[i] = *made;
        call_object(device, original::SetDataFormat, original::kPadFormat);
        call_object(device, original::SetCooperativeLevel, window, Exclusive | InFront);
        struct Found { Ptr<Devices> devices; addr device; };
        const port::Temporary<Found> found;
        *found = {zge::ptr_to(this), device};
        constexpr uint32_t kAxes = 3;
        call_object(device, original::EnumObjects, original::kAxisFound, &*found, kAxes);
        if (force_axes[i]) {
            struct Order { Effect effect; uint32_t axes[kForceAxes], directions[kForceAxes], strength; };
            const port::Temporary<Order> order;
            order->axes[1] = 4;                             // offsets of x and y in the state of the pad
            order->effect = Effect{};
            order->effect.length = order->effect.trigger = ~0u;
            order->effect.gain = kStrongest;
            order->effect.axes = guest::to_guest(order->axes), order->effect.directions = guest::to_guest(order->directions), order->effect.kind = guest::to_guest(&order->strength);
            end_object(effects[i]);
            call_object(device, original::CreateEffect, original::kConstantForce.at, &order->effect, &effects[i], 0u);
        }
        call_object(device, original::Acquire);
    }
    const size_t length = std::find(d->name, d->name + sizeof names[i], 0) - d->name; // without an end if there is no room
    std::fill(std::copy_n(d->name, length, names[i]), std::end(names[i]), 0);
    is_found[i] = 1;
    return kGoOn;
}
uint32_t Devices::add_axis(const AxisInstance* axis, addr device) {
    struct Range { uint32_t bytes, head_bytes, object, how; int32_t least, most; }; // DIPROPRANGE
    enum : uint32_t { ById = 2, RangeOfAxis = 4, HasForce = 1 };
    const port::Temporary<Range> range;
    *range = {sizeof(Range), 0x10, axis->id, ById, -1000, 1000};
    call_object(device, original::SetProperty, RangeOfAxis, &*range);
    const uint32_t i = pads[1] == device;                   // only the first two
    if (axis->flags & HasForce && force_axes[i] < kForceAxes) force_steps[i][force_axes[i]++] = axis->force_steps;
    return 1;
}

// ---- reading ----------------------------------------------------------------------------------------------------------------------------
namespace {
bool answers(addr device) {
    if (call_object(device, original::Poll) >= 0) return true;
    return call_object(device, original::Acquire) >= 0 && call_object(device, original::Poll) >= 0;
}
// A value that is still the same as at the change of the controls does not count.
template <class T> bool still_held(T& now, T& held, T rest, T nothing) {
    if (now == held && held != rest) {
        now = nothing;
        return true;
    }
    held = nothing;
    return false;
}
} // namespace
void Devices::read() {
    read_keyboard();
    read_mouse();
    read_pads();
    if (waits_for_release) forget_held();
    for (uint32_t i = 0; i < players; ++i)
        if (Controls* const c = controls[i].get()) evaluate(&c->table, i);
}
void Devices::read_keyboard() {
    std::ranges::copy(keys_now, keys_before);
    const int32_t error = call_object(keyboard, original::GetDeviceState, kKeys, keys_now);
    if (error != original::kLost && error != original::kNotAcquired) return;
    if (call_object(keyboard, original::Acquire) >= 0) call_object(keyboard, original::GetDeviceState, kKeys, keys_now);
    else std::ranges::fill(keys_now, 0);
}
void Devices::read_mouse() {
    if (!mouse) return;
    const bool works = answers(mouse);
    mouse_before = mouse_now;
    if (works) call_object(mouse, original::GetDeviceState, uint32_t(sizeof mouse_now), &mouse_now);
    else mouse_now = {};
    if (!smooths_mouse) return;
    original::Movement& last = original::last_movement();
    if (!mouse_now.x) mouse_now.x = last.x / 2;
    last.x = mouse_now.x;
    if (!mouse_now.y) mouse_now.y = last.y / 2;
    last.y = mouse_now.y;
}
void Devices::read_pads() {
    constexpr uint32_t kNoDirection = 0xffff;
    pads_there = 0;
    for (uint32_t i = 0; i < kPads; ++i) {
        if (!pads[i]) continue;
        PadState& now = pads_now[i];
        pads_before[i] = now;
        if (!answers(pads[i]) || call_object(pads[i], original::GetDeviceState, uint32_t(sizeof now), &now) < 0) {
            now = {};
            std::ranges::fill(now.directions, kNoDirection);
            continue;
        }
        if (dead_zone > 0)
            for (int32_t& axis : now.axes)
                if (axis > -dead_zone && axis < dead_zone) axis = 0;
        pads_there |= 1u << i;
    }
}
void Devices::forget_held() {
    bool any = false;
    const auto check = [&any]<class T>(T& now, T& held, T rest, T nothing) { any |= still_held(now, held, rest, nothing); };
    for (uint32_t i = 0; i < kKeys; ++i) check.operator()<uint8_t>(keys_now[i], keys_held[i], 0, 0);
    check.operator()<int32_t>(mouse_now.x, mouse_held.x, 0, 0);
    check.operator()<int32_t>(mouse_now.y, mouse_held.y, 0, 0);
    check.operator()<int32_t>(mouse_now.wheel, mouse_held.wheel, 0, 0);
    for (uint32_t i = 0; i < std::size(mouse_now.buttons); ++i) check.operator()<uint8_t>(mouse_now.buttons[i], mouse_held.buttons[i], 0, 0);
    constexpr uint32_t kButtons = 30;
    for (uint32_t i = 0; i < kPads; ++i) {
        if (!pads[i]) continue;
        PadState &now = pads_now[i], &held = pads_held[i];
        for (uint32_t k = 0; k < std::size(now.axes); ++k) check.operator()<int32_t>(now.axes[k], held.axes[k], 0, 0);
        for (uint32_t k = 0; k < std::size(now.sliders); ++k) check.operator()<int32_t>(now.sliders[k], held.sliders[k], 0, 0);
        for (uint32_t k = 0; k < std::size(now.directions); ++k) check.operator()<uint32_t>(now.directions[k], held.directions[k], ~0u, 0xffff);
        for (uint32_t k = 0; k < kButtons; ++k) check.operator()<uint8_t>(now.buttons[k], held.buttons[k], 0, 0);
    }
    if (!any) waits_for_release = 0;
}
void Devices::evaluate(ControlTable* table, uint32_t player) {
    x87 value = 0;
    for (uint32_t action = 0; action < table->count; ++action)
        for (Place& p : table->places[action]) {
            if (p.device == NoDevice) continue;
            if (p.device == Keyboard) value = keys_now[p.code] ? 1 : 0;
            else if (p.device == Mouse) value = mouse_value(p.code, player);
            else if (p.device <= LastPad) value = pad_value(p.device - FirstPad, p.code);
            p.value = float(value);
        }
}
void evaluate(Devices* d, ControlTable* table, uint32_t player) { d->evaluate(table, player); }

x87 Devices::mouse_value(uint32_t code, uint32_t player) {
    float y = float(x87(mouse_now.y) * mouse_scale), x = float(x87(mouse_now.x) * mouse_scale);
    if (Controls* const c = controls[player].get(); c && c->smooths_mouse) {
        x = float((x87(x) * c->kept + c->last_x) * c->mouse_factor);
        y = float((x87(y) * c->kept + c->last_y) * c->mouse_factor);
        const auto limit = [c](float& v) {
            if (!(v < c->mouse_limit)) v = c->mouse_limit;
            if (v <= -c->mouse_limit) v = -c->mouse_limit;
        };
        limit(x), limit(y);
        c->last_x = x, c->last_y = y;
    }
    const auto pressed = [this](uint32_t button) { return x87(mouse_now.buttons[button] ? 1 : 0); };
    switch (code) {
    case LeftButton: return pressed(0);
    case RightButton: return pressed(1);
    case MiddleButton: return pressed(2);
    case Wheel: return mouse_now.wheel > 1 ? 1 : mouse_now.wheel >= -1 ? 0 : -1;
    case WheelUp: return mouse_now.wheel > 0 ? 1 : 0;
    case WheelDown: return mouse_now.wheel < 0 ? 1 : 0;
    case MouseY: return y;
    case MouseX: return x;
    case MouseUp: return y < 0 ? x87(y) * -1.0f : 0;
    case MouseDown: return y > 0 ? y : 0;
    case MouseLeft: return x < 0 ? x87(x) * -1.0f : 0;
    case MouseRight: return x > 0 ? x : 0;
    default: return 0;
    }
}
int32_t part_of(const PadState* s, uint32_t code) {
    constexpr int32_t kWhole = 1000;
    if (code >= FirstAxis && code <= LastAxis) {
        const uint32_t axis = (code - FirstAxis) / 2;
        const int32_t v = axis < std::size(s->axes) ? s->axes[axis] : s->sliders[axis - std::size(s->axes)];
        const bool is_positive = (code - FirstAxis) % 2 == 0;
        return is_positive ? std::max(v, 0) : v < 0 ? int32_t(0u - uint32_t(v)) : 0;
    }
    if (code < FirstDirection || code > LastDirection) return 0;
    const uint32_t angle = s->directions[0];                // in hundredths of a degree, 0 is up
    if (uint16_t(angle) == 0xffff) return 0;
    const auto between = [angle](uint32_t from, uint32_t to) { return angle >= from && angle <= to; };
    switch (code - FirstDirection) {
    case 0: return between(2250, 15750) ? kWhole : 0;
    case 1: return between(20250, 33750) ? kWhole : 0;
    case 2: return between(11250, 24750) ? kWhole : 0;
    default: return angle >= 29250 || angle <= 6750 ? kWhole : 0;
    }
}
namespace {
x87 value_of(const PadState& s, uint32_t code) {
    if (code >= FirstButton && code <= LastButton) return s.buttons[code - FirstButton] ? 1 : 0;
    if (code >= FirstAxis && code <= LastDirection) return x87(part_of(&s, code)) * 0.001f;
    return 0;
}
} // namespace
x87 Devices::pad_value(uint32_t pad, uint32_t code) const { return is_found[pad] ? value_of(pads_now[pad], code) : 0; }
x87 Devices::pad_value_before(uint32_t pad, uint32_t code) const { return value_of(pads_before[pad], code); }

// ---- questions and orders ---------------------------------------------------------------------------------------------------------------
void Devices::set_dead_zone(float part) { dead_zone = int32_t(x87(part) * 1000.0f); }
uint32_t Devices::pad_count() const { return uint32_t(std::ranges::find(pads, 0u) - pads); }
addr Devices::pad(int32_t i) const { return i >= 0 && i < int32_t(kPads) ? pads[i] : 0; }
void Devices::use(uint32_t player, Controls* c) {
    if (controls[player].get() == c) return;
    controls[player] = zge::ptr_to(c);
    if (c->centres_pointer) {
        struct Rectangle { int32_t left, top, right, bottom; };
        struct Point { int32_t x, y; };
        const port::Temporary<Rectangle> inside;
        const port::Temporary<Point> centre;
        call_windows<int32_t>(original::kClientRect, window, &*inside);
        *centre = {(inside->right - inside->left) / 2, (inside->bottom - inside->top) / 2};
        call_windows<int32_t>(original::kToScreen, window, &*centre);
        call_windows<int32_t>(original::kSetPointer, centre->x, centre->y);
    }
    std::ranges::copy(keys_now, keys_held);
    std::ranges::copy(pads_now, pads_held);
    mouse_held = mouse_now;
    waits_for_release = 1;
}
void Devices::vibrate(uint32_t pad, uint32_t right, uint32_t left) {
    const addr effect = effects[pad];
    if (!effect) return;
    if (!right && !left) {
        call_object(effect, original::Stop);
        return;
    }
    constexpr float kPart = 1.52590219e-05f;                // 1 / 65535
    const uint32_t steps = force_steps[pad][0];
    const uint32_t x = uint32_t(int64_t(x87(right) * steps * kPart)), y = uint32_t(int64_t(x87(force_steps[pad][1]) * left * kPart));
    struct Order { Effect effect; uint32_t directions[kForceAxes], strength; };
    const port::Temporary<Order> order;
    if (force_axes[pad] == 1) order->strength = uint32_t(int64_t(x87(x) / steps * float(kStrongest)));
    else {
        order->directions[0] = x, order->directions[1] = y;
        order->strength = uint32_t(int64_t(zge::square_root(x87(x) * x + x87(y) * y) / steps * float(kStrongest)));
    }
    order->effect = Effect{};
    order->effect.directions = guest::to_guest(order->directions), order->effect.kind = guest::to_guest(&order->strength);
    enum : uint32_t { Direction = 0x40, Kind = 0x100, Start = 0x20000000 };
    call_object(effect, original::SetParameters, &order->effect, uint32_t(Direction | Kind | Start));
}
const char* Devices::product_of(uint32_t pad) const {
    struct Parts { uint32_t a; uint16_t b, c; uint8_t d[8]; };
    const auto& p = reinterpret_cast<const Parts&>(products[pad]);
    char* const text = original::product_text();
    std::sprintf(text, "%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X", p.a, p.b, p.c, p.d[0], p.d[1], p.d[2], p.d[3], p.d[4], p.d[5], p.d[6], p.d[7]);
    return text;
}

// ---- names ------------------------------------------------------------------------------------------------------------------------------
void Devices::name_mouse(const char* left, const char* right, const char* middle, const char* button, const char* axis, const char* wheel_up, const char* wheel_down) {
    std::strcpy(left_name, left);
    std::strcpy(right_name, right);
    std::strcpy(middle_name, middle);
    std::strcpy(mouse_button_pattern, button);
    std::strcpy(mouse_axis_pattern, axis);
    std::strcpy(wheel_up_name, wheel_up);
    std::strcpy(wheel_down_name, wheel_down);
}
void Devices::name_pads(const char* axis, const char* direction, const char* button) {
    std::strcpy(pad_axis_pattern, axis);
    std::strcpy(pad_direction_pattern, direction);
    std::strcpy(pad_button_pattern, button);
}
void Devices::name_key(uint32_t key, const char* name) { std::strcpy(key_names[key], name); }
const char* Devices::name_of(uint32_t device, uint32_t code) {
    if (code == ~0u || code == 0xffff) return nullptr;
    if (device == Keyboard) {
        if (code >= kKeys) return original::kSpace;
        return std::strcpy(original::key_name(), key_names[code]);
    }
    const auto empty = [](char* text) { return static_cast<char*>(std::memset(text, 0, original::kNameRoom)); };
    const auto fill = [](char* to, const char* pattern, const char* part) { // the patterns are texts of the game with one %s
        std::snprintf(to, original::kNameRoom, pattern, part);
        return to;
    };
    constexpr const char *kRight = "X+", *kLeft = "X-", *kDown = "Y+", *kUp = "Y-";
    if (device == Mouse) {
        char* const text = empty(original::mouse_name());
        switch (code) {
        case LeftButton: return left_name;
        case RightButton: return right_name;
        case MiddleButton: return middle_name;
        case WheelUp: return wheel_up_name;
        case WheelDown: return wheel_down_name;
        case MouseX: return fill(text, mouse_axis_pattern, "X");
        case MouseY: return fill(text, mouse_axis_pattern, "Y");
        case Wheel: return fill(text, mouse_axis_pattern, "Z");
        case MouseUp: return fill(text, mouse_axis_pattern, kUp);
        case MouseDown: return fill(text, mouse_axis_pattern, kDown);
        case MouseLeft: return fill(text, mouse_axis_pattern, kLeft);
        case MouseRight: return fill(text, mouse_axis_pattern, kRight);
        default:
            if (code > MiddleButton && code <= MiddleButton + 5) {
                const char number[] = {char('4' + (code - MiddleButton - 1)), 0};
                fill(text, mouse_button_pattern, number);
            }
            return text;
        }
    }
    if (device < FirstPad || device > LastPad) return nullptr;
    char part[16];
    if (code >= FirstButton && code <= LastButton) {
        std::snprintf(part, sizeof part, "%d", int(code - FirstButton + 1));
        return fill(empty(original::button_name()), pad_button_pattern, part);
    }
    if (code >= FirstAxis && code <= LastAxis) {
        constexpr const char* kStick[] = {"LX+", "LX-", "LY+", "LY-"};
        const uint32_t half = code - FirstAxis;
        if (half >= std::size(kStick)) std::snprintf(part, sizeof part, half % 2 ? "%d-" : "%d+", int(half / 2 + 1));
        return fill(empty(original::axis_name()), pad_axis_pattern, half < std::size(kStick) ? kStick[half] : part);
    }
    if (code < FirstDirection || code > LastDirection) return nullptr;
    constexpr const char* kDirections[] = {kRight, kLeft, kDown, kUp};
    return fill(empty(original::direction_name()), pad_direction_pattern, kDirections[code - FirstDirection]);
}
const char* Devices::name_of_place(uint32_t action, uint32_t place, const Controls* c) {
    uint32_t device, code;
    c->table.look_up(action, place, &device, &code);
    return name_of(device, code);
}
} // namespace xmn::menus::input
