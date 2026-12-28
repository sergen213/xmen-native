#include "world/sound_slot.h"
#include "world/turret.h"
#include "world/geometry.h"
#include "world/original.h"
#include "zge/bodies.h"
#include "zge/graphic_object.h"
#include "zge/math.h"
#include "zge/text.h"

namespace xmn::world {
using zge::name_hash;
namespace {
namespace old = original;
constexpr uint32_t kFirstPoint = 0xe25a661, kHead = 0x466769c, kMuzzle = 0x52aff05, kHeroReturns = 0x7282044;
constexpr uint32_t kTurningSound = 0x7c, kStartsEnabled = 0x170, kUsesTuning = 0x171;
enum Number : uint32_t { Speed = 0, PitchSpeed = 4, MostYaw = 8, LeastYaw = 0xc, MostPitch = 0x10, LeastPitch = 0x14, Rate = 0x18, ShootingTime = 0x1c, RestingTime = 0x20, WaitingTime = 0x24 };
x87 number(const Turret* t, addr properties, Number n) {
    return t->uses_tuning ? x87(old::turret_number(n / 4)) : x87(zge::number_property(properties, 5, n));
}
addr properties(Turret* t) { return guest::to_guest(t->entity()->unknown_11()); }
int32_t steps(x87 degrees) { return int32_t(float(degrees * kStepsPerDegree)); }
void set_tables(Turret* t) {
    t->table = old::kTurretTable;
    t->damage_interface = old::kTurretDamageTable;
    t->watcher = old::kTurretWatcherTable;
    t->blip.table = old::kTurretBlipTable;
}
zge::GraphicObject* part(Turret* t, uint32_t name) {
    port::Temporary<PartSearch> search;
    *search = {0, name};
    old::visit_tree(t->entity()->object(), old::kIsTurretPart, &*search);
    return guest::ptr<zge::GraphicObject>(search->found);
}
template <class T> void construct_slots(T& voice) {
    xmn::world::VoiceSlot::construct(guest::ptr<world::VoiceSlot>(guest::to_guest(&voice.first)));
    xmn::world::VoiceSlot::construct(guest::ptr<world::VoiceSlot>(guest::to_guest(&voice.second)));
}
template <class T> void destruct_slots(T& voice) {
    xmn::world::VoiceSlot::destruct(guest::ptr<world::VoiceSlot>(guest::to_guest(&voice.second)));
    xmn::world::VoiceSlot::destruct(guest::ptr<world::VoiceSlot>(guest::to_guest(&voice.first)));
}
void construct_voice(TurretAttack::Voice& v) {
    construct_slots(v);
    v.flags &= 0xfe;
    v.since = -1;
    v.plays &= 0xfe;
}
void start_sound(void* voice, addr sound, uint32_t on, const Vec* where, uint32_t even_if_same = 0) {
    old::start_sound(voice, sound, on, where, 0, even_if_same, 1, 0, 0, 0, 0, 1, 0);
}
template <class... A> void tell(Turret* t, TurretAttack::Slot slot, A... args) { port::virtual_call<void>(t->attack.get(), slot, args...); }
const Vec& place_of(const Ptr<zge::GraphicObject>& object) { return guest::ref<Vec>(object.value + 0x90); }

void update_turning_sound(Turret* t, float speed) {
    const addr sounds = t->sounds;
    auto& voice = t->turn_voice;
    start_sound(&voice, sounds + kTurningSound, speed > 0.00100000005f, t->call<const Vec*>(Turret::Place));
    const addr now = t->sounds;
    const Vec* const where = t->call<const Vec*>(Turret::Place);
    if (voice.flags & 1) {
        if (voice.first.flags & 1) old::move_speech(guest::to_guest(&voice.first), where, 0, int(now + kTurningSound + 4));
        if (voice.second.flags & 1) old::move_speech(guest::to_guest(&voice.second), where, 0, int(now + kTurningSound + 0xc));
    } else {
        xmn::world::VoiceSlot::stop(guest::ptr<world::VoiceSlot>(guest::to_guest(&voice.first)));
        xmn::world::VoiceSlot::stop(guest::ptr<world::VoiceSlot>(guest::to_guest(&voice.second)));
    }
}
void aim(Turret* t, addr from, float dt) {
    constexpr float kFullTurn = 360;
    Local<TurnOrder> order;
    order->dt = dt;
    order->object = t->foot;
    order->tolerance = 0.5f;
    order->speed = number(t, from, Speed);
    order->turret = to_ptr(t);
    Turret::aim_point(t, &order->to);
    const Vec& eye = place_of(t->muzzle);
    order->from.x = eye.x, order->from.y = eye.y, order->from.z = eye.z;
    if (t->sounds) update_turning_sound(t, order->speed);

    const bool at_points = t->aims == Turret::Aims::AtPoints;
    order->angle = t->yaw;
    order->most = at_points ? kFullTurn : float(number(t, from, MostYaw));
    order->least = number(t, from, LeastYaw);
    const int turned = port::virtual_call<int>(old::yaw_handler(), RotationMotionHandler::Turn, &*order);
    t->yaw = order->angle;

    order->object = t->head;
    order->angle = t->pitch;
    order->most = t->aims == Turret::Aims::AtPoints ? kFullTurn : float(number(t, from, MostPitch));
    order->least = number(t, from, LeastPitch);
    order->speed = number(t, from, PitchSpeed);
    const int raised = port::virtual_call<int>(old::pitch_handler(), RotationMotionHandler::Turn, &*order);
    if (turned && raised) Turret::next_point(t);
    t->pitch = order->angle;
}
void fight(Turret* t, addr from, float dt) {
    const auto change = [&](Turret::State state, TurretAttack::Slot slot) {
        t->time = 0;
        t->state = state;
        tell(t, slot);
    };
    switch (t->state) {
    case Turret::Waits:
        start_own_sound(&t->sound, 1, voice_place(t, t->voice_bone), nullptr, 0, 1, 0, 1);
        if (Turret::waiting_time(t, from) < t->time) change(Turret::Shoots, TurretAttack::Begin);
        break;
    case Turret::Rests:
        if (Turret::resting_time(t, from) < t->time) change(Turret::Shoots, TurretAttack::Begin);
        break;
    case Turret::Shoots:
        if (Turret::resting_time(t, from) > 0 && Turret::shooting_time(t, from) < t->time) change(Turret::Rests, TurretAttack::End);
        else tell(t, TurretAttack::Update, dt);
        break;
    default: break;
    }
}
void fall_silent(Turret* t) {
    if (t->attack->runs) tell(t, TurretAttack::End);
    const Vec* const where = voice_place(t, t->voice_bone);
    const int broken = port::virtual_call<int>(&t->damage_interface, 5);
    if (t->sound.sound) start_sound(&t->sound, t->sound.sound, !broken, where);
    if (t->sounds) {
        const addr sounds = t->sounds;
        start_sound(&t->turn_voice, sounds + kTurningSound, 0, voice_place(t, t->voice_bone));
    }
}
// Far away in the direction in which it looks at one of its limits.
void find_end(Turret* t, addr from, Vec* to, const Vec* start, Number first, Number second) {
    old::rotate_about_y(to, start, steps(number(t, from, first)));
    old::rotate_about_y(to, start, steps(number(t, from, second)));
    for (uint32_t i = 0; i < 3; ++i) (*to)[i] = (*to)[i] * x87(10);
    Vec eye = place_of(t->muzzle);
    for (uint32_t i = 0; i < 3; ++i) (*to)[i] = (*to)[i] + x87(eye[i]);
}
}
int is_turret_part(zge::GraphicObject* object, PartSearch* search) {
    if (guest::ref<uint32_t>(guest::ref<addr>(guest::to_guest(object) + 0xc) + 0x58) != search->name) return 1;
    search->found = guest::to_guest(object);
    return 0;
}

Turret* Turret::construct(Turret* t, const char* name, const void* source) {
    TargetableDestructible::construct(t, name, source);
    t->sounds = 0;
    set_tables(t);
    construct_voice(t->unused_voice);
    construct_slots(t->turn_voice);
    t->turn_voice.flags &= 0xfe;
    t->time = 0;
    t->enabled = 0;
    t->state = Waits;
    t->attack_kind = UnknownKind;
    t->distances = {};
    t->foot = to_ptr(part(t, name_hash(0, "Base")));
    t->head = to_ptr(part(t, kHead));
    t->muzzle = to_ptr(part(t, kMuzzle));
    t->yaw = t->pitch = 0;
    switch (kind(t)) {                                     // another one has no attack at all, and `attack` stays unset
    case 0: case 1:
        t->attack = {old::allocate(sizeof(TurretAttack))};
        if (t->attack) TurretAttack::construct_projectile(t->attack.get(), t);
        break;
    case Laser:
        t->attack = {old::allocate(0xd0)};
        if (t->attack) old::construct_laser_attack(t->attack.get(), t);
        break;
    default: break;
    }
    const addr from = properties(t);
    t->aims = Aims(zge::flag_property(from, 2, 0x2c));
    t->columns = zge::whole_property(properties(t), 4, 0x34);
    t->rows = zge::whole_property(properties(t), 4, 0x38);
    t->range = zge::number_property(from, 5, 0x28);
    t->uses_tuning = zge::has_property(from, 1, kUsesTuning);
    const uint32_t on = zge::has_property(from, 1, kStartsEnabled);
    TargetableDestructible::message(t, on ? name_hash(0, "Enable") : name_hash(0, "Disable"), nullptr);
    enable(t, on);
    t->right_end.x = t->right_end.y = 0;
    t->right_end.z = 1;
    find_end(t, from, &t->right_end, &t->right_end, MostPitch, MostYaw);
    t->left_end.x = t->left_end.y = 0;
    t->left_end.z = 1;
    find_end(t, from, &t->left_end, &t->right_end, LeastYaw, LeastPitch); // from the other end, not from the direction above
    t->forward = 1;
    return t;
}
Turret* Turret::create(const char* name, const void* source) {
    Turret* const t = guest::ptr<Turret>(old::allocate(sizeof(Turret)));
    return t ? construct(t, name, source) : nullptr;
}
void Turret::destruct(Turret* t) {
    set_tables(t);
    if (TurretAttack* const a = t->attack.get()) {
        destruct_slots(a->voice);
        zge::operator_delete(a);
        t->attack = {};
    }
    if (t->distances) zge::operator_delete(t->distances.get());
    destruct_slots(t->turn_voice);
    destruct_slots(t->unused_voice);
    TargetableDestructible::destruct(t);
}
Turret* Turret::destroy(Turret* t, uint32_t with_memory) {
    destruct(t);
    if (with_memory & 1) zge::operator_delete(t);
    return t;
}
uint32_t Turret::type(Turret*) { return old::turret_type(); }
void Turret::step(Turret* t, float dt) {
    Destructible::step(t, dt);
    if (port::virtual_call<int>(&t->damage_interface, 5)) fall_silent(t);
    else if (t->enabled) {
        t->time = dt + x87(t->time);
        const addr from = t->call<addr>(11);
        aim(t, from, dt);
        fight(t, from, dt);
        return;
    }
    if (kind(t) == Laser) old::ignore_all(old::named_objects(), t);
}
int Turret::message(Turret* t, uint32_t name, void* data) {
    switch (name) {
    case 0: t->call<void>(Step, *static_cast<const float*>(data)); return 1;
    case 1: prepare(t); return 1;
    case name_hash(0, "Enable"): enable(t, 1); return 1;
    case name_hash(0, "Disable"):
        if (!t->enabled) return 1;
        t->enabled = 0;
        TargetableDestructible::message(t, name, nullptr);
        if (!t->attack) return 1;
        if (t->enabled) t->state = Waits;                  // the message may have switched it on again
        else tell(t, TurretAttack::End);
        return 1;
    case kHeroReturns: {
        TargetableDestructible::message(t, name, data);
        t->time = 0;
        const uint32_t on = zge::has_property(t->call<addr>(11), 1, kStartsEnabled);
        TargetableDestructible::message(t, on ? name_hash(0, "Enable") : name_hash(0, "Disable"), nullptr);
        enable(t, on);
        t->state = Waits;
        return 1;
    }
    default: return TargetableDestructible::message(t, name, data);
    }
}
void Turret::prepare(Turret* t) {
    t->first_matrix = guest::ref<Matrix>(t->head.value + 0x20);
    kind(t);
    // Left out: for lasers the original measured here how far away the walls are, in all directions (0x54d220, 0x54ecc0). No level has one.
    t->point_name = kFirstPoint;
    t->point = old::find_child(t->call<addr>(6), kFirstPoint);
}
uint32_t Turret::kind(Turret* t) {
    if (t->attack_kind == UnknownKind) t->attack_kind = zge::flag_property(t->call<addr>(11), 2, 0x2d);
    return t->attack_kind;
}
void Turret::next_point(Turret* t) {
    if (t->aims == Aims::AtHero) return;
    if (t->aims != Aims::AtPoints) {
        t->aims = t->forward ? Aims::Left : Aims::Right;
        t->forward = !t->forward;
        return;
    }
    const uint32_t before = t->point_name;
    const auto go_to = [&](uint32_t name) {
        t->point_name = name;
        t->point = old::find_child(t->call<addr>(6), name);
        return t->point != 0;
    };
    const int32_t way = t->forward ? 1 : -1;
    if (!go_to(before + way)) {                            // the last one: back again
        const bool found = go_to(before - way);
        t->forward = way < 0;
        if (!found) t->point_name = before, t->point = old::find_child(t->call<addr>(6), before);
    }
}
void Turret::enable(Turret* t, uint32_t on) {
    if (t->enabled == on) return;
    t->enabled = on;
    if (on && kind(t) == Laser) old::listen_for_all(old::named_objects(), t);
    TargetableDestructible::message(t, on ? name_hash(0, "Enable") : name_hash(0, "Disable"), nullptr);
    if (!t->attack) return;
    if (t->enabled) t->state = Waits;
    else tell(t, TurretAttack::End);
}
x87 Turret::rate(const Turret* t, addr from) { return number(t, from, Rate); }
x87 Turret::shooting_time(const Turret* t, addr from) { return number(t, from, ShootingTime); }
x87 Turret::resting_time(const Turret* t, addr from) { return number(t, from, RestingTime); }
x87 Turret::waiting_time(const Turret* t, addr from) { return number(t, from, WaitingTime); }
void Turret::aim_point(Turret* t, Vec* to) {
    if (t->aims == Aims::AtHero) {
        port::virtual_call<void>(guest::ptr(guest::to_guest(old::player_character(0)) + 0x44), 3, to);
        return;
    }
    if (t->aims != Aims::AtPoints) {
        const Vec& end = t->forward ? t->right_end : t->left_end;
        to->x = end.x, to->y = end.y, to->z = end.z;
        return;
    }
    if (!t->point) {
        t->point = old::find_child(t->call<addr>(6), kFirstPoint);
        if (!t->point) {
            to->x = 0, to->y = -100, to->z = 0;
            return;
        }
        t->point_name = kFirstPoint;
    }
    const Vec& there = old::matrix_of_child(t->point)->position;
    to->x = there.x, to->y = there.y, to->z = there.z;
}

// ---- what it shoots with
namespace {
void change_sound(TurretAttack* a, uint32_t on) {
    const addr sounds = a->owner->sounds;
    if (!sounds) return;
    auto& voice = a->voice;
    const Vec* const where = voice_place(a->owner.get(), a->owner->voice_bone);
    if (std::bit_cast<uint32_t>(voice.since) != std::bit_cast<uint32_t>(-1.0f) && voice.since < guest::ref<float>(sounds + 0x34)) return;
    if (!on && !(voice.plays & 1)) return;
    start_sound(&voice, sounds, on, where, 1);
    voice.plays = uint8_t((voice.plays & 0xfe) | on);
    voice.since = 0;
}
}
void TurretAttack::begin(TurretAttack* a) { change_sound(a, 1); }
void TurretAttack::end(TurretAttack* a) { change_sound(a, 0); }
TurretAttack* TurretAttack::construct_projectile(TurretAttack* a, Turret* owner) {
    constexpr uint32_t kOfTurrets = 3;
    a->table = old::kTurretAttackTable;
    a->owner = to_ptr(owner);
    a->time = 0;
    a->runs = 0;
    construct_voice(a->voice);
    a->table = old::kProjectileTurretAttackTable;
    Turret::kind(owner);
    a->projectile = kOfTurrets;
    old::find_projectile(kOfTurrets);
    return a;
}
void TurretAttack::shoot(TurretAttack* a) {
    Turret* const owner = a->owner.get();
    const Matrix& muzzle = guest::ref<Matrix>(owner->muzzle.value + 0x60);
    Local<Vec> from, rotation;
    Local<Matrix> axes;
    *axes = muzzle;
    from->x = muzzle.position.x, from->y = muzzle.position.y, from->z = muzzle.position.z;
    old::rotation_of(&*rotation, &*axes);
    old::throw_projectile(a->projectile, &*from, &*rotation, 0, reinterpret_cast<AIEntity*>(owner), nullptr, std::bit_cast<uint32_t>(1.0f), owner->sounds ? int(owner->sounds + 0x38) : 0);
    a->time = 0;
    begin(a);
}
void TurretAttack::update_projectile(TurretAttack* a, float dt) {
    Turret* const owner = a->owner.get();
    a->time = dt + x87(a->time);
    if (Turret::rate(owner, owner->call<addr>(11)) * a->time > 1) port::virtual_call<void>(a, Begin);
    const addr sounds = a->owner->sounds;
    if (!sounds) return;
    const Vec* const where = voice_place(a->owner.get(), a->owner->voice_bone);
    if (a->voice.plays & 1) update_sound(&a->voice, sounds, dt, where, 0);
    a->voice.since = dt + x87(a->voice.since);
}

// ---- how its parts turn
int RotationMotionHandler::turn(RotationMotionHandler* h, TurnOrder* o) {
    const float step = o->speed * x87(o->dt);
    const auto turn_by = [&](float degrees) { port::virtual_call<void>(h, TurnBy, o->object.get(), degrees); };
    float left, by;
    switch (o->turret->aims) {
    case Turret::Aims::AtHero: case Turret::Aims::AtPoints: {
        const float x = o->to.x - x87(o->from.x), y = o->to.y - x87(o->from.y), z = o->to.z - x87(o->from.z);
        const Matrix& m = *old::inverse_of_object(o->object.get());
        Local<Vec> there;
        there->x = m.forward.x * x87(z) + m.up.x * x87(y) + m.right.x * x87(x);
        there->y = m.forward.y * x87(z) + m.up.y * x87(y) + m.right.y * x87(x);
        there->z = m.forward.z * x87(z) + m.up.z * x87(y) + m.right.z * x87(x);
        left = port::virtual_call<x87>(h, AngleTo, &*there);
        by = absolute(left) > step ? left < 0 ? -step : step : left;
        if (absolute(float(by + x87(o->angle))) > o->most) {
            const x87 room = o->most - absolute(o->angle);
            by = o->angle > 0 ? room : -room;
        }
        break;
    }
    case Turret::Aims::Right:
        left = o->most - x87(o->angle);
        by = left > step ? step : left;
        break;
    case Turret::Aims::Left:
        left = o->least - x87(o->angle);
        by = left < -step ? -step : left;
        break;
    default: return 0;
    }
    turn_by(by);
    o->angle = by + x87(o->angle);
    return absolute(left) < o->tolerance;
}
x87 RotationMotionHandler::yaw_to(RotationMotionHandler*, const Vec* place) { return degrees_between(place->x, place->z); }
x87 RotationMotionHandler::pitch_to(RotationMotionHandler*, const Vec* place) { return degrees_between(place->z, place->y) - 90; }
void RotationMotionHandler::yaw_by(RotationMotionHandler*, void* object, float degrees) {
    port::Temporary<zge::Matrix> m;
    *m = guest::ref<zge::Matrix>(guest::to_guest(object) + 0x20);
    zge::turn_axes_y(&*m, &*m, int16_t(steps(degrees)));
    zge::set_matrix(static_cast<zge::GraphicObject*>(object), &*m);
}
void RotationMotionHandler::pitch_by(RotationMotionHandler*, void* object, float degrees) {
    port::Temporary<zge::Matrix> m;
    *m = guest::ref<zge::Matrix>(guest::to_guest(object) + 0x20);
    zge::turn_axes_x(&*m, &*m, int16_t(steps(degrees)));
    zge::set_matrix(static_cast<zge::GraphicObject*>(object), &*m);
}
} // namespace xmn::world
