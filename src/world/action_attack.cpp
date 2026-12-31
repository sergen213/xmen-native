// Tasks that hit: with a weapon that shoots, and with the hands.
#include "world/anim_object.h"
#include "world/ai_task.h"
#include "world/actions.h"
#include "world/weapons.h"
#include "world/entity.h"
#include "world/places.h"
#include "world/sights.h"
#include "world/teams.h"
#include <bit>
#include <cstring>

namespace xmn::world {
using zge::name_hash;
namespace {
bool finished(AIEntity* entity) { return original::animation_finished(entity->model()); }
void set_vulnerable(AIEntity* entity, Event* e) {
    const uint8_t kind = static_cast<AnimationEvent*>(e)->kind;
    if (kind <= 1) entity->vulnerable = kind + 1;
}
}

// ---- RangedAttack
int RangedAttackAction::start(RangedAttackAction* self, AIEntity* entity, RangedTask* data) {
    entity->tasks->look_at_target(2);
    entity->tasks->aim(entity);
    self->fired = 0;
    self->cleared_0c = 0;
    entity->flags_510 &= ~2u;
    self->data = to_ptr(data);
    self->attack = data->kind;
    self->stance = data->stance;
    self->weapon = data->weapon;
    entity->call<void>(48, self->attack);
    set_direction(entity, find_attack(entity, self->attack)->direction);
    if (entity->flies()) self->pause = 1;
    return 1;
}
int RangedAttackAction::update(RangedAttackAction* self, AIEntity* entity, float dt) {
    TaskRunner* const tasks = entity->tasks.get();
    tasks->aim(entity);
    const bool moves = tasks->own_mover() != nullptr;
    if (!self->turned) {
        self->turned = 1;
        if (!moves) {
            self->turned = turn_toward_target(entity, &self->turning, 2, 1, dt);
            if (!self->turned) return 0;
        }
        const AttackInfo* const info = find_attack(entity, self->attack);
        void* const animation = info ? guest::ptr(info->animation_data) : nullptr;
        const bool same_stance = entity->stance == self->stance;
        entity->play(animation, same_stance ? 0.1f : 0.150000006f, 4, moves ? 0 : original::kAnimationEvent);
        if (!same_stance) entity->stance = self->stance;
        return 0;
    }
    if (!moves) turn_toward_target(entity, &self->turning, 2, 0, dt);
    Weapon* const weapon = guest::ptr<Weapon>(self->weapon);
    if (!has_free_shot(team_manager(), entity)) {
        weapon->stop_shooting();
        return 1;
    }
    if (!self->fired) {
        const uint32_t mode = self->data->shoot_mode;
        void* const target = entity->target.get();
        if (mode == 0 || mode == 2) weapon->start_shooting(target);
        else if (mode != 3) weapon->shoot(target);         // 3: the animation says when
        self->fired = 1;
    } else {
        const bool done = finished(entity);
        const bool over = weapon->kind == 1 || !weapon->still_fires() ? done : false;
        if (over || !weapon->count) {
            if (!weapon->count) add_task(tasks, Task::Reload, nullptr);
            return 1;
        }
        if (done) return 1;
    }
    if (entity->flies()) {
        self->pause = self->pause - x87(dt);
        if (self->pause < 0) return 1;
    }
    return !step_is_free(entity, dt);
}
int RangedAttackAction::end(Action*, AIEntity* entity) {
    TaskRunner* const tasks = entity->tasks.get();
    entity->flags_510 |= 2;
    entity->blended_animation = 0;
    tasks->stop_looking(0.1f);
    return 1;
}
int RangedAttackAction::event(RangedAttackAction* self, AIEntity* entity, Event* e) {
    if (e->name() != name_hash(0, "AnimAttackCheck")) return 0;
    const uint8_t kind = static_cast<AnimationEvent*>(e)->kind;
    if (kind <= 6 && !(kind & 1) && self->data->shoot_mode == 3) guest::ptr<Weapon>(self->weapon)->shoot(entity->target.get());
    return 0;
}

// ---- MeleeAttack
namespace {
constexpr uint32_t kTeamQuestion = 0x17b87cd, kWasHit = 0x17b87b1, kPushQuestion = 0x17b87b4, kExchangeQuestion = 0x17b87b3; // to other entities
// Parameters of the force on a victim.
struct Push { uint32_t unknown_00[4]; Vec force; uint32_t unknown_20[8]; int32_t always_minus_1; uint32_t unknown_44[3]; };
static_assert(sizeof(Push) == 0x50 && offsetof(Push, always_minus_1) == 0x40);
struct HitEffect {
    addr effect;
    Ptr<const Vec> place;
    uint32_t unknown_08, unknown_0c, material, blocked;
    addr attacker, victim;                                 // figures
};
static_assert(sizeof(HitEffect) == 0x20);

struct AttackCollision : EntityEvent { uint32_t unknown_0c; Vec place; };
static_assert(offsetof(AttackCollision, place) == 0x10);
uint32_t hit_name(const MeleeAttackAction* self) { return self->info && self->info->hit_name ? self->info->hit_name : self->attack; }
bool ask(void* character, uint32_t slot, AIEntity* entity) { return character && port::virtual_call<int>(character, slot, entity); }

void show_hit(MeleeAttackAction* self, AIEntity* entity, Entity* other, const Vec* place, bool blocked) {
    const addr effects[2] = {self->info->hit_effect.get(), self->info->hit_effect_2.get()};
    for (const addr effect : effects) {
        if (!effect || !entity->definition->effects) continue;
        Local<HitEffect> hit;
        hit->effect = effect;
        hit->place = to_ptr(place);
        hit->blocked = blocked;
        hit->material = port::virtual_call<uint32_t>(other, 5);
        hit->attacker = entity->model();
        hit->victim = port::virtual_call<addr>(other, 6);
        original::play_hit_effect(entity->definition->effects, &*hit, 1);
    }
}
void damage_victim(const AttackInfo* info, uint32_t hit, uint32_t breaks_blocks, AIEntity* entity, Entity* other, void* victim) {
    const Vec& here = entity->position();
    Local<Damage> damage;
    Local<Impact> impact;
    Local<Push> push;
    Local<Vec> direction;
    damage->amount = info->damage;
    damage->type = info->damage_type;
    damage->from = to_ptr(entity);
    damage->impact = to_ptr(&*impact);
    impact->animation = {info->impact_animation ? info->impact_animation : text::kImpactLight.at};
    impact->death_animation = {info->death_animation ? info->death_animation : text::kDeathLight.at};
    impact->always_3 = 3;
    impact->always_1 = 1;
    impact->severe_damage = info->severe_damage;
    push->always_minus_1 = -1;
    if (info->push > 0) {
        Local<Vec> middle;
        original::middle_of(other, &*middle);
        *direction = difference(*middle, here);
        if (squared_zyx(direction->x, direction->y, direction->z) != 0) normalize(*direction);
        push->force = scaled(*direction, info->push);
        damage->push = guest::to_guest(&*push);
    }
    impact->hit_name = hit;
    impact->attack_name = info->move;
    impact->breaks_blocks = breaks_blocks;
    port::virtual_call<void>(victim, 0, &*damage, 0);
    if (info->tells_victim) port::virtual_call<void>(other, 8, kWasHit, entity);
    if (info->asks_victim) port::virtual_call<void>(other, 8, kPushQuestion, &*direction);
}
// The entity's own hand or foot met something.
void meet(MeleeAttackAction* self, AIEntity* entity, AttackCollision* e) {
    if (self->first_touch == 1) {
        self->first_touch = 2;
        return;
    }
    const AttackInfo* const info = self->info.get();
    if (self->over || !self->started || self->hits >= info->most_hits || self->refused) return;
    Entity* const other = e->other.get();
    if (!MeleeAttackAction::may_hit(self, other, entity->target.get())) return;
    void* const character = original::cast<void>(other, original::kCharacterType);
    void* const victim = original::cast<void>(other, original::kDamageableType);
    port::Temporary<uint32_t> team;
    *team = 2;
    port::virtual_call<void>(other, 8, kTeamQuestion, &*team);
    const bool dodges = victim && ask(character, 60, entity);
    if (!victim || dodges || *team == entity->team) {
        const addr effects = entity->definition->effects;
        if (ask(character, 60, entity) && effects)
            original::play_blocked_effect(effects, info->blocked_effect, &e->place, 0, port::virtual_call<uint32_t>(other, 5), 2);
        return;
    }
    damage_victim(info, hit_name(self), info->breaks_blocks, entity, other, victim);
    const AIEntity* const other_enemy = original::cast<AIEntity>(other, original::kAIEntityType);
    const bool blocked = (character && port::virtual_call<int>(character, 61)) || (other_enemy && other_enemy->blocking == 1);
    if (blocked && info->blocked_value) {
        struct Value { uint32_t value, unknown_4, unknown_8; };
        struct Command { uint32_t name; Ptr<Value> value; };
        port::Temporary<Value> value;
        port::Temporary<Command> command;
        value->value = info->blocked_value;
        command->name = 0x232e095;
        command->value = to_ptr(&*value);
        entity->message(0xdc2d6b5, &*command);
    }
    show_hit(self, entity, other, &e->place, blocked);
    entity->call<void>(53, hit_name(self));
    self->victims[self->hits % 3] = to_ptr(other);
    ++self->hits;
}
}
void MeleeAttackAction::prepare() {
    started = 0, time = 0, cleared_0c = 0, over = refused = 0, sets_flag_80 = 1, combo = 0;
    attack = exchange_done = exchange = past_turning = cleared_44 = 0;
    info = {};
    starts_at_half = 0;
    turned = 0;
    turning = AIEntity::NotTurning;
}
int MeleeAttackAction::start(MeleeAttackAction* self, AIEntity* entity, AttackTask* data) {
    entity->turn_direction = uint32_t(Direction::None);
    self->attack = data->kind;
    AttackInfo* const info = find_attack(entity, self->attack);
    self->info = to_ptr(info);
    set_direction(entity, info->direction);
    self->exchange = info->exchange;
    if (data->detail == name_hash(0, "Combo")) self->combo = 1;
    self->recovery_time = info->recovery_time;
    entity->vulnerable = 0;
    self->past_turning = self->cleared_44 = 0;
    entity->call<void>(50, self->attack);
    self->first_touch = info->starts_loud != 0;
    if (info->starts_loud) original::play_sound(info->start_sound, world::voice_place(entity, entity->voice_bone), 0, 0, 1);
    self->starts_at_half = 0.5f;
    return 1;
}
int MeleeAttackAction::update(MeleeAttackAction* self, AIEntity* entity, float dt) {
    const bool moves = entity->tasks->own_mover() != nullptr;
    void* const target = entity->target.get();
    const AttackInfo* const info = self->info.get();
    if (!target) {
        if (!self->started) self->over = 1;
    } else if (info->turns_first && !moves) {
        if (!self->turned) {
            self->turned = turn_toward_target(entity, &self->turning, 2, 1, dt);
            if (!self->turned) return 0;
        } else if (info->turns_always) turn_toward_target(entity, &self->turning, 2, 0, dt);
    }
    self->past_turning = 1;
    if (self->exchange_done) {                             // both played one animation together
        const addr voices = info->hit_effect.get();
        const Vec* const place = world::voice_place(entity, entity->voice_bone);
        if (voices && target)                              // without a target the original calls through address 0
            if (void* const voice = world::named_voice(guest::ptr(voices), port::virtual_call<uint32_t>(target, 10), name_hash(0, "Default"))) original::play_sound(voice, place, 0, 0, 1);
        entity->call<void>(55, self->attack);
        Local<Event> e;
        e->table = original::kExchangeDoneEvent;
        runner_event(entity->tasks.get(), entity, &*e);
        end_event(reinterpret_cast<Event*>(&*e));
        return 1;
    }
    if (self->over) return 1;
    if (void* const character = original::cast<void>(target, original::kCharacterType))
        if (!port::virtual_call<int>(character, 56, entity, self->attack)) self->refused = 1;
    const Vec& here = entity->position();
    if (!self->started) {
        Local<AttackNotice> question;
        question->attacker = to_ptr(entity);
        question->hit_name = info->hit_name;
        port::virtual_call<void>(target, 8, kExchangeQuestion, &*question);
        void* animation = guest::ptr(info->animation_data);
        if (!animation && self->exchange) {
            Local<Vec> local;
            const Vec& seen = *target_local_direction(target_manager(), &*local, entity, entity->target.get());
            const x87 angle = degrees_between(seen.x, seen.z);
            const char* const side = angle >= 45 && angle <= 135 ? ".right" : angle <= -45 && angle >= -135 ? ".left" : ".front";
            animation = original::find_animation(name_hash(info->move, side));
        }
        self->time = original::animation_length(animation);
        self->hits = 0;
        if (self->sets_flag_80) entity->flags_510 |= 0x80;
        else entity->flags_510 &= ~0x80u;
        if (self->exchange) entity->call<void>(108, animation, info->blend, 4, 0, 0, self->exchange);
        else entity->play(animation, info->blend, 4);
        self->started = 1;
        self->cleared_0c = 0;
        if (info->counterable) entity->flags_504 |= 1;
        else entity->flags_504 &= ~1u;
        Local<Vec> place;
        *place = entity->position();
        original::play_sound(self->info->voice, &*place, 0, 0, 1);
        return 0;
    }
    if (entity->target && info->turns_always) {
        Local<Vec> middle;
        original::middle_of(entity->target.get(), &*middle);
        Vec direction = difference(*middle, here);
        if (is_nowhere(direction)) direction = {0, 0, 1, 0};
        else normalize(direction);
        look_along(entity, direction);
    }
    self->time = self->time - x87(dt);
    if (entity->definition->name == name_hash(0, "GiaSent")) return original::part_finished(entity->model(), name_hash(0, "UpperBody")) != 0;
    return finished(entity);
}
int MeleeAttackAction::end(MeleeAttackAction*, AIEntity* entity) {
    entity->vulnerable = 0;
    return 1;
}
int MeleeAttackAction::event(MeleeAttackAction* self, AIEntity* entity, Event* e) {
    switch (e->name()) {
    case name_hash(0, "DAMAGED"): self->over = 1; break;
    case name_hash(0, "ContinueCombo"):
        if (self->combo) entity->tasks->finish();
        break;
    case name_hash(0, "AnimVulnerableCheck"): set_vulnerable(entity, e); break;
    case name_hash(0, "AnimAttackCheck"): {
        const uint8_t kind = static_cast<AnimationEvent*>(e)->kind;
        if (kind > 9) break;
        const uint32_t name = hit_name(self);
        if (kind & 1) self->hits = 0;
        entity->call<void>(kind & 1 ? 57 : 56, name);      // the hand becomes a weapon, and is none again
        break;
    }
    case name_hash(0, "AttackCollision"): meet(self, entity, static_cast<AttackCollision*>(e)); break;
    default: break;
    }
    return 0;
}
// Looks at more than the three it can remember when there were more hits, like the original.
int MeleeAttackAction::has_hit(MeleeAttackAction* self, Entity* other) {
    for (uint32_t i = 0; i < self->hits; ++i)
        if ((&self->victims[0])[i].get() == other) return 1;
    return 0;
}

// ---- MeleeAttackContinuous: a way in, a loop that lasts until the attack is called off, and a way out
void MeleeAttackContinuousAction::play(MeleeAttackContinuousAction* self, AIEntity* entity, const char* part) {
    void* const animation = original::find_animation(name_hash(self->info->move, part));
    self->time = original::animation_length(animation);
    if (self->sets_flag_80) entity->flags_510 |= 0x80;
    else entity->flags_510 &= ~0x80u;
    if (self->exchange) entity->call<void>(108, animation, 0.1f, 4, 0, 0, self->exchange);
    else entity->play(animation, 0.1f, 4);
}
int MeleeAttackContinuousAction::start(MeleeAttackContinuousAction* self, AIEntity* entity, AttackTask* data) {
    entity->turn_direction = uint32_t(Direction::None);
    self->attack = data->kind;
    self->info = to_ptr(find_attack(entity, self->attack));
    return 1;
}
int MeleeAttackContinuousAction::update(MeleeAttackContinuousAction* self, AIEntity* entity, float dt) {
    const bool moves = entity->tasks->own_mover() != nullptr;
    if (!entity->target) {
        if (!self->started) self->over = 1;
    } else if (self->info->turns_first && !moves) {
        if (!self->turned) {
            self->turned = turn_toward_target(entity, &self->turning, 2, 1, dt);
            if (!self->turned) return 0;
        } else if (self->info->turns_always) turn_toward_target(entity, &self->turning, 2, 1, dt);
    }
    if (self->over) {
        entity->call<void>(52, self->attack, 1);
        Local<Event> e;
        e->table = original::kAttackCancelledEvent;
        runner_event(entity->tasks.get(), entity, &*e);
        end_event(reinterpret_cast<Event*>(&*e));
        return 1;
    }
    if (!self->started) {
        Local<AttackNotice> question;
        std::memset(static_cast<void*>(&*question), 0, sizeof(AttackNotice));
        question->attacker = to_ptr(entity);
        question->hit_name = self->attack;
        port::virtual_call<void>(entity->target.get(), 8, kExchangeQuestion, &*question);
        play(self, entity, ".start");
        self->started = 1;
        return 0;
    }
    if (entity->target && self->info->turns_always) {
        Local<Vec> middle;
        original::middle_of(entity->target.get(), &*middle);
        Vec direction = difference(*middle, entity->position());
        if (is_nowhere(direction)) direction = {0, 0, 1, 0};
        else normalize(direction);
        look_along(entity, direction);
    }
    if (self->looping) return 0;
    const x87 left = self->time - x87(dt);
    self->time = float(left);
    if (left <= std::bit_cast<float>(self->info->end_blend)) {   // the field holds a number
        self->looping = 1;
        play(self, entity, ".loop");
        Local<Vec> middle;
        original::middle_of(entity, &*middle);
        original::play_sound(self->info->voice, &*middle, 0, 0, 1);
    }
    return 0;
}
// The way out is played by a task of its own.
int MeleeAttackContinuousAction::end(MeleeAttackContinuousAction* self, AIEntity* entity) {
    PlayTask* const way_out = new_play_task(name_hash(self->info->move, ".end"), 0, 1, 0.1f);
    add_task(entity->tasks.get(), Task::Evade, way_out);
    release_task(way_out);
    const uint8_t kind = self->last_mark == 2 ? 3 : self->last_mark == 4 ? 5 : self->last_mark == 6 ? 7 : 1;
    entity->call<void>(46, kind, entity->animation_time);
    entity->vulnerable = 0;
    return 1;
}
int MeleeAttackContinuousAction::event(MeleeAttackContinuousAction* self, AIEntity* entity, Event* e) {
    const uint32_t hit = self->info && self->info->hit_name ? self->info->hit_name : self->attack;
    if (e->name() == name_hash(0, "AnimAttackCheck")) {
        const uint8_t kind = static_cast<AnimationEvent*>(e)->kind;
        if (kind > 7) return 0;
        entity->call<void>(kind & 1 ? 57 : 56, hit);
        if (!(kind & 1)) self->last_mark = kind;
        return 0;
    }
    if (e->name() != name_hash(0, "AttackCollision") || !self->started || self->over) return 0;
    Entity* const other = static_cast<EntityEvent*>(e)->other.get();
    void* const character = original::cast<void>(other, original::kCharacterType);
    void* const victim = original::cast<void>(other, original::kDamageableType);
    if (!victim || ask(character, 60, entity)) return 0;
    damage_victim(self->info.get(), hit, 0, entity, other, victim);
    entity->call<void>(53, hit);
    return 0;
}
// The last hit is kept for the target.
int MeleeAttackAction::may_hit(MeleeAttackAction* self, Entity* other, Entity* target) {
    if (has_hit(self, other)) return 0;
    return self->hits + 1 < self->info->most_hits || other == target || has_hit(self, target);
}
} // namespace xmn::world
