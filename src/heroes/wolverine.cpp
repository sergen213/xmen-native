#include "heroes/wolverine.h"
#include "zge/material.h"
#include "heroes/mission.h"
#include "heroes/hero_parts.h"
#include "heroes/original.h"

namespace xmn::heroes {
namespace {
const float kFull = 100, kOne = 1, kNothing = 1e-5f, kNearlyFull = 0.01f, kNoticeable = 0.001f;
struct FuryTuning {
    static constexpr original::Tuning<float> per_hit{0x8c668c}, per_hit_in_fury{0x8c66a4}, delay{0x8c66bc};
    static constexpr original::Tuning<uint32_t> hits_without_gain{0x8c66e0}; // on the same enemy
};
struct FightTuning {
    static constexpr original::Tuning<float> dodge_cone{0x8c6584}, dodge_distance{0x8c659c};
    static constexpr original::Tuning<float> combat_distance{0x8c6d14}, look_every{0x8c6d2c};
    static constexpr original::Tuning<float> light_timeout{0x8c6c48}, heavy_after{0x8c6c60};
    static constexpr original::Tuning<float> radii[3] = {{0x8c6d44}, {0x8c6d5c}, {0x8c6d74}}; // of the hit spheres
};
struct HealingTuning {
    static constexpr original::Tuning<uint8_t> closes_completely{0x8c6a94};
    static constexpr original::Tuning<float> severe_factor{0x8c6aa0};
};
void show_free(uint32_t name, Entity* at) {
    const void* const definition = original::find_director(name);
    if (!definition) return;
    Director* const d = new_free_director(definition);
    d->model = at->model();
    d->is_kept = 0;
    d->start();
}
}

// ---- fury --------------------------------------------------------------------------------------------------------------
bool Wolverine::add_fury(float by) {
    fury = float(x87(by) + fury);
    if (fury <= kFull) return false;
    fury = kFull;
    return true;
}
bool Wolverine::has_full_fury() { return zge::absolute(float(x87(fury) - kFull)) < kNearlyFull || fury > kFull; }
void Wolverine::set_fury(uint32_t on) {
    original::show_fury(on);
    controls()->change_controls(uint8_t(on), in_fury);
    in_fury = uint8_t(on);
}
// The original compared only addresses, here and in strike(): an enemy in the memory of a dead one counted as the same (docs/parity.md).
void Wolverine::hit(uint32_t entity, uint32_t) {
    if (!in_fury) {
        fury = float(x87(float(FuryTuning::per_hit)) + fury);
        if (fury > kFull) fury = kFull;
        hits_on_same = 0;
    } else {
        const uint32_t victim = serial_of(guest::ptr<Entity>(entity));
        if (last_victim != victim) hits_on_same = 0;
        else if (++hits_on_same < FuryTuning::hits_without_gain) add_fury(FuryTuning::per_hit_in_fury);
        last_victim = victim;
    }
    fury_delay = FuryTuning::delay;
}
void Wolverine::stop_fury_picture() { show_free("Fury_FullScreenStop"_id, this); }

// ---- health --------------------------------------------------------------------------------------------------------------
x87 Wolverine::value_of_upgrade(uint32_t which) { return original::tuning_array<float>(original::kWolverineUpgrades, upgrade_of(who, which) + which * 6); }
x87 Wolverine::fortitude() { return original::tuning_array<float>(original::kFortitude, upgrade_of(who, 2)); }
void Wolverine::bleed(float seconds) {
    if (bleeding == Bleeds) {
        bleeding_left = float(x87(bleeding_left) - seconds);
        port::virtual_call<void>(this, 54, float(x87(seconds) * bleeding_rate));
        if (bleeding_left <= 0) {
            bleeding = Pause;
            bleeding_left = bleeding_pause;
        }
    } else if (bleeding == Pause) {
        bleeding_left = float(x87(bleeding_left) - seconds);
        if (bleeding_left <= 0) bleeding = Healed;
    }
}
void Wolverine::start_bleeding(float seconds, float rate, float pause) {
    bleeding_rate = rate;
    bleeding_left = seconds;
    bleeding_pause = pause;
    bleeding = Bleeds;
}
void Wolverine::raise_healable(float by) {
    healable = float(x87(by) + healable);
    const x87 most = health.maximum();
    if (most < healable) healable = float(most);
}
void Wolverine::set_healable(float value) {
    const x87 most = health.maximum();
    if (value > most) value = float(most);
    const float before = healable;
    if ((!*original::invincible && !invincible) || value > healable) healable = value;
    if (zge::absolute(float(x87(value) - before)) >= kNoticeable) show_health_bars();
}
void Wolverine::show_health_bars() {
    const float part = float(x87(kOne) / health.maximum());
    const float now = float(x87(part) * health_now * kFull);
    const float closes_to = float(port::virtual_call<x87>(this, 55, 0u) * part * kFull);
    original::show_health(0, now, closes_to, 1, 0);
    show_length_of_health_bar();
}
void Wolverine::change_health(float value) {
    const x87 most = HealingTuning::closes_completely ? health.maximum() : x87(healable);
    if (value > most) value = float(most);
    const float before = health_now;
    if ((!*original::invincible && !invincible) || value > health_now) health_now = value;
    if (zge::absolute(float(x87(value) - before)) >= kNoticeable) show_health_bars();
}
void Wolverine::add_health(float value) {
    if (health.dead()) return;
    if (in_fury || controls()->healing) {
        const float above = float(health.current() + value - healable);
        if (above > 0) raise_healable(above);
    }
    set_health(float(health.current() + value));
}
// What goes below zero closes his wounds less far.
void Wolverine::take_health(float value) {
    set_health(float(health.current() - value));
    const x87 below = -health.current();
    if (below > 0) {
        set_healable(float(x87(healable) - x87(float(HealingTuning::severe_factor)) * below));
        set_health(0);
    }
    const float most = original::tuning_array<float>(original::kWolverineUpgrades, upgrade_of(who, 0));
    original::cry(sounds, most == 0 ? 0.0f : float(x87(value) / most), position(), 0);
}
bool Wolverine::can_heal() {
    constexpr Power kCloseWounds = Power(6);
    const float now = float(health.current());
    return health.maximum() - kNearlyFull > now && is_allowed(kCloseWounds) && !controls()->healing && !in_combat;
}

void Wound::show() {
    if (open || zge::absolute(level) < kNothing) return;
    show_free(scene, owner.get());
    open = 1;
}
x87 Wound::change(float by) {
    level = float(x87(by) + level);
    if (level > kOne) level = 1;
    else if (level < 0) level = 0;
    show();
    set_opacity(owner->model(), open == 1 ? float(x87(kOne) - level) : 0.0f, material);
    return level;
}
// They have closed when his health is full again.
void Wolverine::close_wounds(float seconds) {
    const float now = float(health.current());
    if (zge::absolute(healing_rate) < kNothing) return;
    const float needed = float((health.maximum() - now) / healing_rate);
    if (needed < 0 || zge::absolute(needed) < kNothing) return;
    const float factor = float(x87(kOne) / needed);
    for (const auto& w : wounds) w->change(float(-(x87(factor) * w->level * seconds)));
}
void set_opacity(uint32_t model, float opacity, uint32_t material) {
    static const float kOpaque = 255;
    const uint32_t mesh = original::mesh_of_skeleton(original::skeleton(model));
    if (!mesh) return;
    const uint32_t parts = original::parts_of_mesh(original::first_part(original::mesh_data(guest::ref<uint32_t>(mesh + 0xc), 0), 0));
    const uint32_t list = original::materials(parts, 0);
    for (uint32_t i = guest::ref<uint16_t>(list + 2); i-- > 0;) {
        const uint32_t m = guest::ref<uint32_t>(list + 8 + i * 4);
        zge::Material* const found = guest::ptr<zge::Material>(m);
        if (m == material && zge::material_opacity(found, 1, 1)) zge::set_material_opacity(found, 1, 1, uint32_t(int32_t(float(x87(opacity) * kOpaque))));
    }
}

// ---- fighting --------------------------------------------------------------------------------------------------------------
bool is_heavy(uint32_t attack) {
    switch (attack) {
    case "HeavyHit"_id:
    case "HeavyFinish"_id:
    case "Knockdown"_id:
    case "JumpFinish"_id:
    case "ImpaleFinish"_id:
    case "FuryFinish"_id:
    case 0xe621b89:
    case "Pounce"_id:
    case "Headbutt"_id:
    case 0x5a6a14: return true;
    }
    return false;
}
void Wolverine::look_for_enemies(float seconds) {
    constexpr uint32_t kLastDeathstrike = 0x1c;    // level where she stands on a platform and does not count
    if (!in_combat) return;
    next_look = float(x87(next_look) - seconds);
    if (!(next_look < 0)) return;
    next_look = FightTuning::look_every;
    const uint32_t level = *original::level_number;
    bool near = false;
    if (uint8_t* const enemies = original::enemies_of(original::fighters(), this)) {
        const uint32_t count = guest::ref<uint32_t>(guest::to_guest(enemies) + 4);
        uint8_t* const eyes = original::senses();
        for (uint32_t i = 0; int32_t(i) < int32_t(count) && !near; ++i) {
            Fighter* const f = original::enemy(enemies, i);
            if (level == kLastDeathstrike && f->definition->name == "LdyDeathSam"_id && original::samurai_e->on_platform) continue;
            const float most = FightTuning::combat_distance;
            const bool close = original::distance_between(eyes, this, f) < most;
            near = !f->health.dead() && close;
        }
    }
    in_combat = near;
}
void Wolverine::update_mood(uint32_t in_any_case) {
    const uint32_t now = health.dead() ? Calm : in_fury ? Furious : in_combat ? Fighting : can_heal() ? CanHeal : Calm;
    if (now == mood && !in_any_case) return;
    mood = now;
    constexpr uint32_t kLook = 0xb;
    original::show_mood(now == Furious ? 7 : now == Fighting ? 6 : 4);
    if (now == CanHeal) original::show_hint_panel(guest::ref<Ptr<uint8_t>>(original::kHintPanel).get(), kLook);
}
uint32_t Wolverine::dodges(Entity* attacker) {
    if (controls()->action != WolverineCommands::kDodge) return 0;
    const Mover* const m = mover.get();
    port::Temporary<Vector> from;
    read_position(attacker, &*from);
    const float x = float(x87(from->x) - m->place.x), y = float(x87(from->y) - m->place.y);
    const x87 z = x87(from->z) - m->place.z;
    const float length = float(zge::square_root(z * z + x87(y) * y + x87(x) * x));
    if (zge::absolute(length) < kNothing) return 1;
    if (!(length < FightTuning::dodge_distance)) return 0;
    const x87 part = x87(kOne) / length;
    const Vector& ahead = m->axes.row[2];
    const x87 along = float(z) * part * ahead.z + y * part * ahead.y + x * part * ahead.x;
    return x87(kOne) - float(FightTuning::dodge_cone) < along;
}
bool Wolverine::is_animation_free() { return commands && controls()->is_free(); }
uint32_t Wolverine::stance() {
    const uint8_t a = controls()->action;
    switch (controls()->current) {
    case 0: return a == 0xa ? 1 : 0;
    case 6: return 2;
    case 3: return a == 1 || a == 2 ? 3 : a >= 3 && a <= 5 ? 4 : 0;
    }
    return 0;
}
// The animation depends on the side where the blow came from.
uint32_t Wolverine::reaction(uint32_t heavy, const Vector* from) {
    switch (original::side_of(&mover->place, &mover->axes, from, 0.342f)) {
    case 2: return heavy ? 0x458ba2b : 0xffa734b;
    case 3: return heavy ? 0x459d6e4 : 0xffb1f84;
    case 4: return heavy ? 0x59b2e94 : 0xfb7b824;
    }
    return heavy ? 0x586a774 : 0xfb1b824;
}
// Several light blows in a row have the effect of a heavy one.
uint32_t Wolverine::reaction_to(uint32_t attack, Entity* attacker, uint32_t heavy) {
    port::Temporary<Vector> from;
    read_position(attacker, &*from);
    if (!attack || heavy || is_heavy(attack)) {
        light_hits = 0;
        return reaction(1, &*from);
    }
    bool enough = false;
    if (since_hit < FightTuning::light_timeout) {
        ++light_hits;
        enough = x87(light_hits) >= float(FightTuning::heavy_after);
        if (enough) light_hits = 0;
    } else light_hits = 0;
    since_hit = 0;
    return reaction(enough, &*from);
}
void Wolverine::reset_attacks() {
    constexpr uint32_t kLimbs[] = {"Hand_R"_id, "Hand_L"_id, "Foot_R"_id, "Foot_L"_id, "Head"_id, "Pelvis"_id, 0};
    for (const uint32_t limb : kLimbs) {
        port::Temporary<uint32_t> name;
        *name = limb;
        original::forget_limb(guest::ptr<uint8_t>(guest::to_guest(this) + 0x30), &*name);
    }
    thrown.count = 0;
    Hero::reset_attacks();
}
void PhysicsObject::release() {
    if (size && --references == 0) port::virtual_call<void>(this, 0, 1u);
}
void Wolverine::release_hit_spheres() {
    for (const auto& s : hit_spheres) s->release();
}
// When somebody has changed the tuning values.
void Wolverine::renew_hit_spheres() {
    static const float kSame = 0.005f;
    bool same = true;
    for (uint32_t i = 0; i < 3 && same; ++i) same = zge::absolute(float(x87(sphere_radii[i]) - float(FightTuning::radii[i]))) < kSame;
    if (same) return;
    release_hit_spheres();
    make_hit_spheres(this);
}
bool Wolverine::is_being_hit() { return (controls()->action == 0xe || controls()->action == 0x10) && controls()->current == 0; }
} // namespace xmn::heroes
