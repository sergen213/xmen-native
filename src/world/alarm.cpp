#include "world/movement.h"
#include "world/sound_events.h"
#include "zge/graphic_object.h"
#include "world/level_things.h"
#include "world/movement_tools.h"
#include "world/original.h"
#include "world/places.h"
#include "zge/original.h"
#include "zge/text.h"

namespace xmn::world {
using zge::name_hash;
namespace {
namespace old = original;
void tell_sensors(uint32_t message) { old::send_to_class(old::named_objects(), name_hash(0, "Sensor"), message, nullptr); }
void play_of_level(uint32_t at) {                          // effects of the "Globals" of the level
    const uint32_t name = zge::whole_property(port::virtual_call<addr>(old::globals_of_level(), 11), 4, at);
    if (name) start_effect_on(name, 1, 0);
}
constexpr uint32_t kEnable = name_hash(0, "Enable"), kDisable = name_hash(0, "Disable");
}
Alarm* Alarm::create(const char*, const void* source) {
    Alarm* const a = guest::ptr<Alarm>(old::allocate(sizeof(Alarm)));
    old::construct_entity(a, text::kAlarm, source);
    a->table = old::kAlarmTable;
    a->state = Calm;
    old::the_alarm() = to_ptr(a);
    return a;
}
void delete_alarm(Alarm* a) {
    if (a) port::virtual_call<void>(a, 7, 1);
    old::the_alarm() = {};
}
void ring_alarm() {
    Alarm* const a = old::the_alarm().get();
    if (!a || a->state != Alarm::Calm) return;
    a->state = Alarm::Rings;
    play_of_level(0x80);
    tell_sensors(kDisable);
    set_alarm(ai_places(), 1);
}
void break_alarm() {
    Alarm* const a = old::the_alarm().get();
    if (!a || (a->state != Alarm::Calm && a->state != Alarm::Rings)) return;
    play_of_level(0x84);
    a->state = a->state == Alarm::Calm ? Alarm::Broken : Alarm::Ended;
    tell_sensors(kDisable);
    set_alarm(ai_places(), 0);
}
void reset_alarm() {
    Alarm* const a = old::the_alarm().get();
    if (!a || a->state == Alarm::Calm) return;
    if (a->state == Alarm::Rings) break_alarm();
    play_of_level(0x88);
    a->state = Alarm::Calm;
    tell_sensors(kEnable);
}
int Alarm::message(Alarm*, uint32_t name, void*) {
    switch (name) {
    case name_hash(0, "RESET"):
    case kEnable: reset_alarm(); return 1;
    case name_hash(0, "Activate"): ring_alarm(); return 1;
    case kDisable: break_alarm(); return 1;
    default: return 0;
    }
}

// ---- sensors
namespace {
float setting(Sensor* s, uint32_t at) { return zge::number_property(s->call<addr>(11), 5, at); }
}
Sensor* Sensor::construct(Sensor* s, const char* name, const void* source) {
    construct_anim_object(s, name, source);
    s->table = old::kSensorTable;
    Local<Matrix> axes;
    s->entity()->matrix(moves::engine(&*axes));
    moves::put(s->first_direction, axes->forward);
    s->yaw = s->pitch = 0;
    s->is_on = 0;
    s->effect = 0;
    xmn::world::give_sounds_of_figure(reinterpret_cast<world::Entity*>(s), 0);
    turn_on(s, zge::has_property(guest::to_guest(s->entity()->unknown_11()), 1, 0xa) ? 1 : 0);
    s->swings_back = zge::has_property(guest::to_guest(s->entity()->unknown_11()), 1, 0xb) ? 1 : 0;
    return s;
}
Sensor* Sensor::create(const char* name, const void* source) { return construct(guest::ptr<Sensor>(old::allocate(sizeof(Sensor))), name, source); }
Sensor* Sensor::destroy(Sensor* s, uint32_t with_memory) {
    s->table = old::kSensorTable;
    if (s->effect) old::release_object(s->effect), s->effect = 0;
    destruct_anim_object(s);
    if (with_memory & 1) zge::operator_delete(s);
    return s;
}
void Sensor::swing(Sensor* s, float dt) {
    float yaw = 0, pitch = 0;
    if (s->swings_back <= 1) {
        const bool back = s->swings_back;
        const float sign = back ? -1 : 1;
        const float yaw_step = sign * (x87(setting(s, 4)) * dt), pitch_step = sign * (x87(setting(s, 8)) * dt);
        const float yaw_left = setting(s, back ? 0x18 : 0x14) - x87(s->yaw);
        const x87 pitch_left = setting(s, back ? 0x10 : 0xc) - x87(s->pitch);
        yaw = (back ? yaw_left > yaw_step : yaw_left < yaw_step) ? yaw_left : yaw_step;
        pitch = (back ? pitch_left > pitch_step : pitch_left < pitch_step) ? float(pitch_left) : pitch_step;
    }
    const auto steps = [](float degrees) { return int16_t(int32_t(float(degrees * x87(kStepsPerDegree)))); };
    Local<zge::Matrix> axes;
    *axes = s->entity()->object()->matrix;
    zge::turn_axes_x(&*axes, &*axes, steps(pitch));
    zge::turn_axes_y(&*axes, &*axes, steps(yaw));
    zge::set_matrix(s->entity()->object(), &*axes);
    if (zge::has_property(s->call<addr>(11), 1, 0xc)) return;
    s->yaw = yaw + x87(s->yaw);
    s->pitch = pitch + x87(s->pitch);
    if (yaw == 0 && pitch == 0) s->swings_back = !s->swings_back;
}
void Sensor::turn_on(Sensor* s, uint32_t on) {
    if (on == s->is_on) return;
    s->is_on = on;
    const Vec* const here = s->call<const Vec*>(13);
    if (s->sound.sound) old::start_sound(&s->sound, s->sound.sound, on != 0, here, 0, 1, 1, 0, 0, 0, 0, 1, 0);
    if (!on) {
        if (s->effect) old::release_object(s->effect), s->effect = 0;
        const uint32_t name = zge::whole_property(s->call<addr>(11), 4, 0x30);
        if (name) start_effect_on(name, 1, s->model());
        return;
    }
    if (!s->effect) {
        const addr definition = old::find_effect(zge::whole_property(s->call<addr>(11), 4, 0x2c));
        if (!definition) return;
        const addr memory = old::effect_memory(0xb0);
        s->effect = memory ? old::construct_effect(memory, definition, 1) : 0;
    }
    guest::ref<addr>(s->effect + 0x94) = s->model();
    guest::ref<uint32_t>(s->effect + 0x3c) = 1;
    guest::ref<uint32_t>(s->effect + 0x4c) = 1;
    port::virtual_call<void>(guest::ptr(s->effect), 3, 0);
}
int Sensor::look(Sensor* s) {
    void* const hero = old::player_character(0);
    const Vec* here = s->call<const Vec*>(13);
    if (s->sound.sound) update_sound(&s->sound, s->sound.sound, 0, here, 0);
    if (xmn::world::is_teleporting(static_cast<world::MovingHero*>(hero))) return 0;
    const Vec* const place = port::virtual_call<const Vec*>(hero, 13); // without places the original reads unset memory
    const Vec there = place ? *place : Vec{};
    here = s->call<const Vec*>(13);
    const Vec from = here ? *here : Vec{};
    const float x = there.x - x87(from.x), y = there.y - x87(from.y), z = there.z - x87(from.z);
    const float squared = y * x87(y) + x * x87(x) + z * x87(z);
    const float most = setting(s, 0x1c);
    const x87 least = setting(s, 0x20);
    if (!(most * x87(most) > squared) || !(squared > least * least)) return 0;
    const Matrix& m = *old::inverse_of_object(s->entity()->object());
    const float side = y * x87(m.up.x) + z * x87(m.forward.x) + x * x87(m.right.x);
    const float down = x * x87(m.right.y) + y * x87(m.up.y) + z * x87(m.forward.y);
    const float ahead = y * x87(m.up.z) + x * x87(m.right.z) + z * x87(m.forward.z);
    const auto degrees = [](x87 a, x87 b) { return int16_t(int32_t(float(zge::arc_tangent(a, b) * kStepsPerRadian))) * x87(kDegreesPerStep); };
    const float yaw = absolute(float(degrees(side, ahead)));
    const float pitch = absolute(float(degrees(ahead, down) - 90));
    const float most_yaw = setting(s, 0x28);
    const x87 most_pitch = setting(s, 0x24);
    if (!(yaw < most_yaw) || !(pitch < most_pitch)) return 0;
    ring_alarm();
    return 1;
}
int Sensor::message(Sensor* s, uint32_t name, void* data) {
    switch (name) {
    case 0:
        if (s->is_on) swing(s, *static_cast<const float*>(data)), look(s);
        return 1;
    case kEnable: turn_on(s, 1); return 1;
    case kDisable: turn_on(s, 0); return 1;
    default: return object_message(s, name, data);
    }
}
} // namespace xmn::world
