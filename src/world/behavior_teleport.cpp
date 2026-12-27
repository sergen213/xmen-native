#include "world/aiming.h"
#include "world/entity_life.h"
#include "world/behaviors.h"
#include "world/entity.h"
#include "world/places.h"
#include "world/sights.h"
#include "world/teams.h"

namespace xmn::world {
using zge::name_hash;
namespace {
struct TeleportMove : Behavior {
    Ptr<CoverNode> place;
    uint32_t animation;
    float least, most;                                     // distances of the linked behaviour; below 0: none
    uint32_t task_kind;
};
struct TeleportAttack : TeleportMove { enum : uint32_t { Teleporting, Attacking, Over }; uint32_t phase, hit_and_run, no_gravity; };
static_assert(offsetof(TeleportAttack, no_gravity) == 0x50);
enum : uint32_t { kKind, kInUse };                         // bytes of the properties of a teleport place
void link_distances(TeleportMove* self, BehaviorTree* tree) {
    if (self->settings->link_key == -1) return;
    const BehaviorSettings* const other = settings_with_key(tree->nodes.get(), self->node, uint32_t(self->settings->link_key));
    if (!other) return;
    self->least = other->min_range;
    self->most = other->max_range;
}
CoverNode* choose(Behavior* self, int also_seen, int only_closer) { return guest::ptr<CoverNode>(self->call<addr>(16, also_seen, only_closer)); }
void go(Behavior* self) { self->call<void>(18, self->owner->tasks.get()); }
void go_elsewhere(TeleportMove* self) {
    self->place = to_ptr(choose(self, 0, 0));
    if (self->place) go(self);
}
bool is_kind(const CoverNode* node, uint8_t kind) {
    const uint8_t* const properties = node->place->properties.get();
    return properties && properties[kKind] == kind;
}
TaskData* teleport_task(TeleportMove* self, const Vec* to, uint32_t near_target, uint32_t animation) {
    const Setting* const time = self->owner->setting(name_hash(0, "TeleportTime"));
    TaskData* const t = new_teleport_task(animation, to, near_target, time ? time->number : 0.100000001f);
    t->behavior = self->name;
    return t;
}
}
// ---- TeleportMove, TeleportEvade
void teleport_move_reset(Behavior* behavior) {
    TeleportMove* const self = static_cast<TeleportMove*>(behavior);
    behavior_reset(self);
    self->place = {};
    self->animation = 0;
    self->most = self->least = -1;
}
int teleport_move_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    ai_places();
    if (!original::places().teleport.count) return 0;
    return is_in_air(tree->owner.get()) || common_condition(tree, s, node);
}
int teleport_evade_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    return tree->owner->sight()->flags & TargetInfo::Aware ? teleport_move_condition(tree, s, node) : 0;
}
int teleport_move_can_start(Behavior* behavior, BehaviorTree* tree, float dt) {
    TeleportMove* const self = static_cast<TeleportMove*>(behavior);
    if (!behavior_can_start(self, tree, dt)) return 0;
    link_distances(self, tree);
    if (const uint32_t name = self->settings->ex_data) self->place = {self->call<addr>(17, name)};
    else {
        const bool only_closer = self->most <= 0;
        self->place = to_ptr(choose(self, !is_in_air(self->owner.get()), only_closer));
    }
    return bool(self->place);
}
int teleport_move_running(Behavior* behavior) {
    const TeleportMove* const self = static_cast<TeleportMove*>(behavior);
    if (!self->task || !self->place || self->task->status == Status::Interrupted) return 0;
    return is_kind(self->place.get(), 1) || self->task->status == Status::Running;
}
void teleport_move_start(Behavior* behavior, BehaviorTree* tree, float dt) {
    TeleportMove* const self = static_cast<TeleportMove*>(behavior);
    behavior_start(self, tree, dt);
    self->animation = self->settings->animation;
    go(self);
}
void teleport_evade_start(Behavior* self, BehaviorTree* tree, float dt) {
    AIEntity* const owner = self->owner.get();
    const uint32_t idle = owner->call<uint32_t>(110, static_cast<const char*>(text::kIdle));
    owner->call<void>(18, idle, 0, 20, original::kAnimationEvent, owner);
    teleport_move_start(self, tree, dt);
}
void teleport_move_update(Behavior* behavior, BehaviorTree*, float) {
    TeleportMove* const self = static_cast<TeleportMove*>(behavior);
    if (self->task->status == Status::Done && is_kind(self->place.get(), 1)) go_elsewhere(self);
}
void teleport_move_finish(Behavior* behavior) {
    TeleportMove* const self = static_cast<TeleportMove*>(behavior);
    if (!(self->owner->flags_508 & AIEntity::Unknown508_4) && self->place)
        if (uint8_t* const properties = self->place->place->properties.get()) properties[kInUse] = 0;
    self->owner->flags_50c |= AIEntity::Gravity;
    self->restart_delay();
}
void teleport_evade_finish(Behavior* self) {
    self->restart_delay();
    self->owner->blocking = 0;
}
CoverNode* teleport_place_named(Behavior*, uint32_t name) {
    ai_places();
    CoverNode* node = original::places().teleport.first.get();
    while (node && node->place->name != name) node = node->next.get();
    return node;
}
void teleport_to_place(Behavior* behavior, TaskRunner* tasks) {
    TeleportMove* const self = static_cast<TeleportMove*>(behavior);
    const CoverPlace* const place = self->place->place.get();
    if (uint8_t* const properties = place->properties.get()) {
        properties[kInUse] = 1;
        if (properties[kKind] == 1) self->owner->flags_50c &= ~AIEntity::Gravity;
    }
    release(self->task);
    self->replace(teleport_task(self, &place->position, 0, self->animation));
    add_task(tasks, Task(self->task_kind), self->task.get());
}
CoverNode* choose_evade_place(Behavior* self, int also_seen, int) { return choose_teleport_place(self, also_seen, 0); }

// Weighs all teleport places and takes the one with the smallest mark (with "MaxDist": the largest) that can be reached.
// Places of kind 2 are never taken, those of kind 1 (in the air?) only with also_seen.
CoverNode* choose_teleport_place(Behavior* behavior, int also_seen, int only_closer) {
    TeleportMove* const self = static_cast<TeleportMove*>(behavior);
    AIEntity* const owner = self->owner.get();
    const float most = x87(self->most) * self->most, least = x87(self->least) * self->least; // squared
    float nearest = 3, farthest = 3.40282347e+38f, on_screen_bias = 1, scale = 0, now = 0, best_mark = 0, to_target = 0;
    if (self->most > 0) {
        const x87 span = most - x87(least);
        if (span > 0) scale = 1 / span;
    }
    const TargetInfo* const sight = owner->sight();
    if (const Setting* const v = owner->setting(name_hash(0, "MaxTeleportDist"))) farthest = v->number;
    if (const Setting* const v = owner->setting(name_hash(0, "MinTeleportDist"))) nearest = v->number;
    if (const Setting* const v = owner->setting(name_hash(0, "TeleportOnScreenBias"))) on_screen_bias = v->number;
    Vec looks;                                             // of the target
    if (sight) {
        Local<Matrix> matrix;
        now = x87(sight->distance) * sight->distance;
        port::virtual_call<int>(owner->target.get(), 14, &*matrix);
        looks = matrix->forward;
    }
    CoverNode* best = nullptr;
    ai_places();
    const bool far_away = self->settings->state == name_hash(0, "MaxDist");
    for (CoverNode* node = original::places().teleport.first.get(); node; node = node->next.get()) {
        const CoverPlace* const place = node->place.get();
        if ((!also_seen && is_kind(node, 1)) || is_kind(node, 2)) continue;
        const Vec& p = place->position;
        const Vec& here = owner->position();
        const float dx = p.x - x87(here.x), dy = p.y - x87(here.y), dz = p.z - x87(here.z);
        const float distance = root(squared_zyx(dx, dy, dz));
        if (distance < nearest || distance > farthest) continue;
        if (sight) {
            const Vec& there = position_of(owner->target.get());
            to_target = squared_zyx(there.x - x87(p.x), there.y - x87(p.y), there.z - x87(p.z));
            if (only_closer && to_target > now) continue;
        }
        if (self->least > 0 && to_target < least) continue;
        const x87 part = 1 / x87(distance);
        const float ahead = dz * part * looks.z + dy * part * looks.y + dx * part * looks.x;
        float mark;
        if (far_away) mark = distance + x87(to_target);
        else if (self->most > 0) {
            if (to_target > most) {
                mark = (random_part() + 1) * 10 + (to_target - x87(most));
            } else {
                next_random();                             // drawn and not used
                mark = (random_part() * 3 + 1) * (to_target - x87(least)) * scale;
            }
        } else {
            const x87 base = -((x87(distance) * distance + to_target) * (x87(ahead) - 2));
            const x87 part2 = random_part();
            mark = base + (part2 + part2);
        }
        if (!near_zero(on_screen_bias) && !is_on_screen(&p)) mark = far_away ? mark - x87(on_screen_bias) : mark + x87(on_screen_bias);
        if (best && !(far_away ? mark > best_mark : mark < best_mark)) continue;
        if (!has_place(owner, &p, 0, nullptr)) continue;
        best_mark = mark;
        best = node;
    }
    return best;
}

// ---- TeleportAttack: appears near the target and strikes
int teleport_attack_can_start(Behavior* behavior, BehaviorTree* tree, float dt) {
    TeleportAttack* const self = static_cast<TeleportAttack*>(behavior);
    AIEntity* const owner = self->owner.get();
    if (self->phase == TeleportAttack::Over) return 0;
    const Setting* const into_air = owner->setting(name_hash(0, "TeleportToAirborneTargets"));
    if (into_air && !into_air->integer && target_is_in_air(owner)) return 0;
    if (!behavior_can_start(self, tree, dt)) return 0;
    const Setting* const chance = owner->setting(name_hash(0, "TeleportAttackOffscreenChance"));
    if (!chance || !(chance->number > 0) || is_on_screen(&owner->position())) return 1;
    if (random_part() <= chance->number) return 1;
    self->record->delay = self->settings->delay_time * x87(0.25f);
    return 0;
}
int teleport_attack_running(Behavior* behavior) {
    const TeleportAttack* const self = static_cast<TeleportAttack*>(behavior);
    if (self->owner->tasks->current == uint32_t(Task::Teleport)) return 1;
    if (!self->task) return 0;
    if (self->task->status == Status::Running) return 1;
    if (self->task->status != Status::Done) return 0;
    return self->phase == TeleportAttack::Teleporting || (self->hit_and_run && self->phase == TeleportAttack::Attacking);
}
void teleport_attack_start(Behavior* behavior, BehaviorTree* tree, float dt) {
    TeleportAttack* const self = static_cast<TeleportAttack*>(behavior);
    behavior_start(self, tree, dt);
    AIEntity* const owner = self->owner.get();
    name_text(owner);
    TaskRunner* const tasks = owner->tasks.get();
    release(self->task);
    TaskData* const t = teleport_task(self, nullptr, 1, self->settings->animation);
    if (self->settings->ex_data) static_cast<TeleportTask*>(t)->extra = self->settings->ex_data;
    self->replace(t);
    add_task(tasks, Task::Teleport, t);
    const Setting* const no_gravity = owner->setting(name_hash(0, "TeleportAttackNoGravity"));
    self->no_gravity = no_gravity && no_gravity->integer;
    if (self->no_gravity) owner->flags_50c &= ~AIEntity::Gravity;
    self->phase = TeleportAttack::Teleporting;
    link_distances(self, tree);
    float most = 2;
    if (const Setting* const v = owner->setting(name_hash(0, "TeleportAttackHitAndRunVertDist"))) most = v->number;
    const Vec& here = owner->position();
    if (here.y - x87(position_of(owner->target.get()).y) > most) self->hit_and_run = 1;
}
void teleport_attack_update(Behavior* behavior, BehaviorTree*, float) {
    TeleportAttack* const self = static_cast<TeleportAttack*>(behavior);
    const Status status = self->task->status;
    if (self->phase == TeleportAttack::Teleporting) {
        if (status == Status::Done) {
            AIEntity* const owner = self->owner.get();
            TaskRunner* const tasks = owner->tasks.get();
            const AttackInfo* const attack = find_attack(owner, self->settings->attack_data);
            const uint32_t kind = attack ? attack->name : name_hash(0, "Melee1");
            release(self->task);
            AttackTask* const t = new_attack_task(kind);
            t->behavior = self->name;
            self->replace(t);
            add_task(tasks, Task::MeleeAttack, t);
            self->phase = TeleportAttack::Attacking;
        } else if (status == Status::Failed) self->phase = TeleportAttack::Over;
    } else if (self->phase == TeleportAttack::Attacking) {
        if (!self->hit_and_run) {
            if (status != Status::Running) self->phase = TeleportAttack::Over;
        } else if (status == Status::Done) {
            go_elsewhere(self);
            self->hit_and_run = 0;
        }
    }
}
void teleport_attack_finish(Behavior* behavior) {
    teleport_attack_end(behavior);
    behavior->restart_delay();
}
void teleport_attack_end(Behavior* behavior) {
    TeleportAttack* const self = static_cast<TeleportAttack*>(behavior);
    if (self->no_gravity) self->owner->flags_50c |= AIEntity::Gravity;
    self->phase = TeleportAttack::Over;
}
} // namespace xmn::world
