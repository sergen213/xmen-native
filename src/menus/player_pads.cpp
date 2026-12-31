#include "zge/files.h"
#include "menus/original_input.h"
#include "zge/renderer.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace xmn::menus::input {
namespace {
constexpr uint32_t kPlayers = Devices::kPlayers;
constexpr uint8_t kFull = 0xff;
constexpr uint32_t kNumber = ~0u;                           // for one that nothing sets
template <class T> T* element_of(zge::Link* l) { return reinterpret_cast<T*>(static_cast<zge::PoolLink*>(l) + 1); }
void forget_values(PlayerPad* p) {
    p->values = {};
    p->cleared_with_values = 0;
}
void connect(PadDevice* d, uint32_t number, uint32_t bit) {
    d->handle = open_pad(0, number, 0, 0);
    abilities_of(d->handle, &d->abilities);
    d->bit = bit;
    d->number = int32_t(number);
    original::pad_devices().used |= bit;
    d->owner->flags |= PlayerPad::IsThere;
}
} // namespace

// ---- the functions of the console -------------------------------------------------------------------------------------------------------
int32_t open_pad(uint32_t kind, uint32_t player, uint32_t, uint32_t) { return !kind && player < original::devices()->players ? int32_t(player + 1) : 0; }
uint32_t pads_there(uint32_t kind) {
    if (kind) return 0;
    uint32_t all = 0;
    for (uint32_t i = 0; i < kPlayers; ++i)
        if (original::devices()->players > i) all |= 1u << i;
    return all;
}
void look_for_changes(uint32_t, uint32_t* added, uint32_t* removed) {
    uint32_t& before = original::pads_before();
    const uint32_t now = original::devices()->pads_there;
    *added = now & ~before;
    *removed = before & ~now;
    before = now;
}
void abilities_of(int32_t handle, PadAbilities* a) {
    a->is_there = 1;
    if (original::devices()->has_force(uint32_t(handle - 1))) a->right = a->left = 0xffff;
}
int32_t send(int32_t handle, Vibration* v) {
    if (original::devices()->has_force(uint32_t(handle - 1))) original::devices()->vibrate(uint32_t(handle - 1), v->right, v->left);
    v->state = 0;
    return 0;
}
int32_t read_pad(int32_t handle, Packet* p) {
    // Rows of the controls.
    enum Row : uint32_t { Triggers = 4, Start = 0xc, Back, LeftStick, RightStick, MoveUp, MoveDown, MoveLeft, MoveRight, LookUp, LookDown, LookLeft, LookRight, Up, Down, Left, Right };
    original::devices()->read();
    const ControlTable& t = original::devices()->controls[handle - 1]->table;
    p->buttons = 0;
    std::memset(p->triggers, 0, sizeof p->triggers + sizeof p->padding);
    std::ranges::fill(p->sticks, 0);
    const auto stick = [&t](int32_t& to, Row first, float of_first, Row second, float of_second) {
        const int32_t a = int32_t(x87(t.strongest(first)) * of_first), b = int32_t(x87(t.strongest(second)) * of_second);
        if (std::abs(a) > std::abs(b)) to = a;
        else if (std::abs(a) != std::abs(b)) to = b;
    };
    constexpr float kMost = 32767.0f;
    stick(p->sticks[0], MoveLeft, -kMost, MoveRight, kMost);
    stick(p->sticks[1], MoveUp, kMost, MoveDown, -kMost);
    stick(p->sticks[2], LookLeft, -kMost, LookRight, kMost);
    stick(p->sticks[3], LookUp, kMost, LookDown, -kMost);
    for (uint32_t i = 0; i < std::size(p->triggers); ++i) p->triggers[i] = uint8_t(int32_t(x87(t.strongest(Triggers + i)) * 255.0f));
    constexpr struct { Row row; Packet::Button button; } kButtons[] = {{Start, Packet::Start}, {Back, Packet::Back}, {LeftStick, Packet::LeftStick}, {RightStick, Packet::RightStick}},
        kDirections[] = {{Up, Packet::Up}, {Down, Packet::Down}, {Left, Packet::Left}, {Right, Packet::Right}};
    for (const auto& b : kButtons)
        if (t.strongest(b.row) != 0) p->buttons |= b.button;
    for (const auto& b : kDirections)
        if (t.strongest(b.row) > original::devices()->least_strength) p->buttons |= b.button;
    return 0;
}
void start_devices() { original::devices()->start(original::window()); }

// ---- pads of the players ----------------------------------------------------------------------------------------------------------------
int start_pad_devices() {
    original::PadDevices& all = original::pad_devices();
    if (all.is_ready) return 1;
    all.is_ready = 1;
    all.all = zge::ptr_to(zge::create_pool(sizeof(PadDevice), 4, 0, 0, original::kReleasePad));
    all.used = 0;
    return 1;
}
PadDevice* new_device(PlayerPad* owner) {
    auto* const d = static_cast<PadDevice*>(zge::take(original::pad_devices().all.get()));
    *d = {};
    d->owner = zge::ptr_to(owner);
    owner->flags |= PlayerPad::IsThere;
    const uint32_t there = pads_there(0), used = original::pad_devices().used;
    uint32_t i = 0;
    while (i < kPlayers && !(there & ~used & 1u << i)) ++i;
    if (i < kPlayers) connect(d, i, 1u << i);
    else {
        d->bit = 0;
        d->number = -1;
        owner->flags &= uint16_t(~PlayerPad::IsThere);
    }
    owner->held = 0;
    forget_values(owner);
    return d;
}
int start_pads() {
    original::Pads& all = original::pads();
    if (all.is_ready) return 1;
    all.is_ready = 1;
    all.all = zge::ptr_to(zge::create_pool(sizeof(PlayerPad), 2, 0, 0, original::kReleasePad));
    start_pad_devices();
    return 1;
}
int end_pads() {
    original::Pads& all = original::pads();
    if (!all.is_ready) return 1;
    zge::destroy(all.all.get());
    if (original::PadDevices& devices = original::pad_devices(); devices.is_ready) {
        zge::destroy(devices.all.get());
        devices.is_ready = 0;
    }
    all.is_ready = 0;
    return 1;
}
PlayerPad* new_pad(uint32_t player) {
    zge::Pool* const all = original::pads().all.get();
    auto* const p = static_cast<PlayerPad*>(zge::take(all));
    *p = {};
    p->wanted = p->strengths_wanted = kNumber;
    p->device = zge::ptr_to(new_device(p));
    p->player = player;
    return p;
}
int delete_pad(PlayerPad* p) {
    PadDevice* const d = p->device.get();
    const uint32_t bit = d->bit;
    zge::give_back(original::pad_devices().all.get(), d);
    original::pad_devices().used &= ~bit;
    zge::give_back(original::pads().all.get(), p);
    return 1;
}
PlayerPad* pad_of(uint32_t player) {
    zge::Pool* const all = original::pads().all.get();
    zge::Link* l = all ? all->used.last.get() : nullptr;
    for (; l && player; --player) l = l->previous.get();
    return l ? element_of<PlayerPad>(l) : nullptr;
}
int32_t number_of(const PlayerPad* p) { return p->device->number; }
bool can_vibrate(const PlayerPad* p) { return p->device && original::devices()->has_force(0) && original::vibration_is_on(); }
namespace {
void change_vibration(PadDevice* d, uint32_t right, uint32_t left) {
    Vibration& v = d->vibration;
    v.right = right & 0xffff;
    v.left = left & 0xffff;
    d->owner->right = right;
    d->owner->left = left;
    send(d->handle, &v);
}
} // namespace
void vibrate(PlayerPad* p, uint32_t left, uint32_t right, uint32_t milliseconds, uint32_t last_argument) {
    PadDevice* const d = p->device.get();
    if (!d) return;
    d->last_argument = last_argument;
    d->started = zge::clock_time();
    d->length = milliseconds;
    d->lost_per_ms = {};
    if (milliseconds) d->lost_per_ms = {float(x87(right) / milliseconds), float(x87(left) / milliseconds)};
    d->at_start = {float(right), float(left)};
    Vibration& v = d->vibration;
    if (v.state == PadDevice::kBusy || !d->handle) return;
    if (!left && !right && !milliseconds) change_vibration(d, 0, 0);
    if ((right != v.right || left != v.left) && v.state != PadDevice::kBusy && d->handle) change_vibration(d, right, left);
}

// ---- once a step ------------------------------------------------------------------------------------------------------------------------
namespace {
void fade_vibration(PadDevice* d) {
    const x87 time = zge::clock_time() - d->started;
    const auto left_of = [time](float at_start, float per_ms) { return std::max(int32_t(at_start - time * per_ms), 0); };
    const int32_t right = left_of(d->at_start.right, d->lost_per_ms.right), left = left_of(d->at_start.left, d->lost_per_ms.left);
    if (!right) d->at_start.right = d->lost_per_ms.right = 0;
    if (!left) d->at_start.left = d->lost_per_ms.left = 0;
    if ((uint32_t(right) != d->vibration.right || uint32_t(left) != d->vibration.left) && d->vibration.state != PadDevice::kBusy) change_vibration(d, uint32_t(right), uint32_t(left));
}
// A pad that was plugged in takes the place it had, or the first one. True if it did.
bool look_for_pad(PadDevice* d, uint32_t added) {
    const uint32_t used = original::pad_devices().used;
    if (d->owner->flags & PlayerPad::IsThere) return false;
    if (d->number != -1) {
        if (!(added & ~used & d->bit)) return false;
        d->handle = open_pad(0, uint32_t(d->number), 0, 0);
        if (!d->handle) return false;
        abilities_of(d->handle, &d->abilities);
        original::pad_devices().used |= d->bit;
        d->owner->flags |= PlayerPad::IsThere;
    } else {
        if (!(added & ~used)) return false;
        uint32_t i = 0;
        while (i < kPlayers && !(added & ~used & 1u << i)) ++i;
        connect(d, i, 1u << i);
    }
    d->owner->held = 0;
    forget_values(d->owner.get());
    return true;
}
void look_for_devices() {                                   // after one was lost, when the space bar is pressed
    constexpr uint32_t kSpaceBar = 0x39;
    original::devices()->read();
    if (!original::devices()->is_down(kSpaceBar)) return;
    original::devices()->find(true);
    std::fill_n(original::lost_devices(), Devices::kPads, 0);
    original::any_device_is_lost() = 0;
}
// What the main program adds to the state of the pad, takes from it or does with it.
void change_packet(Packet& p) {
    enum Mode : uint32_t { InPlay = 0, Mode4 = 4, Mode9 = 9 };
    sidecar::WindowState& w = original::window_state();
    uint32_t& mode = original::mode_of_main_program();
    uint8_t &first = p.triggers[0], &second = p.triggers[1];
    constexpr uint16_t kDirections = Packet::Up | Packet::Down | Packet::Left | Packet::Right;
    Packet& last = original::last_packet();
    if (w.repeats_last_step && mode != InPlay) {                   // what was pressed at the last step counts once more
        const Packet before = last;
        if (before.triggers[1] == kFull && mode == Mode9) mode = InPlay;
        last = p;
        if (before.triggers[0] == kFull) first = kFull;
        if (before.triggers[1] == kFull) second = kFull;
        p.buttons |= before.buttons & kDirections;
    } else last = p;
    keys::KeyMenu& page = original::key_menu();
    if (original::key_page_is_open() && !keys::waits()) page.window->use_pad();
    if (keys::was_just_closed()) p.buttons = 0, second = 0;
    if (original::pad_has_focus() && mode != Mode4) {
        p = {};
        if (original::leaves_page()) second = kFull, original::leaves_page() = 0;
    }
    if (w.wheel_moves_choice)
        if (const int32_t wheel = int32_t(original::devices()->mouse_value(Wheel, 0))) p.buttons |= wheel < 0 ? Packet::Down : Packet::Up;
    if (w.types_text) {
        if (w.key_was_typed && !w.has_popup && first == kFull) p.buttons |= Packet::Start, first = 0;
        if (p.buttons & kDirections) w.key_was_typed = 0;
    }
    if (original::front_end_runs() && !w.accept_presses_start) {
        original::FilmTime& film = original::film_time();
        if (film.was_pressed) film.was_pressed = 0;
        else {
            film.milliseconds = double(x87(original::step_time()) + film.milliseconds);
            const bool is_over = film.milliseconds >= 2500.0;
            if (is_over) original::front_end_runs() = 0;
            if (is_over || film.shall_press) p.buttons |= Packet::Start, film.shall_press = 0;
            film.was_pressed = 1;
        }
    }
    if (w.repeats_last_step && mode != InPlay && mode != Mode4 && original::key_page_is_open()) page.window->close(1);
}
// The mouse turns the camera faster, for each hero in another way.
void change_turn(PadDevice* d) {
    Devices* const all = original::devices();
    const Controls* const c = all->controls[0].get();
    int32_t &x = d->sticks[2], &y = d->sticks[3];
    const bool by_mouse = all->mouse_value(MouseX, 0) != 0 || all->mouse_value(MouseY, 0) != 0;
    constexpr int32_t kLeast = 1000, kMost = 0x7fff;
    const original::HeroControls& of = original::hero_controls();
    const original::MouseFactors& factors = original::mouse_factors();
    original::Turn& kept = original::kept_turn();
    const auto times = [](int32_t v, float factor) { return int32_t(float(v) * factor); };
    if (c == of.wolverine.get()) {
        if (!by_mouse && (std::abs(x) > kLeast || std::abs(y) > kLeast)) kept = {};
        else x = times(x, factors.wolverine) + kept.x, y = times(y, factors.wolverine) + kept.y;
    }
    if (!by_mouse) return;
    if (c == of.nightcrawler.get()) x = times(x, factors.nightcrawler), y = times(y, factors.nightcrawler);
    else if (c == of.wolverine.get()) kept = {x = std::clamp(x, -kMost, kMost), y = std::clamp(y, -kMost, kMost)};
}
// The packet in the form that the game asks for. Returns the buttons.
uint32_t tell_player(PadDevice* d) {
    constexpr uint8_t kPressed = 0x10;                      // of a trigger
    d->buttons_now = d->buttons_again = d->buttons;
    constexpr float kPart = 3.05171125e-05f;                // 1 / 32768
    for (uint32_t i = 0; i < std::size(d->sticks); ++i) d->stick_values[i] = (float(d->sticks[i]) + 0.5f) * (i % 2 ? -kPart : kPart);
    for (uint32_t i = 0; i < std::size(d->triggers); ++i) d->triggers_pressed[i] = d->triggers_pressed_now[i] = d->triggers[i] > kPressed;
    uint32_t held = 0;
    PlayerPad::Values& v = d->owner->values;
    std::ranges::copy(d->stick_values, v.sticks);
    const auto is = [d](Packet::Button b) { return (d->buttons_now & b) != 0; };
    if (is(Packet::Up)) held |= PlayerPad::Up, v.up = 1, v.down = 0;
    if (is(Packet::Down)) held = (held & ~PlayerPad::Up) | PlayerPad::Down, v.down = 1, v.up = 0;
    if (is(Packet::Left)) held |= PlayerPad::Left, v.left = 1, v.right = 0;
    if (is(Packet::Right)) held = (held & ~PlayerPad::Left) | PlayerPad::Right, v.right = 1, v.left = 0;
    if (is(Packet::Start)) held |= PlayerPad::Start, v.start = 1;
    if (is(Packet::Back)) held |= PlayerPad::Back, v.back = 1;
    if (is(Packet::LeftStick)) held |= PlayerPad::LeftStick | PlayerPad::LeftStick2, v.left_stick = v.left_stick2 = 1;
    if (is(Packet::RightStick)) held |= PlayerPad::RightStick | PlayerPad::RightStick2, v.right_stick = v.right_stick2 = 1;
    const struct { PlayerPad::Button button; float& value; } triggers[] = {{PlayerPad::Trigger0, v.trigger0}, {PlayerPad::Trigger1, v.trigger1}, {PlayerPad::Trigger2, v.trigger2},
        {PlayerPad::Trigger3, v.trigger3}, {PlayerPad::Trigger4, v.trigger4}, {PlayerPad::Trigger5, v.trigger5}, {PlayerPad::Trigger6, v.trigger6}, {PlayerPad::Trigger7, v.trigger7}};
    for (uint32_t i = 0; i < std::size(triggers); ++i)
        if (d->triggers_pressed_now[i]) held |= triggers[i].button, triggers[i].value = float(d->triggers[i]) * 0.00418410031f; // 1 / 239
    return held;
}
} // namespace
int update_pads() {
    if (original::Pads& all = original::pads(); all.closes_log) {
        all.closes_log = 0;
        zge::close_input_record();
    }
    return update_devices();
}
int update_devices() {
    uint32_t added, removed, added_later, removed_later;
    look_for_changes(0, &added, &removed);
    look_for_changes(1, &added_later, &removed_later);      // never anything: the first call has just noted all
    zge::Pool* const all = original::pad_devices().all.get();
    for (zge::Link* l = all ? all->used.last.get() : nullptr; l; l = l->previous.get()) {
        auto* const d = element_of<PadDevice>(l);
        PlayerPad* const p = d->owner.get();
        const uint32_t before = p->held;
        p->held = 0;
        forget_values(p);
        if (d->handle > 1) continue;
        uint32_t held = 0;
        if (added) look_for_pad(d, added);
        if (d->handle) {
            fade_vibration(d);
            Packet packet{};
            if (original::any_device_is_lost()) look_for_devices();
            else read_pad(d->handle, &packet);
            change_packet(packet);
            d->buttons = packet.buttons;
            std::ranges::copy(packet.triggers, d->triggers);
            std::ranges::copy(packet.sticks, d->sticks);
            change_turn(d);
            const sidecar::WindowState& w = original::window_state();
            if (w.accept_presses_start && d->triggers[1]) d->buttons |= Packet::Start;
            if (w.accept_presses_fourth && d->triggers[1]) d->triggers[3] = d->triggers[1];
            held = tell_player(d);
            const uint32_t changed = added_later | removed_later;
            if (changed & d->bit) held |= PlayerPad::Changed;
            if (changed & d->bit << 16) held |= PlayerPad::Changed2;
        }
        p->changed = before ^ held;
        p->released = p->changed & before;
        p->held = held;
    }
    return 1;
}
} // namespace xmn::menus::input
