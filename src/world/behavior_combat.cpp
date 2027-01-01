#include "world/behaviors.h"
#include "world/behavior_tree.h"
#include "zge/properties.h"
#include "world/entity.h"
#include "world/entity_life.h"
#include "world/places.h"
#include "world/sights.h"
#include "world/teams.h"

namespace xmn::world {
using zge::name_hash;
namespace {
struct Character;                                          // the player's characters: src/heroes
Character* target_character(AIEntity* owner) { return original::cast<Character>(owner->target.get(), original::kCharacterType); }
constexpr uint32_t kOccupied = 5, kStance = 4, kPurpose = 6; // bytes of the properties of a cover place
bool occupied(const CoverPlace* p) { return p->properties.get()[kOccupied] & 1; }
void occupy(const CoverPlace* p, bool on) { p->properties.get()[kOccupied] = on; }
CoverNode* first_cover_place() { return cover_places(ai_places())->get(); }
constexpr float kNearPlace = 0.260100007f;                 // 0.51 squared
uint32_t attack_animation(AIEntity* owner, uint32_t attack, uint32_t otherwise) {
    const AttackInfo* const info = find_attack(owner, attack);
    return info ? info->name : otherwise;
}
}

// ---- conditions of simple classes
int combat_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    AIEntity* const owner = tree->owner.get();
    return owner->target && owner->sight()->flags & TargetInfo::Fighting ? common_condition(tree, s, node) : 0;
}
int attack_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    return common_condition(tree, s, node) ? (tree->owner->sight()->flags & TargetInfo::Aware) != 0 : 0;
}
int attack_object_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    return common_condition(tree, s, node) && original::cast<void>(tree->owner->target.get(), original::kTargetableDestructibleType);
}
// Only against a hero that is not recoiling. It does not ask the settings of the node.
int not_foe_recoiling_condition(BehaviorTree* tree, BehaviorSettings*, uint32_t) {
    Character* const hero = target_character(tree->owner.get());
    return hero && port::virtual_call<uint32_t>(hero, 64) == 0;
}

// ---- AdvanceToCover
namespace {
struct ToCover : Behavior { uint32_t unknown_34[3]; Vec to; Ptr<CoverNode> cover; uint32_t standing, unknown_58[2]; Vec last; };
static_assert(offsetof(ToCover, cover) == 0x50 && offsetof(ToCover, last) == 0x60);
// Room for a step, and no ally in front.
bool way_is_clear(AIEntity* owner) {
    const auto& reach = original::reach(uint32_t(Direction::Forward));
    float distance = reach.distance;
    if (!owner->definition->movement) distance = distance * x87(0.333333343f);
    if (!has_room(owner, reach.degrees, distance)) return false;
    AIEntity* const ally = ally_in_front(team_of(team_manager(), owner), owner, 1);
    if (ally) owner->ally_in_the_way = to_ptr(ally);
    return !ally;
}
}
int advance_to_cover_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    return tree->owner->sight()->flags & TargetInfo::Aware ? common_condition(tree, s, node) : 0;
}
int advance_to_cover_can_start(Behavior* behavior, BehaviorTree* tree, float dt) {
    ToCover* const self = static_cast<ToCover*>(behavior);
    AIEntity* const owner = self->owner.get();
    if (int32_t(self->standing) > 60) {
        self->record->delay = 2.5f;
        self->standing = 0;
        return 0;
    }
    if (owner->no_cover_time > 0) return 0;
    if (self->task && (self->task->status == Status::Failed || self->task->status == Status::Done)) {
        self->record->delay = 5;
        return 0;
    }
    if (self->cover) {
        if (!occupied(self->cover->place.get())) return way_is_clear(owner);
        self->cover = {};
        return 0;
    }
    if (!behavior_can_start(self, tree, dt)) return 0;
    CoverNode* node = first_cover_place();
    const Vec here = owner->position(), there = position_of(owner->target.get());
    const float between = target_distance(target_manager(), owner, owner->target.get());
    const BehaviorSettings* const s = self->settings.get();
    float best = 3.40282347e+38f;
    bool found = false;
    for (; node; node = node->next.get()) {
        const CoverPlace* const place = node->place.get();
        if (occupied(place)) continue;
        const Vec& p = place->position;
        const x87 leash = s->leash != 0 ? s->leash : 10;
        const x87 dx = p.x - x87(here.x), dz = p.z - x87(here.z);
        const float dy = p.y - x87(here.y);
        const float distance = dz * dz + dx * dx + x87(dy) * dy;
        if (!(distance < leash * leash) || distance <= kNearPlace || dy <= -2 || !(dy < 2) || !(distance < best)) continue;
        // Nearer to us than to the target, and between both.
        const float to_target = squared_zyx(p.x - x87(there.x), p.y - x87(there.y), p.z - x87(there.z));
        const x87 most = x87(between) * between;
        if (to_target <= distance || most <= distance || most <= to_target || to_target <= x87(s->min_range) * s->min_range) continue;
        best = distance;
        self->to.x = p.x, self->to.y = p.y, self->to.z = p.z;
        self->cover = to_ptr(node);
        found = true;
    }
    return found && way_is_clear(owner);
}
int set_director_set_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t) {
    tree->owner->call<void>(125, s->play_director_set, s->stop_director_set);
    return 0;
}
// Walks to a place of the level: where the bomb is, or a place of this name.
int set_move_to_point_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    constexpr uint32_t kBombLocation = 0xb02d48e, kPlaceClass = 0xea778d4;
    AIEntity* const owner = tree->owner.get();
    if (s->ex_data == kBombLocation) {
        Local<Vec> place;
        if (original::bomb_location(&*place)) owner->call<void>(38, &*place);
    } else if (s->ex_data) {
        if (zge::ScenePoint* const place = zge::place_of_name(kPlaceClass, s->ex_data)) owner->call<void>(38, place);
    }
    count_use(tree->nodes.get(), owner, int32_t(node));
    return 0;
}
void advance_to_cover_start(Behavior* behavior, BehaviorTree* tree, float dt) {
    ToCover* const self = static_cast<ToCover*>(behavior);
    behavior_start(self, tree, dt);
    AIEntity* const owner = self->owner.get();
    name_text(owner);
    TaskRunner* const tasks = owner->tasks.get();
    const Vec here = owner->position();
    if (MoveTask* const t = static_cast<MoveTask*>(self->task.get())) {
        copy_place(t->from, here);
        t->to = self->to;
    } else self->replace(new_move_task(self->to, false, here, owner->combat_animation(text::kAdvance)));
    add_task(tasks, Task::MoveToPoint, self->task.get());
}
void advance_to_cover_update(Behavior* behavior, BehaviorTree*, float) {
    ToCover* const self = static_cast<ToCover*>(behavior);
    const Vec& here = self->owner->position();
    Vec& last = self->last;
    if (root(squared_zyx(last.x - x87(here.x), last.y - x87(here.y), last.z - x87(here.z))) < 1) { ++self->standing; return; }
    copy_place(last, here);
    self->standing = 0;
}
void advance_to_cover_finish(Behavior* self) {
    self->restart_delay();
    if (self->task && (self->task->status == Status::Failed || self->task->status == Status::Done) && near_zero(self->settings->delay_time)) self->record->delay = 5;
}

// ---- Ambush
namespace { struct Ambush : Behavior { Ptr<CoverNode> cover; }; }
int ambush_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    if (!common_condition(tree, s, node) || !tree->owner->target) return 0;
    return !(tree->owner->sight()->flags & TargetInfo::LineOfSight);
}
int ambush_can_start(Behavior* behavior, BehaviorTree* tree, float dt) {
    Ambush* const self = static_cast<Ambush*>(behavior);
    if (!behavior_can_start(self, tree, dt) || self->owner->no_cover_time > 0) return 0;
    const Vec here = self->owner->position();
    const auto distance_to = [&](const CoverPlace* p) { return root(squared_zyx(p->position.x - x87(here.x), p->position.y - x87(here.y), p->position.z - x87(here.z))); };
    if (self->cover) {
        const CoverPlace* const place = self->cover->place.get();
        if (distance_to(place) < 0.50999999f) { occupy(place, true); return 1; }
        if (!occupied(place)) return 1;
        self->cover = {};
        return 0;
    }
    float best = 3.40282347e+38f;
    for (CoverNode* node = first_cover_place(); node; node = node->next.get()) {
        const CoverPlace* const place = node->place.get();
        if (place->properties.get()[kPurpose] != 1 || occupied(place)) continue;
        const x87 distance = distance_to(place);
        if (distance > 5 || distance > best) continue;
        best = distance;
        self->cover = to_ptr(node);
    }
    return bool(self->cover);
}
void ambush_start(Behavior* behavior, BehaviorTree* tree, float dt) {
    Ambush* const self = static_cast<Ambush*>(behavior);
    behavior_start(self, tree, dt);
    AIEntity* const owner = self->owner.get();
    TaskRunner* const tasks = owner->tasks.get();
    const CoverPlace* const place = self->cover->place.get();
    const Vec here = owner->position();
    if (MoveTask* const t = static_cast<MoveTask*>(self->task.get())) {
        copy_place(t->from, here);
        t->to = place->position;
    } else {
        const uint32_t advance = owner->combat_animation(text::kAdvance);
        const uint32_t fire = owner->combat_animation(place->properties.get()[kStance] == 1 ? text::kKneelShoot : text::kBurstFire);
        self->replace(new_move_task(place->position, false, here, advance, 0, 0, fire));
    }
    add_task(tasks, Task::Ambush, self->task.get());
}
void ambush_end(Behavior* behavior) {
    Ambush* const self = static_cast<Ambush*>(behavior);
    if (self->owner->flags_508 & AIEntity::Unknown508_4 || !self->cover) return;
    const Vec& here = self->owner->position();
    const CoverPlace* const place = self->cover->place.get();
    const Vec& p = place->position;
    if (root(squared_zyx(float(p.x - x87(here.x)), float(p.y - x87(here.y)), p.z - x87(here.z))) < 0.50999999f) occupy(place, false);
}

// ---- Blocking
namespace {
struct Blocking : Behavior { Ptr<ReactionSet> reactions; };
constexpr uint32_t kMaskOfBlocking = 0xe040;               // MaskKeyBlocking, Evade, Counter and one without a known name
void allow_blocking(AIEntity* owner) {
    owner->flags_504 |= AIEntity::MayMove20;
    owner->blocking = 0;
    owner->behaviors->mask |= kMaskOfBlocking;
}
}
int blocking_running(Behavior* behavior) {
    Blocking* const self = static_cast<Blocking*>(behavior);
    if (!self->task) return 0;
    if (self->task->status == Status::Running) return 1;
    if (self->task->status != Status::Done) return 0;
    Character* const character = target_character(self->owner.get());
    if (!character || !port::virtual_call<int>(character, 66)) return 0;
    if (self->reactions && self->reactions->count && self->reactions->at(0)->overrides_block_lock) return 0;
    if (!self->owner->tasks) return 0;
    self->task->status = Status::New;                      // the attack goes on: block again
    self->give(Task::Block);
    return 1;
}
int blocking_can_start(Behavior* self, BehaviorTree*, float) { return bool(static_cast<Blocking*>(self)->reactions = self->owner->blocked); }
void blocking_start(Behavior* behavior, BehaviorTree* tree, float dt) {
    Blocking* const self = static_cast<Blocking*>(behavior);
    behavior_start(self, tree, dt);
    TaskRunner* const tasks = self->owner->tasks.get();
    if (!self->task) {
        BlockTask* const t = new_task<BlockTask>();
        t->animation = settings_of_node(tree, self->node)->animation;
        t->reactions = self->reactions;
        self->replace(t);
    }
    self->owner->flags_504 &= ~AIEntity::MayMove20;
    add_task(tasks, Task::Block, self->task.get());
}
int blocking_parent_can_start(Behavior* self, BehaviorTree* tree, float dt) {
    self->owner->flags_504 &= ~AIEntity::MayMove20;
    if (!behavior_can_start(self, tree, dt)) return 0;
    if (tree->owner->blocking >= 1 && tree->owner->blocking <= 3) return 1;
    self->owner->flags_504 |= AIEntity::MayMove20;
    self->owner->behaviors->mask |= kMaskOfBlocking;
    return 0;
}
void blocking_parent_allow(Behavior* self) { allow_blocking(self->owner.get()); }
void blocking_parent_finish(Behavior* self) {
    allow_blocking(self->owner.get());
    self->restart_delay();
}

// ---- Evade
namespace { struct Animated : Behavior { uint32_t animation; }; }
int evade_can_start(Behavior* self, BehaviorTree* tree, float dt) {
    return !(self->task && self->task->status == Status::Interrupted) && behavior_can_start(self, tree, dt);
}
void evade_start(Behavior* behavior, BehaviorTree* tree, float dt) {
    Animated* const self = static_cast<Animated*>(behavior);
    behavior_start(self, tree, dt);
    AIEntity* const owner = self->owner.get();
    owner->flags_504 &= ~AIEntity::MayMove20;
    self->animation = owner->definition->animation_set;
    if (self->settings->has_animation) self->animation = self->settings->animation;
    else self->animation = name_hash(self->animation, int32_t(next_random()) < 0 ? ".evade.left" : ".evade.right");
    if (!self->task) self->replace(new_play_task(self->animation, 0, 1));
    self->give(self->settings->ex_data == name_hash(0, "PlayAnimInterrupt") ? Task::PlayAnimInterrupt : Task::Evade);
}
void evade_finish(Behavior* self) {
    self->restart_delay();
    self->owner->flags_504 |= AIEntity::MayMove20;
}

// ---- FireFromCover
namespace {
struct FromCover : Behavior { Ptr<CoverNode> cover; uint32_t weapon; float without_shot; };
bool free_shot(AIEntity* owner) { return has_free_shot(team_manager(), owner); }
}
void fire_from_cover_reset(Behavior* behavior) {
    FromCover* const self = static_cast<FromCover*>(behavior);
    behavior_reset(self);
    self->weapon = 0;
    self->cover = {};
    self->without_shot = 0;
}
int fire_from_cover_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    AIEntity* const owner = tree->owner.get();
    if (owner->no_cover_time > 0 || !(owner->sight()->flags & TargetInfo::LineOfSight)) return 0;
    return common_condition(tree, s, node);
}
int fire_from_cover_running(Behavior* self) {
    if (!within_active_time(self->settings.get(), self->record.get())) return 0;
    const uint32_t current = self->owner->tasks->current;
    return current == uint32_t(Task::RangedAttack) || current == uint32_t(Task::Reload);
}
int fire_from_cover_can_start(Behavior* behavior, BehaviorTree* tree, float dt) {
    FromCover* const self = static_cast<FromCover*>(behavior);
    if (!behavior_can_start(self, tree, dt)) return 0;
    AIEntity* const owner = self->owner.get();
    CoverNode* node = first_cover_place();
    const Vec here = owner->position();
    if (self->cover) {
        if (free_shot(owner)) self->without_shot = 0;
        else if (self->without_shot < 1.5f) self->without_shot = dt + x87(self->without_shot);
        else return 0;
        return 1;
    }
    for (; node; node = node->next.get()) {
        const CoverPlace* const place = node->place.get();
        const Vec& p = place->position;
        if (occupied(place) || !(squared_zyx(p.x - x87(here.x), p.y - x87(here.y), p.z - x87(here.z)) < kNearPlace)) continue;
        self->cover = to_ptr(node);
        occupy(place, true);
        return free_shot(owner);
    }
    return 0;
}
void fire_from_cover_start(Behavior* behavior, BehaviorTree* tree, float dt) {
    FromCover* const self = static_cast<FromCover*>(behavior);
    behavior_start(self, tree, dt);
    AIEntity* const owner = self->owner.get();
    TaskRunner* const tasks = owner->tasks.get();
    if (const AttackInfo* const attack = find_attack(owner, self->settings->attack_data)) self->weapon = attack->weapon;
    if (!self->task) {
        const bool kneels = self->cover->place->properties.get()[kStance] == 1;
        RangedTask* const t = new_task<RangedTask>();
        const addr weapon = owner->weapon(self->weapon);
        t->kind = name_hash(0, kneels ? "Kneel" : "NoMove");
        t->stance = kneels;
        t->weapon = weapon;
        t->shoot_mode = self->settings->shoot_mode;
        t->cleared_1c = 0;
        self->replace(t);
    }
    add_task(tasks, Task::RangedAttack, self->task.get());
}
void fire_from_cover_end(Behavior* behavior) {
    FromCover* const self = static_cast<FromCover*>(behavior);
    AIEntity* const owner = self->owner.get();
    if (!(owner->flags_508 & AIEntity::Unknown508_4)) occupy(self->cover->place.get(), false);
    port::virtual_call<void>(guest::ptr(owner->weapon(self->weapon)), 17);
    self->record->delay = 0.5f;
    owner->end_shooting(self->settings->attack_data);
}

// ---- MagicAttack
int magic_attack_can_start(Behavior* self, BehaviorTree* tree, float dt) { return behavior_can_start(self, tree, dt) != 0; }
void magic_attack_start(Behavior* self, BehaviorTree* tree, float dt) {
    behavior_start(self, tree, dt);
    TaskRunner* const tasks = self->owner->tasks.get();
    release(self->task);
    const BehaviorSettings* const s = self->settings.get();
    PlayTask* const t = new_play_task(0, s->max_active_time != 0 ? s->max_active_time : 0, s->face_target);
    t->attack = s->attack_data;
    self->replace(t);
    add_task(tasks, Task::MagicAttack, t);
}

// ---- melee attacks
namespace {
struct CountedAttack : Behavior { float probability; int32_t count; };
constexpr uint32_t kMelee1 = name_hash(0, "Melee1"), kMelee4 = name_hash(0, "Melee4");
void give_named_attack(Behavior* self, TaskRunner* tasks, uint32_t kind) {
    if (!self->task) {
        AttackTask* const t = new_attack_task(kind);
        t->behavior = self->name;
        t->detail = self->settings->ex_data;
        self->replace(t);
    }
    add_task(tasks, Task::MeleeAttack, self->task.get());
}
}
int melee_attack_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    const Vec& speed = *tree->owner->call<Vec*>(26);
    return root(squared_xyz(speed.x, speed.y, speed.z)) < s->velocity ? 0 : common_condition(tree, s, node);
}
void melee_continuous_start(Behavior* self, BehaviorTree* tree, float dt) {
    behavior_start(self, tree, dt);
    AIEntity* const owner = self->owner.get();
    name_text(owner);
    AttackTask* t = static_cast<AttackTask*>(self->task.get());
    if (!t) {
        const AttackInfo* const attack = find_attack(owner, self->settings->attack_data);
        self->replace(t = new_attack_task(attack ? attack->name : name_hash(0, "Action_MeleeAttackContinuous")));
        t->behavior = self->name;
        t->detail = self->settings->ex_data;
    }
    add_task(owner->tasks.get(), Task(4), t);              // MeleeAttackContinuous
}
void melee_attack_start(Behavior* self, BehaviorTree* tree, float dt) {
    behavior_start(self, tree, dt);
    AIEntity* const owner = self->owner.get();
    name_text(owner);
    release(self->task);
    self->replace(new_attack_task(kMelee1));
    self->give(Task::MeleeAttack);
}
void melee_attack_end(Behavior* self) { if (self->task) self->owner->end_melee(0); }
void named_melee_attack_end(Behavior* self) { if (self->task) self->owner->end_melee(self->settings->attack_data); }
int block_breaker_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    void* const target = tree->owner->target.get();
    bool blocks;
    float blocked_for = 0;                                 // never set for an entity that is not the player: then the answer is always no
    if (target == original::player_character(0)) {
        const addr move = guest::ref<addr>(guest::ref<addr>(original::player_object(0) + 0xd4) + 0xd4);
        blocks = guest::ref<uint8_t>(move + 9) == 8;
        blocked_for = guest::ref<float>(move + 0x18);
    } else {
        const AIEntity* const other = original::cast<AIEntity>(target, original::kAIEntityType);
        if (!other) return 0;
        blocks = other->blocking == 1;
    }
    return blocks && blocked_for > 2 ? common_condition(tree, s, node) : 0;
}
void counted_attack_reset(Behavior* self) {
    behavior_reset(self);
    static_cast<CountedAttack*>(self)->count = 0;
}
int strong_melee_can_start(Behavior* self, BehaviorTree* tree, float dt) {
    if (static_cast<CountedAttack*>(self)->count > 3) {
        self->record->delay = 1.5f;
        return 0;
    }
    if (!behavior_can_start(self, tree, dt)) return 0;
    if (Character* const character = target_character(tree->owner.get())) {
        if (!port::virtual_call<int>(character, 56, 0, 0)) return 0;
        if (port::virtual_call<int>(guest::ptr(guest::to_guest(character) + 0x28), 5)) return 0;
    }
    return self->owner->sight()->flags & TargetInfo::LineOfSight ? self->call<int>(15) : 0;
}
void heavy_melee_start(Behavior* self, BehaviorTree* tree, float dt) {
    behavior_start(self, tree, dt);
    AIEntity* const owner = self->owner.get();
    const uint32_t kind = attack_animation(owner, self->settings->attack_data, kMelee1);
    name_text(owner);
    give_named_attack(self, owner->tasks.get(), kind);
}
void quick_melee_start(Behavior* self, BehaviorTree* tree, float dt) {
    behavior_start(self, tree, dt);
    AIEntity* const owner = self->owner.get();
    name_text(owner);
    give_named_attack(self, owner->tasks.get(), self->task ? 0 : attack_animation(owner, self->settings->attack_data, kMelee4));
}
void heavy_melee_finish(Behavior* self) {
    name_text(self->owner.get());
    self->restart_delay();
    if (near_zero(self->settings->delay_time)) self->record->delay = 0.5f;
    ++static_cast<CountedAttack*>(self)->count;
}

// ---- CombatMove
int combat_move_can_start(Behavior* self, BehaviorTree*, float) {
    AIEntity* const owner = self->owner.get();
    const BehaviorSettings* const s = self->settings.get();
    const AttackInfo* const attack = find_attack(owner, s->attack_data);
    if (!self->attack_has_room()) return 0;
    if (not_long_active(s, self->record.get())) return 1;
    if (!s->force_active && self->record->delay != 0) return 0;
    if (!self->running() && attack && (attack->direction == name_hash(0, "dir_right") || attack->direction == name_hash(0, "dir_left"))) {
        const uint32_t side = side_of_nearest(team_of(team_manager(), owner), owner, 5.5f); // not towards an ally
        if (side == (attack->direction == name_hash(0, "dir_right") ? 1u : 0u)) return 0;
    }
    return (owner->sight()->flags & TargetInfo::Aware) != 0;
}
int combat_move_running(Behavior* self) { return self->task && self->task->status == Status::Running; }
void combat_move_start(Behavior* self, BehaviorTree* tree, float dt) {
    behavior_start(self, tree, dt);
    release(self->task);
    const BehaviorSettings* const s = self->settings.get();
    const uint32_t animation = s->animation ? s->animation : name_hash(self->owner->definition->animation_set, ".idle");
    const float time = s->max_active_time;
    CombatMoveTask* const t = new_task<CombatMoveTask>();
    t->animation = animation;
    t->attack = s->attack_data;
    t->time = time;
    self->replace(t);
    add_task(self->owner->tasks.get(), Task::CombatMove, t);
}

// ---- RangeAttack
namespace {
struct RangeAttack : Behavior { uint32_t weapon, attack; };
}
int not_long_active(const BehaviorSettings* s, const BehaviorRecord* r) {
    return !(r->active_for < 0) && !near_zero(s->min_active_time) && r->active_for < s->min_active_time;
}
void range_attack_reset(Behavior* behavior) {
    RangeAttack* const self = static_cast<RangeAttack*>(behavior);
    behavior_reset(self);
    self->weapon = 0;
    self->attack = 0;
}
int range_attack_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    if (s->force_active) return 1;
    AIEntity* const owner = tree->owner.get();
    if (!(owner->sight()->flags & TargetInfo::Fighting)) return 0;
    const AttackInfo* const attack = find_attack(owner, s->attack_data);
    if (!attack) return 0;
    const Weapon* const weapon = guest::ptr<Weapon>(owner->weapon(attack->weapon));
    return weapon && weapon->fired < weapon->limit ? common_condition(tree, s, node) : 0;
}
int range_attack_running(Behavior* self) {
    if (!self->task) return 0;
    return self->owner->tasks->current == uint32_t(Task::Reload) || self->task->status == Status::Running;
}
int range_attack_can_start(Behavior* behavior, BehaviorTree*, float) {
    RangeAttack* const self = static_cast<RangeAttack*>(behavior);
    AIEntity* const owner = self->owner.get();
    const BehaviorSettings* const s = self->settings.get();
    const BehaviorRecord* const record = self->record.get();
    const AttackInfo* const attack = find_attack(owner, s->attack_data);
    self->weapon = attack->weapon;
    self->attack = s->attack_data;
    if (not_long_active(s, record)) return 1;
    if (!within_active_time(s, record)) return 0;
    if (s->force_active) return 1;
    if (!self->attack_has_room() || record->delay != 0) return 0;
    if (!self->running() && (attack->direction == name_hash(0, "dir_right") || attack->direction == name_hash(0, "dir_left"))) {
        const uint32_t side = side_of_nearest(team_of(team_manager(), owner), owner, 5.5f);
        if (side == (attack->direction == name_hash(0, "dir_right") ? 1u : 0u)) return 0;
    }
    if (s->ex_data != name_hash(0, "IgnoreLOS") && !(owner->sight()->flags & TargetInfo::LineOfSight)) {
        if (!(owner->sight()->distance < 12)) return 0;
        const Vec& there = owner->sight()->local_direction;
        if (!(absolute(there.x) < there.z) || absolute(there.y + x87(there.y)) <= there.z) return 0;
    }
    return has_free_shot(team_manager(), owner);
}
void range_attack_start(Behavior* behavior, BehaviorTree* tree, float dt) {
    RangeAttack* const self = static_cast<RangeAttack*>(behavior);
    behavior_start(self, tree, dt);
    release(self->task);
    RangedTask* const t = new_task<RangedTask>();
    const addr weapon = self->owner->weapon(self->weapon);
    t->kind = self->attack;
    t->stance = self->settings->stance;
    t->shoot_mode = self->settings->shoot_mode;
    t->cleared_1c = 0;
    t->weapon = weapon;
    self->replace(t);
    self->give(Task::RangedAttack);
}
void range_attack_end(Behavior* self) { self->owner->end_shooting(self->settings->attack_data); }

// ---- Vortex: Nightcrawler's attack carries the enemy away
namespace {
struct Vortex : Behavior {
    enum : uint32_t { Off, Caught, Flying, Falling, Landing, Dizzy, Resting };
    uint32_t cleared_34, phase;
};
void play_next(Vortex* self, TaskRunner* tasks, const char* suffix, float duration, uint32_t face_target) {
    const uint32_t animation = name_hash(self->owner->definition->animation_set, suffix);
    release(self->task);
    self->replace(new_play_task(animation, duration, face_target));
    add_task(tasks, Task::PlayAnim, self->task.get());
}
}
void vortex_reset(Behavior* behavior) {
    Vortex* const self = static_cast<Vortex*>(behavior);
    self->phase = Vortex::Off;
    self->cleared_34 = 0;
    behavior_reset(self);
}
int vortex_running(Behavior* self) { return static_cast<Vortex*>(self)->phase != Vortex::Off; }
int vortex_can_start(Behavior* behavior, BehaviorTree*, float) {
    Vortex* const self = static_cast<Vortex*>(behavior);
    if (self->owner->flags_504 & AIEntity::VortexRequested) self->phase = Vortex::Caught;
    return self->phase != Vortex::Off;
}
void vortex_start(Behavior* behavior, BehaviorTree* tree, float dt) {
    Vortex* const self = static_cast<Vortex*>(behavior);
    behavior_start(self, tree, dt);
    TaskRunner* const tasks = self->owner->tasks.get();
    release(self->task);
    self->replace(new_play_task(name_hash(self->owner->definition->animation_set, ".vortex"), 0, 0));
    if (self->phase == Vortex::Caught) add_task(tasks, Task::PlayAnimInterrupt, self->task.get());
}
void vortex_update(Behavior* behavior, BehaviorTree*, float) {
    Vortex* const self = static_cast<Vortex*>(behavior);
    AIEntity* const owner = self->owner.get();
    TaskRunner* const tasks = owner->tasks.get();
    TaskData* const task = self->task.get();
    switch (self->phase) {
    case Vortex::Caught:
        if (task->status != Status::Running) add_task(tasks, Task::PlayAnimInterrupt, task);
        else {
            self->phase = Vortex::Flying;
            owner->call<void>(102, 0);
        }
        break;
    case Vortex::Flying:
        if (!(owner->flags_504 & AIEntity::VortexRequested) && task->status != Status::Running) self->phase = Vortex::Falling;
        break;
    case Vortex::Falling:
        if (task->status == Status::Interrupted) add_task(tasks, Task::PlayAnim, task);
        else if (task->status == Status::Running) self->phase = Vortex::Landing;
        else play_next(self, tasks, ".vortex.land", 0, 0);
        break;
    case Vortex::Landing:
        if (task->status != Status::Running) self->phase = Vortex::Off;
        break;
    case Vortex::Dizzy:                                    // nothing sets this phase
        if (task->status == Status::Interrupted) add_task(tasks, Task::PlayAnim, task);
        else if (task->status == Status::Running) {
            self->phase = Vortex::Resting;
            self->record->countdown = self->settings->max_active_time;
        } else play_next(self, tasks, ".vortex.dizzy", self->settings->max_active_time, 1);
        break;
    case Vortex::Resting:
        if (self->record->countdown == 0) self->phase = Vortex::Off;
        else if (task->status != Status::Running) add_task(tasks, Task::PlayAnim, task);
        break;
    default: break;
    }
}

// ---- attacks that only hand a task on
namespace {
constexpr uint32_t kOtherAttack = 0x110abab;               // kind of an attack task
void start_attack(Behavior* self, BehaviorTree* tree, float dt, uint32_t kind) {
    behavior_start(self, tree, dt);
    TaskRunner* const tasks = self->owner->tasks.get();
    if (!self->task) self->replace(new_attack_task(kind));
    add_task(tasks, Task::MeleeAttack, self->task.get());
}
}
void attack_start(Behavior* self, BehaviorTree* tree, float dt) { start_attack(self, tree, dt, kOtherAttack); }
void attack_object_start(Behavior* self, BehaviorTree* tree, float dt) { start_attack(self, tree, dt, kMelee1); }
void combat_start(Behavior* self, BehaviorTree* tree, float dt) {
    behavior_start(self, tree, dt);
    name_text(tree->owner.get());
}
int blocking_message(Behavior* self, Message* m) { return m->name == kReactionMessage ? 1 : behavior_message(self, m); }

// ---- JumpTo: to where the one of a message stands
namespace {
struct JumpTo : Behavior { uint32_t unknown_34[3]; Vec place; uint32_t has_target; };
static_assert(offsetof(JumpTo, place) == 0x40 && offsetof(JumpTo, has_target) == 0x50);
}
int jump_to_can_start(Behavior* self, BehaviorTree* tree, float dt) {
    return static_cast<JumpTo*>(self)->has_target ? behavior_can_start(self, tree, dt) : 0;
}
void jump_to_reset(Behavior* self) {
    static_cast<JumpTo*>(self)->has_target = 0;
    behavior_reset(self);
}
int jump_to_place(Behavior* behavior, const Vec* place) {
    JumpTo* const self = static_cast<JumpTo*>(behavior);
    AIEntity* const owner = self->owner.get();
    if (!owner || !has_place(owner, place, 0, owner)) return 0;
    self->place.x = place->x, self->place.y = place->y, self->place.z = place->z;
    self->has_target = 1;
    return 1;
}
int jump_to_message(Behavior* self, Message* m) {
    constexpr uint32_t kJumpTo = 0xc46b490;                // its data: something with the one to jump to at +8
    if (m->name != kJumpTo) return 0;
    const addr to = guest::ref<addr>(m->data + 8);
    if (!to) return 0;
    Local<Vec> place;
    *place = {};                                           // the original leaves it unset if there is no place
    if (const Vec* const at = port::virtual_call<const Vec*>(guest::ptr(to), 13)) place->x = at->x, place->y = at->y, place->z = at->z;
    return jump_to_place(self, &*place) ? 1 : 0;
}
void jump_to_start(Behavior* behavior, BehaviorTree* tree, float dt) {
    JumpTo* const self = static_cast<JumpTo*>(behavior);
    behavior_start(self, tree, dt);
    AIEntity* const owner = self->owner.get();
    TaskRunner* const tasks = owner->tasks.get();
    Local<Vec> from;
    *from = {};
    if (const Vec* const at = owner->call<Vec*>(13)) from->x = at->x, from->y = at->y, from->z = at->z;
    release(self->task);
    self->replace(new_move_task(self->place, false, *from, 0));
    add_task(tasks, Task::JumpTo, self->task.get());
}

// ---- melee attacks that count how often they were made
namespace {
struct Counter : CountedAttack { uint32_t unknown_3c, again; };
static_assert(offsetof(Counter, count) == 0x38 && offsetof(Counter, again) == 0x40);
constexpr float kLongRest = 1.5f;
bool made_too_often(Behavior* self) {
    if (static_cast<CountedAttack*>(self)->count <= 3) return false;
    self->record->delay = kLongRest;
    return true;
}
// The task of an attack of the kind that the owner has for the behaviour's attack data.
TaskData* counted_task(Behavior* self, uint32_t kind) {
    AttackTask* const t = new_attack_task(kind);
    t->behavior = self->name;
    t->detail = self->settings->ex_data;
    return t;
}
}
int block_breaker_can_start(Behavior* self, BehaviorTree* tree, float dt) { return made_too_often(self) ? 0 : behavior_can_start(self, tree, dt); }
void block_breaker_finish(Behavior* self) {
    self->restart_delay();
    if (++static_cast<CountedAttack*>(self)->count > 3 && near_zero(self->settings->delay_time)) self->record->delay = kLongRest;
}
void block_breaker_start(Behavior* self, BehaviorTree* tree, float dt) {
    behavior_start(self, tree, dt);
    AIEntity* const owner = self->owner.get();
    const uint32_t kind = attack_animation(owner, self->settings->attack_data, kMelee1);
    name_text(owner);
    TaskRunner* const tasks = owner->tasks.get();
    release(self->task);
    self->replace(counted_task(self, kind));
    add_task(tasks, Task::MeleeAttack, self->task.get());
}
int counter_can_start(Behavior* self, BehaviorTree* tree, float dt) {
    if (made_too_often(self) || (self->task && self->task->status == Status::Interrupted)) return 0;
    return behavior_can_start(self, tree, dt);
}
void counter_start(Behavior* self, BehaviorTree* tree, float dt) {
    behavior_start(self, tree, dt);
    name_text(self->owner.get());
    TaskRunner* const tasks = self->owner->tasks.get();
    release(self->task);
    const uint32_t kind = attack_animation(self->owner.get(), self->settings->attack_data, kMelee1);
    self->replace(counted_task(self, kind));
    self->owner->flags_504 &= ~AIEntity::MayMove20;
    add_task(tasks, Task::MeleeAttack, self->task.get());
}
int counter_message(Behavior* self, Message* m) {
    if (m->name != kReactionMessage) return 0;
    Counter* const c = static_cast<Counter*>(self);
    if (self->active) c->again = 1;
    c->unknown_3c = 1;
    return 1;
}
void counter_update(Behavior* self, BehaviorTree* tree, float dt) {
    Counter* const c = static_cast<Counter*>(self);
    if (!c->again) return;
    c->again = 0;
    self->call<void>(5, tree, dt);                         // starts again
}
void counter_finish(Behavior* self) {
    self->restart_delay();
    self->owner->flags_504 |= AIEntity::MayMove20;
    ++static_cast<CountedAttack*>(self)->count;
}
int task_goes_on(Behavior* self) { return self->task && (self->task->status == Status::Running || self->task->status == Status::New); }
} // namespace xmn::world
