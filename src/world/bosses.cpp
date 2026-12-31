#include "world/level_things.h"
#include "zge/physics_world.h"
#include "world/aiming.h"
#include "world/entity_life.h"
#include "world/health_pools.h"
#include "world/bosses.h"
#include "world/behavior_tree.h"
#include "world/definitions.h"
#include "world/task_runner.h"
#include "world/teams.h"
#include "world/weapons_ray.h"
#include "zge/runtime_types.h"

namespace xmn::world {
using zge::name_hash;
namespace {
constexpr uint32_t kStrength = 3;                          // pool of what an attack costs
void set_multiman_tables(AIEntity* e) { set_enemy_tables(e, original::kMultiManTables); }
HealthPools* pools_of(AIEntity* e) { return port::virtual_call<HealthPools*>(&e->damage_interface, 9); }
bool is_dead(AIEntity* e) { return port::virtual_call<int>(&e->damage_interface, 5) != 0; }
bool is_split(AIEntity* e) { return e->call<int>(35) == 2 && !(e->flags_504 & AIEntity::HasSplit); }
void change_pool(HealthPools* pools, float by, uint32_t which) { port::virtual_call<void>(pools, 16, by, which); }
// For all others of his team, which may change while they are told.
template <class F> void each_copy(AIEntity* self, F f) {
    Team* const team = team_of(team_manager(), self);
    for (int32_t i = 0; i < team->count; ++i) if (AIEntity* const e = team_member(team, i); e != self) f(e);
}
bool tire(AIEntity* e, uint32_t attack) {
    if (!is_split(e)) return false;
    if (HealthPools::is_active(pools_of(e), kStrength) || !attack) return false;
    float cost = 1;
    if (const Setting* const s = e->setting(attack)) cost = s->number;
    else if (const Setting* const usual = e->setting(name_hash(0, "FatiguePerAttack"))) cost = usual->number;
    change_pool(pools_of(e), cost, kStrength);
    return true;
}
}
void call_copy_back(AIEntity* copy) {
    struct Words { uint32_t name, unknown_4; Message message; };
    port::Temporary<Words> w;
    w->name = name_hash(0, "Reabsorb");
    w->message = {kActivationMessage, guest::to_guest(&w->name)};
    tree_message(copy->behaviors.get(), 0xdc2d6b5, &w->message);
    copy->behaviors->mask = ~8u;
    copy->tasks->finish();
    HealthPools::protect(health_pools(copy), 1, 0);
}
void set_enemy_tables(AIEntity* e, const addr (&tables)[8]) {
    static constexpr uint32_t kPlaces[] = {0, 0x70, 0x74, 0x78, 0x4b0, 0x4b4, 0x4b8, 0x4bc};
    for (uint32_t i = 0; i < 8; ++i) guest::ref<addr>(guest::to_guest(e) + kPlaces[i]) = tables[i];
}

// ---- MultiMan
AIEntity* construct_multiman(AIEntity* e, const char* name, const void* source) {
    construct_entity(e, name, source);
    set_multiman_tables(e);
    e->death_animation = guest::to_guest(own_animation(e, text::kDeathLight));
    if (e->definition->body == AIDefinition::Boss) {
        light_guns(e, 0, 0);
        e->behaviors->mask |= 0x80;
    }
    return e;
}
AIEntity* create_multiman(const char* name, const void* source) { return construct_multiman(guest::ptr<AIEntity>(original::allocate(0x860)), name, source); }
AIEntity* destroy_multiman(AIEntity* e, uint32_t free) {
    set_multiman_tables(e);
    destruct_entity(e);
    if (free & 1) zge::operator_delete(e);
    return e;
}
uint32_t multiman_type(AIEntity*) { return original::multiman_type(); }
void update_multiman(AIEntity* e, float dt) {
    if (e->call<int>(35) == 2) {
        if (!(e->flags_504 & AIEntity::HasSplit) && !HealthPools::is_active(pools_of(e), kStrength)) {
            float cost = 0;
            if (const Setting* const s = e->setting(name_hash(0, "FatiguePerSec"))) cost = s->number;
            change_pool(pools_of(e), float(dt * x87(cost)), kStrength);
        }
        original::show_wounds(pools_of(e)->pools[3].now);
    }
    update_entity(e, dt);
}
void despawn_multiman(AIEntity* e, int now) {
    if (e->call<int>(35) == 2) {
        each_copy(e, [&](AIEntity* copy) { copy->despawn(now); });
        e->flags_504 &= ~AIEntity::HasSplit;
    }
    despawn_entity(e, now);
}
void end_multiman(AIEntity* e) {
    if (e->call<int>(35) == 2) {
        each_copy(e, call_copy_back);
        e->flags_504 &= ~AIEntity::HasSplit;
    } else if (!e->call<int>(35)) send_script_message(0x429c584, e);
    end_entity(e);
}
void tire_multiman(AIEntity* e, uint32_t attack) { tire(e, attack); }
void tire_multiman_and_drop(AIEntity* e, uint32_t attack) { if (tire(e, attack)) e->call<void>(64, 0, 0); }
void choose_multiman_phase(AIEntity* e) {
    constexpr uint32_t kPhase1 = 0x80, kPhase2 = 0x100, kPhase3 = 0x200;
    const uint32_t phase = HealthPools::phase_of(pools_of(e), 0);
    uint32_t& mask = e->behaviors->mask;
    switch (phase) {
    case 0: mask = (mask | kPhase1) & ~kPhase2; break;
    case 1: mask = (mask & ~(kPhase1 | kPhase3)) | kPhase2; break;
    case 2: mask = (mask & ~kPhase2) | kPhase3; break;
    }
}
void multiman_pool_event(void* damageable, uint32_t, uint32_t what) {
    auto* const e = static_cast<AIEntity*>(zge::dynamic_cast_to(damageable, original::kDamageableType, original::kMultiManType));
    if (e->call<int>(35) != 2) return;
    if (what == 0) reabsorb_copies(e);
    else if (what == 2 && !HealthPools::is_active(pools_of(e), kStrength)) send_script_message(0xb98b3b4, e);
}
int damage_multiman(addr self, Damage* damage, uint32_t damaged) {
    AIEntity* const e = guest::ptr<AIEntity>(self - offsetof(AIEntity, damage_interface));
    if (e->call<int>(35) && e->call<int>(35) != 2) return 0;
    const float health = port::virtual_call<float>(guest::ptr(self), 1, 0);
    const int result = damage_entity(self, damage, damaged);
    if (e->call<int>(35) == 2) {
        choose_multiman_phase(e);
        if (is_dead(e)) reabsorb_copies(e);
        return result;
    }
    // One of the copies: the boss suffers as much, but no more than the copy had.
    Team* const team = team_of(team_manager(), e);
    for (int32_t i = 0; i < team->count; ++i) {
        AIEntity* const boss = team_member(team, i);
        void* const interface = &boss->damage_interface;
        if (is_dead(boss) || boss->call<int>(35) != 2) continue;
        const float amount = damage->amount > health ? health : damage->amount;
        if (port::virtual_call<float>(interface, 1, 0) < amount) {
            port::Temporary<Damage> deadly;
            *deadly = *damage;
            deadly->amount = port::virtual_call<x87>(interface, 2, 0) + deadly->amount;
            port::virtual_call<int>(interface, 0, &*deadly, damaged);
        } else change_pool(pools_of(boss), amount, 0);
    }
    return result;
}

// ---- Sabretooth
Sabretooth* construct_sabretooth(Sabretooth* e, const char* name, const void* source) {
    construct_entity(e, name, source);
    e->flags_504 |= 8;
    set_enemy_tables(e, original::kSabretoothTables);
    e->wounds = e->hero_time = 0;
    e->healing = 1;
    e->phase = e->definition->name == name_hash(0, "Sbrtooth") ? 0 : 1;
    e->flags_504 &= ~0x800u;
    e->rest = 0;
    e->healing_factor = e->bonus_factor = 1;
    const uint32_t difficulty = guest::ref<uint32_t>(original::game_settings() + 0x24); // 0: easy, 2: hard
    if (difficulty == 0 || difficulty == 2) {
        const AIDefinition* const d = e->definition.get();
        const uint32_t which = difficulty / 2;
        if (d->has_factors[which]) {
            e->healing_factor = d->regeneration_factor[which];
            e->bonus_factor = d->bonus_factor[which];
        }
    }
    return e;
}
uint32_t sabretooth_type(AIEntity*) { return original::sabretooth_type(); }
void reset_sabretooth(Sabretooth* e) {
    original::show_wounds(e->wounds);
    show_health(e);
}
constexpr uint32_t kUnbeaten = 0x800;                      // of flags_504
void heal_sabretooth(Sabretooth* e, float upper, float lower, float percent, float rate, float seconds, float dt) {
    constexpr float kPercent = 100;
    const x87 wounds = (upper - x87(percent)) * kPercent / (upper - x87(lower));
    e->wounds = wounds;
    if (wounds < 0) e->wounds = 0;
    if (!(e->flags_504 & kUnbeaten)) return;
    const x87 left = e->rest - x87(dt);
    const float rest = left;
    e->rest = rest;
    if (left > 0) {
        const x87 part = 1 / x87(seconds);
        const x87 closed = rest * part * kPercent;
        if (closed > e->wounds) e->wounds = closed;
        change_pool(health_pools(e), float(-(part * e->bonus_factor * rate * dt)), 0); // a negative amount heals
        return;
    }
    e->flags_504 &= ~kUnbeaten;
    if (e->tasks->current != uint32_t(Task::MeleeAttack)) e->vulnerable = 0;
    constexpr uint32_t kPlayDirector = 123;
    if (const uint32_t director = director_named(e->definition.get(), name_hash(0, "TurnFuryOff"))) e->call<void>(kPlayDirector, director, 1u);
}
void update_sabretooth(Sabretooth* e, float dt) {
    void* const interface = &e->damage_interface;
    const float health = port::virtual_call<float>(interface, 1, 0);
    const x87 percent = health / port::virtual_call<x87>(interface, 2, 0) * 100;
    const auto number = original::sabretooth_number;
    const auto next = [&](float rest) {
        ++e->phase;
        e->rest = rest;
        e->flags_504 |= kUnbeaten;
    };
    if (const uint32_t phase = e->phase; phase == 1) {
        if (percent <= number(0)) next(number(1));
        else e->wounds = (100 - percent) * 100 / (100 - x87(number(0)));
    } else if (phase >= 2 && phase <= 6) {
        // Two numbers for each phase: its lowest health, and the seconds of rest behind it. The sixth rests as long as the fifth.
        const uint32_t i = phase - 1;
        if (percent <= number(i * 2)) next(number(phase == 6 ? 9 : i * 2 + 1));
        else heal_sabretooth(e, number(i * 2 - 2), number(i * 2), float(percent), number(14 + i), number(i * 2 - 1), dt);
    } else if (phase == 7 && e->rest > 0) {
        e->rest = e->rest - x87(dt);
        change_pool(health_pools(e), float(-(number(20) / x87(number(9)) * dt)), 0);
    }
    if (e->flags_504 & kUnbeaten) e->vulnerable = 1;
    if (void* const hero = original::cast<void>(e->target.get(), original::kCharacterType)) {
        if (port::virtual_call<int>(hero, 61)) e->hero_time = dt + x87(e->hero_time);
        else if (e->hero_time > 0) e->hero_time = e->hero_time - x87(dt);
    }
    if (health > 0 && e->healing > 0 && e->phase)
        change_pool(health_pools(e), float(-(e->healing_factor * x87(e->healing) * number(11) * dt)), 2);
    update_entity(e, dt);
}

Sabretooth* create_sabretooth(const char* name, const void* source) {
    auto* const e = guest::ptr<Sabretooth>(original::allocate(0x880));
    return e ? construct_sabretooth(e, name, source) : nullptr;
}
Sabretooth* destroy_sabretooth(Sabretooth* e, uint32_t free) {
    set_enemy_tables(e, original::kSabretoothTables);
    destruct_entity(e);
    if (free & 1) zge::operator_delete(e);
    return e;
}
namespace {
addr wolverine(Entity* target) { return guest::to_guest(original::cast<void>(target, original::kWolverineType)); }
bool in_fury(addr hero) { return hero && guest::ref<uint8_t>(hero + 0xf34); }
}
int damage_sabretooth(addr interface, Damage* damage, uint32_t) {
    auto* const e = guest::ptr<Sabretooth>(interface - offsetof(AIEntity, damage_interface));
    if (in_fury(wolverine(e->target.get()))) damage->amount = original::fury_damage() * x87(damage->amount);
    return damage_entity(interface, damage, 0);
}
int ask_sabretooth(Sabretooth* e, uint32_t question) {
    constexpr uint32_t kUnbeaten = 0x800, kIsAngry = 0xed34ce9;
    switch (question) {
    case name_hash(0, "IsFuryMode"): return (e->flags_504 & kUnbeaten) != 0;
    case name_hash(0, "FoeBlockTime"): return e->hero_time > 3;
    case name_hash(0, "GoAggro"): {                        // when the hero is nearly dead
        const addr hero = wolverine(e->target.get());
        if (!hero) return 0;
        void* const health = guest::ptr(hero + 0x28);
        const float now = port::virtual_call<x87>(health, 1, 0);
        return now / port::virtual_call<x87>(health, 2, 0) < 0.25f;
    }
    case kIsAngry: {
        const bool fury = in_fury(wolverine(e->target.get()));
        if (e->flags_504 & kUnbeaten || fury) e->flags_504 |= AIEntity::IgnoresAttacks;
        else e->flags_504 &= ~AIEntity::IgnoresAttacks;
        return 0;
    }
    default: return ask(e, question);
    }
}
x87 slow_motion_of_sabretooth(Sabretooth* e) { return original::slow_motion(e->phase); }

// ---- magic
MagicAttack* construct_magic(MagicAttack* m, AIEntity* owner, uint32_t attack, uint32_t effect, uint32_t director, uint32_t first_director) {
    m->owner = to_ptr(owner);
    m->attack = attack;
    m->effect_name = effect;
    m->table = original::kMagicTable;
    m->director = director;
    m->first_director = first_director;
    return m;
}
LightningAttack* construct_lightning(LightningAttack* l, AIEntity* owner, uint32_t attack, uint32_t effect, uint32_t director) {
    construct_magic(l, owner, attack, effect, director, 0);
    l->table = original::kLightningTable;
    l->cleared_30 = l->cleared_34 = 0;
    l->setting_38 = l->owner->setting(0x97bfefc)->number;
    l->cleared_3c = 0;
    return l;
}
void destruct_magic(MagicAttack* m) { m->table = original::kMagicTable; }
QuakeAttack* construct_quake(QuakeAttack* q, AIEntity* owner, uint32_t attack, uint32_t effect) {
    construct_magic(q, owner, attack, effect, 0, 0);
    q->table = original::kQuakeTable;
    q->state = MagicAttack::Prepares;
    q->interval = q->left = owner->setting(name_hash(0, "SilvSam_QuakeAttackDamageInterval"))->number;
    q->effect = 0;
    return q;
}
QuakeAttack* destroy_quake(QuakeAttack* q, uint32_t free) {
    q->table = original::kQuakeTable;
    original::drop_effect(&q->effect);
    destruct_magic(q);
    if (free & 1) zge::operator_delete(q);
    return q;
}
// Hurts everybody in a flat circle around a place. Who is more than 20 cm higher or lower feels nothing.
void quake(QuakeAttack* q, const Vec* place) {
    AIEntity* const owner = q->owner.get();
    const float radius = find_attack(owner, q->attack)->radius, amount = find_attack(owner, q->attack)->damage;
    struct Pair { addr first, second; };
    struct Box { Vec low, high; };
    Local<Box> box;
    Local<Array<Pair>> near;
    Local<Array<addr>> known;                              // an entity may have several bodies
    for (uint32_t i = 0; i < 4; ++i) {
        const float middle = i < 3 ? (&place->x)[i] : 0;
        box->low[i] = -radius + middle;
        box->high[i] = radius + middle;
    }
    near->room = known->room = kForeignMemory;
    original::find_in_box(guest::to_guest(zge::physics_world()), &*box, &*near);
    Local<Vec> there;                                      // of the one before if somebody has no place
    const uint32_t count = near->count;
    for (uint32_t i = 0; i < count; ++i) {
        void* const entity = entity_of_place(zge::owner_of_collidable(near->items.get()[i].second));
        if (!entity) continue;
        const addr at = guest::to_guest(entity);
        bool again = false;
        for (int32_t k = 0; k < known->count && !again; ++k) again = known->items.get()[k] == at;
        if (again || entity == owner) continue;
        if (const Vec* const p = port::virtual_call<const Vec*>(entity, 13)) there->x = p->x, there->y = p->y, there->z = p->z;
        const x87 x = there->x - x87(place->x), y = there->y - x87(place->y), z = there->z - x87(place->z);
        if (radius * x87(radius) < z * z + y * y + x * x) continue;
        if (absolute(float(place->y - x87(there->y))) > 0.200000003f) continue;
        void* const victim = original::cast<void>(entity, original::kDamageableType);
        if (!victim) continue;
        Local<Damage> damage;
        Local<Impact> impact;
        damage->amount = amount;
        damage->type = 8;
        damage->from = to_ptr(owner);
        damage->impact = to_ptr(&*impact);
        impact->always_1 = 1;
        impact->hit_name = name_hash(0, "HeavyFinish");
        impact->attack_name = name_hash(0, "LightningStrike");
        known->push_back(at);
        port::virtual_call<int>(victim, 0, &*damage, 0);
    }
    if (!(known->room & kForeignMemory)) original::release_physics(known->items.value, (known->room & 0x3fffffff) * 4);
    if (!(near->room & kForeignMemory)) original::release_physics(near->items.value, (near->room & 0x3fffffff) * sizeof(Pair));
}
void start_quake(QuakeAttack* q) {
    if (const Vec* const own = q->owner->call<const Vec*>(13)) q->place.x = own->x, q->place.y = own->y, q->place.z = own->z;
    original::hold_effect(&q->effect, effect_like(q->owner.get(), q->effect_name, q->place));
    quake(q, &q->place);
    q->state = MagicAttack::Runs;
}
void end_quake(QuakeAttack* q) { if (q->effect) original::end_effect(q->effect); }
void update_quake(QuakeAttack* q, float dt) {
    if (q->state != MagicAttack::Runs) return;
    const x87 left = q->left - x87(dt);
    q->left = left;
    if (!(left <= 0)) return;
    q->left = q->interval;
    quake(q, &q->place);
}
} // namespace xmn::world
