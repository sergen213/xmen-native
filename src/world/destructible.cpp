#include "bodies/counts.h"
#include "zge/bodies.h"
#include "zge/scene.h"
#include "world/program.h"
#include "world/destructible.h"
#include "zge/physics_world.h"
#include "world/aiming.h"
#include "world/original.h"
#include "world/sights.h"
#include "world/target.h"
#include "zge/original.h"
#include "zge/text.h"
#include <cstdio>

namespace xmn::world {
using zge::name_hash;
namespace {
namespace old = original;
struct PushOfDamage { Vec place, force; };
addr body_of(Dynamic* d) { return guest::to_guest(zge::brain_of(d->entity())); }
addr object_of(Dynamic* d) { return guest::to_guest(d->entity()->object()); }
addr properties(Dynamic* d) { return guest::to_guest(d->entity()->unknown_12()); }
const char* kind_name(Destructible* d) { return d->call<const char*>(Dynamic::KindName); }
void start(addr effect) { port::virtual_call<void>(guest::ptr(effect), 3, 0); }
void rewind(addr effect) { port::virtual_call<void>(guest::ptr(effect), 15); }
void follow_main_effect(Destructible* d, addr effect) { if (d->effects[0]) port::virtual_call<void>(guest::ptr(effect), 19, d->effects[0]); }
void start_at(Destructible* d, addr effect) {
    guest::ref<addr>(effect + 0x94) = d->model();
    start(effect);
}
addr named_effect(Destructible* d, const char* format) {
    char name[0x80];
    std::snprintf(name, sizeof name, format, kind_name(d));
    return old::find_effect(name_hash(0, name));
}
addr new_effect(addr definition) {
    const addr memory = old::ending_effect_memory(0xc0);
    return memory ? old::construct_ending_effect(memory, definition, 1) : 0;
}
void play_change(Destructible* d, const char* format) {
    const addr definition = named_effect(d, format);
    if (!definition) return;
    const addr effect = new_effect(definition);
    follow_main_effect(d, effect);
    start_at(d, effect);
}
}
Damage* make_damage(Damage* to, float amount, uint32_t type, addr from) {
    *to = {};
    to->amount = amount;
    to->type = type;
    to->from = {from};
    return to;
}
Destructible* Destructible::construct(Destructible* d, const char* name, const void* source) {
    Dynamic::construct(d, name, source);
    d->sounds_of_damage = 0;
    d->table = old::kDestructibleTable;
    d->damage_interface = old::kDestructibleDamageTable;
    d->wants_reset = 0;
    HealthPools* const pools = HealthPools::construct(&d->pools, guest::to_guest(&d->damage_interface));
    d->phase = 0;
    d->last_damage = 0;
    d->is_gone = 0;
    d->force = d->force_place = {};
    port::virtual_call<void>(pools, 4, float(zge::number_property(properties(d), 5, 0x14)), 0);
    port::virtual_call<void>(pools, 3, pools->pools[0].most, 0);
    if (const addr from = properties(d)) {
        // What the level does not allow to hurt it: sources and types of damage.
        const auto refuse = [&](uint32_t bit, int32_t of_source, std::initializer_list<int32_t> kinds) {
            if (zge::has_property(from, 1, bit)) return;
            for (const int32_t kind : kinds) port::virtual_call<int>(pools, 5, of_source ? kind : 0, of_source ? -1 : kind, 0.0f, -1);
        };
        refuse(0x122, 1, {1});
        refuse(0x133, 1, {2});
        refuse(0x123, 1, {3});
        refuse(0x125, 1, {5});
        refuse(0x126, 1, {6});
        refuse(0x127, 0, {1, 4});
        refuse(0x128, 0, {2});
        refuse(0x129, 0, {3});
        refuse(0x12a, 0, {5});
        refuse(0x12b, 0, {6});
        refuse(0x12c, 0, {7});
        refuse(0x12d, 0, {8, 0xa});
        refuse(0x12e, 0, {9, 0x12});
        refuse(0x12f, 0, {0xb});
        refuse(0x130, 0, {0xc});
        refuse(0x131, 0, {0xd});
        refuse(0x132, 0, {0xf});
    }
    for (addr& effect : d->effects) effect = 0;
    if (guest::ref<uint8_t>(guest::ref<addr>(xmn::world::objects_of_mode() + 0xc) + 0xb8)) restart(d);
    if (zge::has_property(properties(d), 1, 0x121)) register_pools(guest::to_guest(d->entity()->get_scene_object()), pools);
    return d;
}
Destructible* Destructible::create(const char* name, const void* source) { return construct(guest::ptr<Destructible>(old::allocate(sizeof(Destructible))), name, source); }
void Destructible::destruct(Destructible* d) {
    d->table = old::kDestructibleTable;
    d->damage_interface = old::kDestructibleDamageTable;
    end_effects(d);
    HealthPools::destruct(&d->pools);
    Dynamic::destruct(d);
}
Destructible* Destructible::destroy(Destructible* d, uint32_t with_memory) {
    destruct(d);
    if (with_memory & 1) zge::operator_delete(d);
    return d;
}
void Destructible::set_in_world(Destructible* d, uint32_t on) {
    if (is_in_world(d)) {
        if (on) return;
        play_change(d, "ENTITY_%s_DEACTIVATE");
        Dynamic::set_in_world(d, 0);
    } else if (on) {
        play_change(d, "ENTITY_%s_ACTIVATE");
        d->call<void>(ShowPhase);
        Dynamic::set_in_world(d, on);
    }
}
void Destructible::reset(Destructible* d) {
    d->call<void>(EndEffects);
    Dynamic::reset(d);
    d->call<void>(Restart);
}
// The harder it hits something the more it is damaged itself.
void Destructible::hit_by(Destructible* d, float strength, void* who) {
    constexpr uint32_t kOfThing = 8;                       // damage type
    const addr from = d->call<addr>(12);
    const float most_damage = zge::number_property(from, 5, 0x18);
    const float least = zge::number_property(from, 5, 0x1c);
    float most = zge::number_property(from, 5, 0x20);
    if (!(most > least)) most = least + x87(1);
    if (strength < 0) strength = -strength;
    if (!(strength < least)) {
        port::Temporary<Damage> damage;
        damage->type = kOfThing;
        damage->from = {guest::to_guest(who)};
        x87 part = (strength - x87(least)) / (most - x87(least));
        if (!(part < 1)) part = 1;
        damage->amount = part * most_damage;
        if (damage->amount > 0) bodies::count_damage(), port::virtual_call<int>(&d->damage_interface, 0, &*damage, 0);
    }
    Dynamic::hit_by(d, strength, who);
}
void Destructible::collided(Destructible* d, BodyTouch* touch) {
    if (!(d->pools.pools[0].flags & HealthPools::Pool::Empty)) Dynamic::collided(d, touch);
    // The original looks at the shapes of both bodies and then does the same for all of them.
    if (d->pools.pools[0].flags & HealthPools::Pool::Empty) touch->is_wanted = 0;
}
void Destructible::step(Destructible* d, float dt) {
    using P = HealthPools;
    Dynamic::step(d, dt);
    const auto empty = [d] { return (d->pools.pools[0].flags & P::Pool::Empty) != 0; };
    if (!empty()) port::virtual_call<void>(&d->pools, 10, dt);
    if (d->wants_reset) {
        d->call<void>(Reset);
        d->wants_reset = 0;
    }
    const int32_t shown = d->phase;
    if (shown == d->pools.pools[0].limit_count + 1) {      // broken: wait for the end of the last effect
        if (d->is_gone || d->call<uint32_t>(Stays)) return;
        if (const addr last = d->effects[d->pools.pools[0].limit_count + 1]; last && !port::virtual_call<bool>(guest::ptr(last), 18)) return;
        d->call<void>(EndEffects);
        const addr object = object_of(d);
        if (d->call<int>(0)) xmn::zge::hide(guest::ptr<zge::SceneObject>(d->model()), 0);
        else if (object) old::show_instance(object, 0, 1);
        if (object) xmn::zge::set_in_world(guest::ptr<zge::GraphicObject>(object), 0, 1);
        d->is_gone = 1;
        return;
    }
    if (!d->last_damage || d->phase == P::phase_of(&d->pools, 0)) return;
    const auto effect_for = [d](uint32_t kind, int32_t type, int32_t phase, uint32_t stays) {
        const addr model = d->model();
        return create_hit_effect(kind, kind_name(d), type, phase, model, stays);
    };
    if (const addr hit = effect_for(0, 0, 0, 0)) {
        follow_main_effect(d, hit);
        start(hit);
    }
    const int32_t now = P::phase_of(&d->pools, 0);
    if (now != d->phase) {
        if (const addr before = d->effects[d->phase]) port::virtual_call<void>(guest::ptr(before), 14);
        d->phase = now;
        if (now == d->pools.pools[0].limit_count + 1) bodies::count(bodies::Told::Broken);
        if (d->effects[now]) rewind(d->effects[now]);
        addr effect = d->effects[d->phase];
        if (!effect && d->last_damage) effect = effect_for(1, int32_t(d->last_damage), d->phase, 1);
        if (!effect) effect = effect_for(2, 0, d->phase, 1);
        if (effect) {
            d->effects[d->phase] = effect;
            follow_main_effect(d, effect);
            start(effect);
        }
        if (empty()) {
            Dynamic::set_in_world(d, 0);
            start_own_sound(&d->sound, 0, voice_place(d, d->voice_bone), nullptr, 1, 1, 0, 1);
        }
        const Vec& f = d->force;
        const float squared = f.x * x87(f.x) + f.y * x87(f.y) + f.z * x87(f.z);
        if (!near_zero(squared)) {
            const addr body = body_of(d);
            Local<Vec> place, force;
            *place = {d->force_place.x, d->force_place.y, d->force_place.z, 0};
            *force = {f.x, f.y, f.z, 0};
            if (old::body_is_fixed(body)) {                // what stands on it or around it is pushed
                struct Box { Vec low, high; };
                Local<AreaInfo> info;
                AreaInfo::construct(&*info, 2);
                info->force = *force;
                info->place = *place;
                if (const addr shape = old::shape_of(body)) {
                    Local<Box> box;
                    port::virtual_call<void>(guest::ptr(shape), 3, old::transform_of_body(body), 0.0199999996f, &*box);
                    info->low = box->low;
                    info->high = box->high;
                } else {
                    constexpr float kHalf = 0.25f;
                    info->low = {place->x - kHalf, place->y - kHalf, place->z - kHalf, 0};
                    info->high = {place->x + kHalf, place->y + kHalf, place->z + kHalf, 0};
                }
                const addr area = guest::to_guest(ForceArea::construct(guest::ptr<ForceArea>(old::allocate_counted(sizeof(ForceArea), 0x2e)), &*info));
                old::add_phantom(guest::to_guest(zge::physics_world()), area);
                old::remove_user(area);
            } else push_body(body, &*force, &*place, float(d->call<x87>(MostPush)));
        }
    }
    d->last_damage = 0;
}
int Destructible::message(Destructible* d, uint32_t name, void* data) {
    constexpr uint32_t kStep = 0, kRestart = 1, kEnd = 2;
    switch (name) {
    case kStep: d->call<void>(Step, *static_cast<const float*>(data)); return 1;
    case kRestart: d->call<void>(Restart); break;
    case kEnd: d->call<void>(EndEffects); break;
    case name_hash(0, "RESET"): d->wants_reset = 1; return 1;
    case name_hash(0, "Enable"): HealthPools::protect(&d->pools, 0, 0); break;
    case name_hash(0, "Disable"): HealthPools::protect(&d->pools, 1, 0); break;
    default: break;
    }
    return Dynamic::message(d, name, data);
}
void Destructible::end_effects(Destructible* d) {
    for (addr& effect : d->effects) if (effect) old::release_object(std::exchange(effect, 0));
}
void Destructible::show_phase(Destructible* d) {
    if (d->phase <= 0) return;
    addr effect = d->effects[d->phase];
    if (!effect) {
        const addr model = d->model();
        const int32_t phase = d->phase;
        effect = create_hit_effect(2, kind_name(d), 0, phase, model, 1);
    } else rewind(effect);
    if (!effect) return;
    d->effects[d->phase] = effect;
    follow_main_effect(d, effect);
    start_at(d, effect);
}
void Destructible::start_effects(Destructible* d) {
    if (const addr definition = named_effect(d, "ENTITY_%s_DAMAGE_00")) {
        addr effect = d->effects[0];
        if (effect) rewind(effect);
        else {
            effect = d->effects[0] = new_effect(definition);
            guest::ref<addr>(effect + 0x94) = d->model();
            guest::ref<uint32_t>(effect + 0x3c) = 1;
        }
        return start(effect);
    }
    const addr object = object_of(d);
    if (d->call<int>(0)) xmn::zge::hide(guest::ptr<zge::SceneObject>(d->model()), 1);
    if (!object) return;
    old::show_instance(object, 1, 1);
    d->call<void>(SetInWorld, 1);
}
void Destructible::restart(Destructible* d) {
    d->call<void>(EndEffects);
    for (uint32_t pool = 0; pool < 2; ++pool) port::virtual_call<void>(&d->pools, 3, d->pools.pools[pool].most, pool);
    d->phase = 0;
    d->last_damage = 0;
    d->force = d->force_place = {};
    d->call<void>(StartEffects);
    const Vec* const where = voice_place(d, d->voice_bone);
    if (d->sound.sound) old::start_sound(&d->sound, d->sound.sound, 1, where, 0, 1, 1, 0, 0, 0, 0, 1, 0);
    d->is_gone = 0;
}
uint32_t Destructible::stays(Destructible* d) {
    const addr from = d->call<addr>(12);
    return from ? zge::has_property(from, 1, 0x120) : 0;
}
uint32_t Destructible::take_damage(Destructible* d, const Damage* damage) {
    port::virtual_call<void>(&d->damage_interface, 0, damage, 0);
    return d->pools.pools[0].flags >> 31;
}
uint32_t Destructible::take_strike(Destructible* d, Strike* strike) {
    constexpr uint32_t kByStrike = 4;                      // type of the damage
    const Vec& f = strike->force;
    if (strike->amount > 0 && !strike->was_pushed && !(near_zero(f.x) && near_zero(f.y) && near_zero(f.z))) {
        Local<Vec> force, place;
        *force = {f.x, f.y, f.z, 0};
        *place = {strike->place.x, strike->place.y, strike->place.z, 0};
        push_body(body_of(d), &*force, &*place, float(d->call<x87>(MostPush)));
        strike->was_pushed = 1;
    }
    if (d->sounds_of_damage) {
        float part = 1;
        if (port::virtual_call<x87>(&d->damage_interface, 2, 0) != 0) part = strike->amount / port::virtual_call<x87>(&d->damage_interface, 2, 0);
        old::play_death_sound(d->sounds_of_damage, part, voice_place(d, d->voice_bone), 0);
    }
    Local<Damage> damage;
    make_damage(&*damage, strike->amount, kByStrike, strike->from);
    return d->call<int>(TakeDamage, &*damage) != 0;
}
uint32_t TargetableDestructible::take_strike(TargetableDestructible* d, Strike* strike) {
    const uint32_t done = Destructible::take_strike(d, strike);
    if (d->pools.pools[0].flags >> 31) d->can_be_targeted = 0;
    return done;
}
int Destructible::hurt(addr inner, const Damage* damage, HealthPools::Result* to) {
    Destructible* const d = guest::ptr<Destructible>(inner - offsetof(Destructible, damage_interface));
    if (!port::virtual_call<int>(&d->pools, 12, damage, to)) return 0;
    d->last_damage = damage->type;
    if (damage->push) {
        const Vec from = guest::ref<PushOfDamage>(damage->push).force;
        d->force.x = from.x, d->force.y = from.y, d->force.z = from.z;
        const Vec place = guest::ref<PushOfDamage>(damage->push).place;
        d->force_place.x = place.x, d->force_place.y = place.y, d->force_place.z = place.z;
    }
    if (d->sounds_of_damage) {
        float part = 1;
        if (port::virtual_call<x87>(&d->damage_interface, 2, 0) != 0) part = damage->amount / port::virtual_call<x87>(&d->damage_interface, 2, 0);
        old::play_death_sound(d->sounds_of_damage, part, &d->force_place, 0);
    }
    return 1;
}
uint32_t Destructible::is_broken(addr inner) { return guest::ptr<Destructible>(inner - offsetof(Destructible, damage_interface))->pools.pools[0].flags >> 31; }
int Destructible::is_beaten(addr inner) { return port::virtual_call<int>(guest::ptr(inner + 0xc), 2); }

// ---- targets for the heroes
namespace {
TargetableDestructible* of_watcher(addr p) { return guest::ptr<TargetableDestructible>(p - offsetof(TargetableDestructible, watcher)); }
TargetableDestructible* of_blip(addr p) { return guest::ptr<TargetableDestructible>(p - offsetof(TargetableDestructible, blip)); }
void show_on_radar(TargetableDestructible* d, bool on) {
    port::Temporary<addr> mark;
    *mark = guest::to_guest(&d->blip);
    if (on) add_radar_mark(old::radar(), &*mark);
    else remove_radar_mark(old::radar(), &*mark);
}
void set_tables(TargetableDestructible* d) {
    d->table = old::kTargetableDestructibleTable;
    d->damage_interface = old::kTargetableDestructibleDamageTable;
    d->watcher = old::kTargetableDestructibleWatcherTable;
    d->blip.table = old::kTargetableDestructibleBlipTable;
}
constexpr uint32_t kIsSensed = 0x135;                      // property: enemies know it
}
TargetableDestructible* TargetableDestructible::construct(TargetableDestructible* d, const char* name, const void* source) {
    Destructible::construct(d, name, source);
    d->watcher = old::kNoTargetWatcherTable;
    old::join_targets(&d->watcher);
    d->blip.table = old::kNoBlipTable;
    d->blip.is_visible = 1;
    show_on_radar(d, true);
    set_tables(d);
    d->can_be_targeted = 1;
    d->has_kind = zge::has_property(properties(d), 1, 0x134);
    d->off_radar = zge::has_property(properties(d), 1, 0x136) == 0;
    if (d->off_radar) show_on_radar(d, false);
    d->kind = d->has_kind ? zge::flag_property(properties(d), 2, 0x28) : 0;
    if (d->has_kind && (d->kind <= 0 || d->kind > 3)) d->kind = 2;
    HealthPools::set_kind(&d->pools, d->kind);
    if (zge::has_property(properties(d), 1, kIsSensed)) {
        const uint32_t side = zge::flag_property(properties(d), 2, 0x27);
        add_member(target_manager(), d, side, 0, 0, 1);
    }
    return d;
}
TargetableDestructible* TargetableDestructible::create(const char* name, const void* source) {
    return construct(guest::ptr<TargetableDestructible>(old::allocate(sizeof(TargetableDestructible))), name, source);
}
void TargetableDestructible::destruct(TargetableDestructible* d) {
    set_tables(d);
    if (zge::has_property(properties(d), 1, kIsSensed)) remove_member(target_manager(), d);
    d->blip.table = old::kNoBlipTable;
    show_on_radar(d, false);
    d->watcher = old::kNoTargetWatcherTable;
    old::leave_targets(&d->watcher);
    Destructible::destruct(d);
}
TargetableDestructible* TargetableDestructible::destroy(TargetableDestructible* d, uint32_t with_memory) {
    destruct(d);
    if (with_memory & 1) zge::operator_delete(d);
    return d;
}
void TargetableDestructible::restart(TargetableDestructible* d) {
    Destructible::restart(d);
    d->can_be_targeted = 1;
    HealthPools::set_kind(&d->pools, d->kind);
}
int TargetableDestructible::message(TargetableDestructible* d, uint32_t name, void* data) {
    constexpr uint32_t kWhatIsIt = 0x17b87cd;
    switch (name) {
    case kWhatIsIt: *static_cast<uint32_t*>(data) = zge::flag_property(d->call<addr>(12), 2, 0x27); return 1;
    case name_hash(0, "EnableRadar"):
        d->off_radar = 0;
        show_on_radar(d, true);
        return 1;
    case name_hash(0, "DisableRadar"):
        d->off_radar = 1;
        show_on_radar(d, false);
        return 1;
    case name_hash(0, "Enable"):
        if (!(d->pools.pools[0].flags & HealthPools::Pool::Empty)) d->can_be_targeted = 1;
        break;
    case name_hash(0, "Disable"): d->can_be_targeted = 0; break;
    default: break;
    }
    return Destructible::message(d, name, data);
}
int TargetableDestructible::hurt(addr inner, const Damage* damage, HealthPools::Result* to) {
    const int result = Destructible::hurt(inner, damage, to);
    TargetableDestructible* const d = guest::ptr<TargetableDestructible>(inner - offsetof(TargetableDestructible, damage_interface));
    if (d->pools.pools[0].flags & HealthPools::Pool::Empty) d->can_be_targeted = 0;
    return result;
}
uint32_t TargetableDestructible::is_target(addr watcher) {
    TargetableDestructible* const d = of_watcher(watcher);
    return d->can_be_targeted && is_in_world(d);
}
void TargetableDestructible::target_place(addr watcher, float* to) {
    constexpr uint32_t kTargetPoint = 0xb5a23b4;           // name of a part of the figure
    TargetableDestructible* const d = of_watcher(watcher);
    const addr model = d->model();
    const addr point = model ? old::find_child(model, kTargetPoint) : 0;
    const Vec& place = old::matrix_of_child(point ? point : d->model())->position;
    to[0] = place.x, to[1] = place.y, to[2] = place.z;
}
uint32_t TargetableDestructible::is_on_radar(addr blip) {
    TargetableDestructible* const d = of_blip(blip);
    return !d->off_radar && port::virtual_call<uint32_t>(&d->watcher, 2) && is_in_world(d);
}
void TargetableDestructible::radar_place(addr blip, float* to) {
    void* const entity = port::virtual_call<void*>(&of_blip(blip)->watcher, 1);
    if (const Vec* const place = port::virtual_call<const Vec*>(entity, 13)) to[0] = place->x, to[1] = place->y, to[2] = place->z;
}

// ---- the area that pushes
StepTimer* StepTimer::construct(StepTimer* t, float seconds, uint32_t runs) {
    t->interval = seconds;
    t->table = old::kNoStepTimerTable;
    t->time_left = seconds;
    t->runs = uint8_t(runs);
    zge::push_back(&old::step_timers(), &t->link);
    return t;
}
namespace {
StepTimer* timer_of(zge::Link* l) { return l ? guest::ptr<StepTimer>(guest::to_guest(l) - offsetof(StepTimer, link)) : nullptr; }
}
void StepTimer::destruct(StepTimer* t) {
    t->table = old::kNoStepTimerTable;
    if (old::next_step_timer().get() == t) old::next_step_timer() = to_ptr(timer_of(t->link.next.get()));
    zge::remove(&old::step_timers(), &t->link);
}
void StepTimer::step(StepTimer* t, float) {
    if (!t->runs || --t->steps) return;
    t->runs = 0;
    port::virtual_call<void>(t, 0);
}
void update_step_timers(float dt) {
    for (StepTimer* t = timer_of(old::step_timers().first.get()); t; t = old::next_step_timer().get()) { // a timer may delete itself
        old::next_step_timer() = to_ptr(timer_of(t->link.next.get()));
        port::virtual_call<void>(t, 2, dt);
    }
}
AreaInfo* AreaInfo::construct(AreaInfo* i, int32_t steps) {
    i->steps = steps;
    i->force = i->place = i->low = i->high = {};
    i->filter = 0;
    return i;
}
ForceArea* ForceArea::construct(ForceArea* a, const AreaInfo* i) {
    old::construct_box_phantom(a, &i->low, i->filter);
    StepTimer::construct(&a->timer, 1, 1);
    guest::ref<addr>(guest::to_guest(a)) = old::kForceAreaTable;
    a->timer.table = old::kForceAreaTimerTable;
    a->timer.steps = i->steps;
    a->force = i->force;
    a->place = i->place;
    return a;
}
void ForceArea::destruct(ForceArea* a) {
    const addr self = guest::to_guest(a);
    guest::ref<addr>(self) = old::kForceAreaTable;
    a->timer.table = old::kForceAreaTimerTable;
    if (const addr world = guest::ref<addr>(self + 8)) old::remove_phantom(world, self);
    StepTimer::destruct(&a->timer);
    old::destruct_box_phantom(a);
}
ForceArea* ForceArea::destroy(ForceArea* a, uint32_t with_memory) {
    destruct(a);
    if (with_memory & 1) old::release_physics_block(guest::to_guest(a), guest::ref<uint16_t>(guest::to_guest(a) + 4), 0x2e);
    return a;
}
void ForceArea::touched(ForceArea* a, addr place) {
    const auto& inside = guest::ref<old::PhysicsArray>(guest::to_guest(a) + 0x90);
    for (int32_t i = 0; i < inside.count; ++i) if (inside.items.get()[i] == place) return;
    old::add_to_phantom(a, place);
    if (inside.count <= 0 || inside.items.get()[inside.count - 1] != place || !old::is_body(place)) return;
    const addr body = old::owner_of(place);
    if (!body || old::body_is_fixed(body)) return;
    void* const who = entity_of_place(place);
    Dynamic* const d = who ? old::cast<Dynamic>(who, old::kDynamicType) : nullptr;
    if (d) push_body(body, &a->force, &a->place, float(d->call<x87>(Dynamic::MostPush)));
}
void ForceArea::elapsed(StepTimer* t) {
    const addr area = guest::to_guest(t) - offsetof(ForceArea, timer);
    if (const addr world = guest::ref<addr>(area + 8)) old::remove_phantom(world, area);
}
} // namespace xmn::world
