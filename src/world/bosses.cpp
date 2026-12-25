#include "world/bosses.h"
#include "world/behavior_tree.h"
#include "world/definitions.h"
#include "world/task_runner.h"
#include "world/teams.h"
#include "world/weapons_ray.h"

namespace xmn::world {
using zge::name_hash;
namespace {
constexpr uint32_t kStrength = 3;                          // pool of what an attack costs
// The class has eight virtual tables: its own and those of the interfaces inside it.
void set_tables(AIEntity* e, const addr (&tables)[8]) {
    static constexpr uint32_t kPlaces[] = {0, 0x70, 0x74, 0x78, 0x4b0, 0x4b4, 0x4b8, 0x4bc};
    for (uint32_t i = 0; i < 8; ++i) guest::ref<addr>(guest::to_guest(e) + kPlaces[i]) = tables[i];
}
void set_multiman_tables(AIEntity* e) { set_tables(e, original::kMultiManTables); }
addr pools_of(AIEntity* e) { return port::virtual_call<addr>(&e->damage_interface, 9); }
bool is_dead(AIEntity* e) { return port::virtual_call<int>(&e->damage_interface, 5) != 0; }
bool is_split(AIEntity* e) { return e->call<int>(35) == 2 && !(e->flags_504 & AIEntity::HasSplit); }
void change_pool(addr pools, float by, uint32_t which) { port::virtual_call<void>(guest::ptr(pools), 16, by, which); }
// For all others of his team, which may change while they are told.
template <class F> void each_copy(AIEntity* self, F f) {
    Team* const team = team_of(team_manager(), self);
    for (int32_t i = 0; i < team->count; ++i) if (AIEntity* const e = team_member(team, i); e != self) f(e);
}
bool tire(AIEntity* e, uint32_t attack) {
    if (!is_split(e)) return false;
    if (original::pool_is_empty(pools_of(e), kStrength) || !attack) return false;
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
    original::open_pool(&copy->pools, 1, 0);
}

// ---- MultiMan
AIEntity* construct_multiman(AIEntity* e, const char* name, const void* source) {
    original::construct_enemy(e, name, source);
    set_multiman_tables(e);
    e->death_animation = original::own_animation(e, text::kDeathLight);
    if (e->definition->body == AIDefinition::Boss) {
        light_guns(e, 0, 0);
        e->behaviors->mask |= 0x80;
    }
    return e;
}
AIEntity* create_multiman(const char* name, const void* source) { return construct_multiman(guest::ptr<AIEntity>(original::allocate(0x860)), name, source); }
AIEntity* destroy_multiman(AIEntity* e, uint32_t free) {
    set_multiman_tables(e);
    original::destruct_enemy(e);
    if (free & 1) zge::operator_delete(e);
    return e;
}
uint32_t multiman_type(AIEntity*) { return original::multiman_type(); }
void update_multiman(AIEntity* e, float dt) {
    if (e->call<int>(35) == 2) {
        if (!(e->flags_504 & AIEntity::HasSplit) && !original::pool_is_empty(pools_of(e), kStrength)) {
            float cost = 0;
            if (const Setting* const s = e->setting(name_hash(0, "FatiguePerSec"))) cost = s->number;
            change_pool(pools_of(e), float(dt * x87(cost)), kStrength);
        }
        original::show_wounds(guest::ref<float>(pools_of(e) + 0xe8));
    }
    original::update_enemy(e, dt);
}
void despawn_multiman(AIEntity* e, int now) {
    if (e->call<int>(35) == 2) {
        each_copy(e, [&](AIEntity* copy) { copy->despawn(now); });
        e->flags_504 &= ~AIEntity::HasSplit;
    }
    original::despawn_enemy(e, now);
}
void end_multiman(AIEntity* e) {
    if (e->call<int>(35) == 2) {
        each_copy(e, call_copy_back);
        e->flags_504 &= ~AIEntity::HasSplit;
    } else if (!e->call<int>(35)) original::send_script_message(0x429c584, e);
    original::end_enemy(e);
}
void tire_multiman(AIEntity* e, uint32_t attack) { tire(e, attack); }
void tire_multiman_and_drop(AIEntity* e, uint32_t attack) { if (tire(e, attack)) e->call<void>(64, 0, 0); }
void choose_multiman_phase(AIEntity* e) {
    constexpr uint32_t kPhase1 = 0x80, kPhase2 = 0x100, kPhase3 = 0x200;
    const uint32_t phase = original::phase_of_pool(pools_of(e), 0);
    uint32_t& mask = e->behaviors->mask;
    switch (phase) {
    case 0: mask = (mask | kPhase1) & ~kPhase2; break;
    case 1: mask = (mask & ~(kPhase1 | kPhase3)) | kPhase2; break;
    case 2: mask = (mask & ~kPhase2) | kPhase3; break;
    }
}
void multiman_pool_event(void* damageable, uint32_t, uint32_t what) {
    auto* const e = static_cast<AIEntity*>(original::dynamic_cast_to(damageable, 0, original::kDamageableType, original::kMultiManType, 0));
    if (e->call<int>(35) != 2) return;
    if (what == 0) reabsorb_copies(e);
    else if (what == 2 && !original::pool_is_empty(pools_of(e), kStrength)) original::send_script_message(0xb98b3b4, e);
}
int damage_multiman(addr self, const Damage* damage, uint32_t unknown) {
    AIEntity* const e = guest::ptr<AIEntity>(self - offsetof(AIEntity, damage_interface));
    if (e->call<int>(35) && e->call<int>(35) != 2) return 0;
    const float health = port::virtual_call<float>(guest::ptr(self), 1, 0);
    const int result = original::damage_enemy(self, damage, unknown);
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
            port::virtual_call<int>(interface, 0, &*deadly, unknown);
        } else change_pool(pools_of(boss), amount, 0);
    }
    return result;
}

// ---- Sabretooth
Sabretooth* construct_sabretooth(Sabretooth* e, const char* name, const void* source) {
    original::construct_enemy(e, name, source);
    e->flags_504 |= 8;
    set_tables(e, original::kSabretoothTables);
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
    original::reset_enemy(e);
}
void update_sabretooth(Sabretooth* e, float dt) {
    void* const interface = &e->damage_interface;
    const float health = port::virtual_call<float>(interface, 1, 0);
    const x87 percent = health / port::virtual_call<x87>(interface, 2, 0) * 100;
    const auto number = original::sabretooth_number;
    constexpr uint32_t kUnbeaten = 0x800;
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
        else original::heal_sabretooth(e, number(i * 2 - 2), number(i * 2), float(percent), number(14 + i), number(i * 2 - 1), dt);
    } else if (phase == 7 && e->rest > 0) {
        e->rest = e->rest - x87(dt);
        change_pool(guest::to_guest(&e->pools), float(-(number(20) / x87(number(9)) * dt)), 0);
    }
    if (e->flags_504 & kUnbeaten) e->vulnerable = 1;
    if (void* const hero = original::cast<void>(e->target.get(), original::kCharacterType)) {
        if (port::virtual_call<int>(hero, 61)) e->hero_time = dt + x87(e->hero_time);
        else if (e->hero_time > 0) e->hero_time = e->hero_time - x87(dt);
    }
    if (health > 0 && e->healing > 0 && e->phase)
        change_pool(guest::to_guest(&e->pools), float(-(e->healing_factor * x87(e->healing) * number(11) * dt)), 2);
    original::update_enemy(e, dt);
}

// ---- magic
MagicAttack* construct_magic(MagicAttack* m, AIEntity* owner, uint32_t attack, uint32_t effect, uint32_t unknown_10, uint32_t unknown_14) {
    m->owner = to_ptr(owner);
    m->attack = attack;
    m->effect_name = effect;
    m->table = original::kMagicTable;
    m->unknown_10 = unknown_10;
    m->unknown_14 = unknown_14;
    return m;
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
    const addr broad_phase = guest::ref<addr>(guest::to_guest(original::physics_world()) + 0x64);
    port::virtual_call<void>(guest::ptr(broad_phase), 10, &*box, &*near);
    Local<Vec> there;                                      // of the one before if somebody has no place
    const uint32_t count = near->count;
    for (uint32_t i = 0; i < count; ++i) {
        void* const entity = original::entity_of_body(original::entity_of_hit_body(near->items.get()[i].second));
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
        impact->unknown_40 = 1;
        impact->hit_name = name_hash(0, "HeavyFinish");
        impact->unknown_4c = name_hash(0, "LightningStrike");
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
