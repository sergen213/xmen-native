#include "world/seeker.h"
#include "world/aiming.h"
#include "world/original.h"
#include "world/rays.h"
#include "world/weapons_ray.h"
#include "zge/math.h"

namespace xmn::world {
using zge::name_hash;
namespace {
namespace old = original;
constexpr uint32_t kEngineSound = 0x8a4, kBlinkSound = 0x8d0; // of the definition
void enter(Seeker* s, uint32_t level, uint32_t to, uint32_t below = 0) { port::virtual_call<void>(s, Seeker::Change, level, to, below, 0, 0, 0, 0); }
void play(Seeker* s, uint32_t director) { s->mobile->call<void>(Mobile::PlayDirector, director, 0); }
bool is_dead(Seeker* s) { return port::virtual_call<int>(&s->mobile->damage_interface, 5) != 0; }
MobileDefinition* definition(Seeker* s) { return s->mobile->call<MobileDefinition*>(Mobile::Definition); }
const Vec* voice(Seeker* s) { return voice_place(s->mobile.get(), s->mobile->voice_bone); }
int velocity(Seeker* s) { return int(guest::to_guest(&s->mobile->velocity)); }
void place_of_hero(Seeker* s, Vec* to) { port::virtual_call<void>(guest::ptr(s->hero + 0x44), 3, to); }
void place_of_mobile(Seeker* s, Vec* to) { s->mobile->call<void>(Mobile::PlaceOf, to); }
x87 squared(const Vec& a, const Vec& b) {
    const x87 x = a.x - x87(b.x), y = a.y - x87(b.y), z = a.z - x87(b.z);
    return z * z + y * y + x * x;
}
// Its second level: 1 while the mobile cannot move.
void follow_freezing(Seeker* s, bool tell_mobile) {
    const uint32_t held = s->states[1];
    if (held > 1) return;
    const bool now = port::virtual_call<int>(&s->mobile->damage_interface, 11) != 0;
    if (now == (held == 1)) return;
    if (tell_mobile) port::virtual_call<void>(s, Seeker::GoAhead, uint32_t(now));
    enter(s, 1, now);
}
void start_engine_sound(Seeker* s, uint32_t on) {
    const Vec* const where = voice(s);
    const addr sound = definition(s)->sound(kEngineSound);
    old::start_sound(s->mobile->engine_sound, sound, on, where, velocity(s), 0, 1, 0, 0, 0, 0, 1, 0);
}
void end_blink_sound(Seeker* s) {
    const Vec* const where = voice(s);
    const addr sound = definition(s)->sound(kBlinkSound);
    old::end_flying_sound(s->mobile->flying_sound, sound, where, velocity(s), 0, 1, 0);
}
}
Seeker* Seeker::construct(Seeker* s, Mobile* m) {
    StateMachine::construct(s, m ? reinterpret_cast<StateMachine*>(&m->task) : nullptr);
    s->table = old::kSeekerTable;
    s->mobile = to_ptr(m);
    s->arming_time = 0;
    s->activation_range = 100;
    s->activation_time = s->detonation_range = s->detonation_delay = s->burning_time = 0;
    s->explodes_by_touch = s->checks_sight = 0;
    s->at_path_end = name_hash(0, "STOP");
    s->is_active = 1;
    const MobileDefinition* const d = definition(s);
    for (int32_t i = 0; i < int32_t(d->datum_count); ++i) {
        const MobileDefinition::Datum& datum = d->data[i];
        const float number = std::bit_cast<float>(datum.value);
        switch (datum.name) {
        case name_hash(0, "ArmingTimer"): s->arming_time = number; break;
        case name_hash(0, "AtPathEnd"): s->at_path_end = datum.value; break;
        case name_hash(0, "DetonationDelay"): s->detonation_delay = number; break;
        case name_hash(0, "DetonationRange"): s->detonation_range = x87(number) * number; break;
        case name_hash(0, "DetonationTimer"): s->burning_time = number; break;
        case name_hash(0, "CheckLOS"): s->checks_sight = datum.value; break;
        case name_hash(0, "ActivationTimer"): s->activation_time = number; break;
        case name_hash(0, "ActivationRange"): s->activation_range = x87(number) * number; break;
        default: break;
        }
    }
    StateMachine::change(s, 0, 0, 0, 0, 0, 0, 0);
    return s;
}
Seeker* Seeker::create(Mobile* m) {
    Seeker* const s = guest::ptr<Seeker>(old::allocate(sizeof(Seeker)));
    return s ? construct(s, m) : nullptr;
}
Seeker* Seeker::destroy(Seeker* s, uint32_t with_memory) {
    s->table = old::kSeekerTable;
    StateMachine::destruct(s);
    if (with_memory & 1) zge::operator_delete(s);
    return s;
}
int Seeker::update_state(Seeker* s, float) {
    enum : int { Stays = 1, Unhandled = 2 };
    switch (s->states[0]) {
    case Begins:
        if (s->states[1] == 0) MobileBehavior::next(reinterpret_cast<MobileBehavior*>(s), 1);
        else if (s->states[1] == 1) {
            port::virtual_call<void>(s, Begin);
            enter(s, 0, Arms);
            return Stays;
        }
        return Unhandled;
    case Arms:
        follow_freezing(s, false);
        if (s->times[0] < s->arming_time) return Unhandled;
        if (definition(s)->explosion.on_collision) s->explodes_by_touch = 1;
        play(s, name_hash(0, "Armed"));
        enter(s, 0, Waits, s->states[1]);
        return Unhandled;
    case Waits:
        follow_freezing(s, false);
        if (port::virtual_call<int>(s, SeesHero)) {
            play(s, name_hash(0, "TargetLock"));
            enter(s, 0, Wakes, s->states[1]);
        }
        return Stays;
    case Wakes:
        follow_freezing(s, false);
        if (s->times[0] < s->activation_time) return Stays;
        port::virtual_call<void>(s, Activate);
        enter(s, 0, Chases, s->states[1]);
        if (!is_dead(s)) start_engine_sound(s, 1);
        return Stays;
    case Chases:
        port::virtual_call<void>(s, Chase);
        follow_freezing(s, true);
        if (port::virtual_call<int>(s, IsNear)) enter(s, 0, Blinks, s->states[1]);
        return Stays;
    case Blinks:
        port::virtual_call<void>(s, Chase);
        follow_freezing(s, true);
        if (!port::virtual_call<int>(s, IsNear)) enter(s, 0, Chases, s->states[1]);
        if (s->times[0] < s->detonation_delay) return Stays;
        port::virtual_call<void>(s, Brake);
        play(s, 0x2b4e449);
        if (!is_dead(s)) {
            start_engine_sound(s, 0);
            const Vec* const where = voice(s);
            const addr sound = definition(s)->sound(kBlinkSound);
            old::start_flying_sound(s->mobile->flying_sound, sound, where, velocity(s));
        }
        enter(s, 0, Burns, s->states[1]);
        return Stays;
    case Burns:
        follow_freezing(s, true);
        if (s->burning_time != 0 && !is_dead(s)) {
            const float time = s->times[0];
            const addr sound = definition(s)->sound(kBlinkSound);
            set_sound_strength(reinterpret_cast<FlyingSound*>(s->mobile->flying_sound), sound, float(time / x87(s->burning_time)));
        }
        if (s->times[0] < s->burning_time) return Stays;
        s->explodes_by_touch = 0;
        enter(s, 0, Dies);
        if (!is_dead(s)) {
            start_own_sound(&s->mobile->sound, 0, voice(s), guest::ptr<Vec>(velocity(s)), 0, 1, 0, 1);
            end_blink_sound(s);
        }
        return Stays;
    default: return Unhandled;
    }
}
int Seeker::message(Seeker* s, uint32_t name, void* data) {
    constexpr uint32_t kStops = 0x49bd23e, kStarts = 0x49bd23f, kSetRange = 0x48d6, kPathEnds = 0x34dbee5, kHeroReturns = 0x7282044, kActivates = 0xfed94ae;
    switch (name) {
    case kStops: s->is_active = 0; return 1;
    case kActivates: s->is_active = 1; return 1;
    case kPathEnds: {
        uint32_t& what = *static_cast<uint32_t*>(data);
        if (!what) what = s->at_path_end;
        switch (what) {
        case name_hash(0, "STOP"): play(s, name_hash(0, "PatrolPathEnd")); return 1;
        case name_hash(0, "DESPAWN"): enter(s, 0, Vanishes); return 1;
        case name_hash(0, "detonate"): enter(s, 0, Dies); return 1;
        default: return 0;
        }
    }
    case kSetRange: {
        const float range = *static_cast<const float*>(data);
        s->activation_range = x87(range) * range;
        return 1;
    }
    case kStarts:
        if (s->states[0] != Chases) return 0;
        port::virtual_call<void>(s, Charge);
        return 1;
    case kHeroReturns:
        if (definition(s)->respawns) {
            port::virtual_call<void>(s, Begin);
            enter(s, 0, Begins);
        }
        return 0;
    default: return 0;
    }
}
// It touches a body that belongs to nobody. The original looks at its own side of the pair in both cases.
void Seeker::touches(Seeker* s, const void* news) {
    if (!s->explodes_by_touch || !definition(s)->explosion.on_collision) return;
    const auto* const pair = static_cast<const addr*>(news);
    const addr mine = guest::ref<addr>(s->mobile->proxy + 0x30) + 0x14;
    const addr place = pair[8] == mine ? pair[8] : pair[10] == mine ? pair[10] : 0;
    if (entity_of_place(place)) return;
    const auto& body = guest::ref<old::BodyPlace>(place);
    if (body.kind != old::BodyPlace::OfBody || !body.owner()) return;
    end_blink_sound(s);
    s->explodes_by_touch = 0;
    enter(s, 0, Dies);
}
void Seeker::begin(Seeker* s) {
    s->hero = guest::to_guest(old::player_character(0));
    s->mobile->call<uint32_t>(Mobile::SetUnknown53c, s->hero);
    Mobile::set_stays_level(s->mobile.get(), 1);
}
int Seeker::sees_hero(Seeker* s) {
    if (!s->is_active) return 0;
    Local<Vec> hero, here;
    place_of_hero(s, &*hero);
    place_of_mobile(s, &*here);
    if (squared(*here, *hero) - s->activation_range > 0) return 0;
    if (!s->checks_sight) return 1;
    CastRay ray;
    Vec& from = ray.ray().from;
    Vec& to = ray.ray().to;
    from.x = here->x, from.y = here->y, from.z = here->z;
    to.x = hero->x, to.y = hero->y, to.z = hero->z;
    ray.cast();
    return ray.count() > 0 && guest::to_guest(entity_of_place(ray.begin()->body)) == s->hero;
}
void Seeker::activate(Seeker* s) {
    constexpr uint32_t kSetMoves = 42;
    play(s, name_hash(0, "Activate"));
    port::virtual_call<void>(s, Chase);
    s->mobile->call<void>(kSetMoves, uint32_t(MobileDefinition::Navigator::Chases));
    port::virtual_call<void>(s, GoAhead, uint32_t(s->states[1] == 1));
}
void Seeker::go_ahead(Seeker* s, uint32_t on) { // INFERENCE: `on` lets it fall
    enum : uint32_t { SetAcceleration = 47, SetDrag = 49, SetFalls = 51 };
    s->mobile->call<void>(SetAcceleration, on ? 0.0f : 1000.0f);
    s->mobile->call<void>(SetDrag, on ? 0.25f : 0.0f);
    s->mobile->call<uint32_t>(SetFalls, on);
}
void Seeker::chase(Seeker* s) {
    constexpr uint32_t kSetSpeed = 45;
    Local<Vec> there;
    port::virtual_call<void>(guest::ptr(s->hero), 41, &*there);
    s->mobile->call<void>(Mobile::SetDestination, &*there);
    const float distance = s->mobile->call<x87>(Mobile::Distance);
    const MobileDefinition* const d = definition(s);
    float speed = 0;
    if (!(distance < 1)) {
        speed = d->navigator.chase_speed;
        if (!(distance > 10)) speed = (distance - x87(1)) * speed * 0.111111112f;
    }
    s->mobile->call<void>(kSetSpeed, speed);
}
int Seeker::is_near(Seeker* s) {
    Local<Vec> hero, here;
    place_of_hero(s, &*hero);
    place_of_mobile(s, &*here);
    return !(squared(*here, *hero) - s->detonation_range > 0);
}
void Seeker::brake(Seeker* s) { s->mobile->call<void>(42, uint32_t(MobileDefinition::Navigator::Drifts)); }
void Seeker::charge(Seeker* s) {
    Local<Vec> hero, here, way;
    place_of_hero(s, &*hero);
    place_of_mobile(s, &*here);
    for (uint32_t i = 0; i < 3; ++i) (*way)[i] = (*hero)[i] - x87((*here)[i]);
    const x87 length = root((hero->z - x87(here->z)) * way->z + x87(way->y) * way->y + x87(way->x) * way->x);
    if (length == 0) {
        const zge::Vector diagonal{1, 1, 1, 1};
        zge::normalize(reinterpret_cast<zge::Vector*>(&*way), &diagonal);
    } else {
        const x87 factor = 1 / length;
        for (uint32_t i = 0; i < 3; ++i) (*way)[i] = (*way)[i] * factor;
    }
    const MobileDefinition* const d = definition(s);
    s->mobile->call<void>(45, d->navigator.charge_speed);
    for (uint32_t i = 0; i < 3; ++i) (*way)[i] = (*way)[i] * x87(d->navigator.charge_speed);
    s->mobile->call<int>(Mobile::SetVelocity, &*way);
    Local<Matrix> axes;
    old::matrix_along(&*axes, &*way);
    s->mobile->call<void>(Mobile::SetAxes, &*axes);
}
} // namespace xmn::world
