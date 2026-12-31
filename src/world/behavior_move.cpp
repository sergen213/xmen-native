#include "world/entity_life.h"
#include "zge/paths.h"
#include "world/navigation.h"
#include "world/behaviors.h"
#include "world/places.h"
#include "world/sights.h"
#include "world/teams.h"

namespace xmn::world {
using zge::name_hash;
namespace {
// Counts updates in which the entity hardly moved.
void count_standing(Behavior* self, Vec& last, uint32_t& standing) {
    const Vec& here = self->owner->position();
    if (root(squared_zyx(last.x - x87(here.x), last.y - x87(here.y), last.z - x87(here.z))) < 1) { ++standing; return; }
    copy_place(last, here);
    standing = 0;
}
} // namespace
// ---- Advance: runs to the target
namespace {
struct Advance : Behavior { uint32_t standing, unknown_38[2]; Vec last; uint32_t way_is_free; };
static_assert(offsetof(Advance, way_is_free) == 0x50);
}
void advance_reset(Behavior* self) {
    static_cast<Advance*>(self)->standing = 0;
    behavior_reset(self);
}
int advance_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    return tree->owner->sight()->flags & TargetInfo::Fighting ? common_condition(tree, s, node) : 0;
}
int advance_can_start(Behavior* behavior, BehaviorTree* tree, float dt) {
    Advance* const self = static_cast<Advance*>(behavior);
    if (int32_t(self->standing) > 60) return 0;
    if (self->task && (self->task->status == Status::Failed || self->task->status == Status::Done)) {
        self->task->status = Status::New;
        self->record->delay = 3;
        return 0;
    }
    if (!self->running()) self->way_is_free = has_room(self->owner.get(), Direction::Forward);
    Team* const team = team_of(team_manager(), self->owner.get());
    if (AIEntity* const ally = ally_in_front(team, self->owner.get(), 1)) {
        self->owner->ally_in_the_way = to_ptr(ally);
        return 0;
    }
    return behavior_can_start(self, tree, dt);
}
void advance_start(Behavior* behavior, BehaviorTree* tree, float dt) {
    Advance* const self = static_cast<Advance*>(behavior);
    behavior_start(self, tree, dt);
    AIEntity* const owner = self->owner.get();
    name_text(owner);
    TaskRunner* const tasks = owner->tasks.get();
    void* const target = owner->target.get();
    const Vec here = owner->position();
    copy_place(self->last, here);
    const Vec there = position_of(target);
    release(self->task);
    const uint32_t run = self->settings->has_animation ? self->settings->animation : owner->combat_animation(text::kRun);
    uint32_t afterwards = 0;
    if (!self->way_is_free) {
        afterwards = owner->combat_animation(text::kCombatIdle);
        if (!original::find_animation(afterwards)) afterwards = owner->combat_animation(text::kIdle);
    }
    self->replace(new_move_task(there, true, here, run, 0.5f, 1, afterwards));
    add_task(tasks, Task::MoveToPoint, self->task.get());
}
void advance_update(Behavior* behavior, BehaviorTree*, float) {
    Advance* const self = static_cast<Advance*>(behavior);
    count_standing(self, self->last, self->standing);
}

// ---- behaviours that only play an animation
namespace {
struct Animated : Behavior { uint32_t animation; };
void play(Behavior* self, uint32_t animation, float duration, Task task) {
    if (!self->task) self->replace(new_play_task(animation, duration, 1));
    self->give(task);
}
}
void play_task_update(Behavior* self, BehaviorTree*, float) {
    if (self->task && self->task->behavior != static_cast<Animated*>(self)->animation) self->task->behavior = static_cast<Animated*>(self)->animation;
}
int advance_to_melee_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t) {
    if (tree->owner->sight()->distance < s->max_range || !height_allows(tree, s) || !team_allows(tree, s)) return 0;
    return int(has_room(tree->owner.get(), Direction::Forward));
}
void advance_to_melee_start(Behavior* self, BehaviorTree* tree, float dt) {
    behavior_start(self, tree, dt);
    const uint32_t animation = self->settings->has_animation ? self->settings->animation : self->owner->combat_animation(text::kAdvance);
    static_cast<Animated*>(self)->animation = animation;
    release(self->task);
    play(self, animation, self->settings->max_active_time, Task::CombatAdjust);
}

// ---- CombatAdjust: keeps the distance of a fight
int combat_adjust_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t) {
    if (!height_allows(tree, s) || !team_allows(tree, s)) return 0;
    if (near_zero(float(s->max_range - x87(s->min_range)))) return 1;
    const float distance = tree->owner->sight()->distance;
    return distance < s->min_range || distance > s->max_range;
}
int combat_adjust_can_start(Behavior* self, BehaviorTree* tree, float dt) {
    if (!behavior_can_start(self, tree, dt)) return 0;
    const float distance = self->owner->sight()->distance;
    Direction d = Direction::None;
    if (distance < self->settings->min_range) d = Direction::Back;
    if (distance > self->settings->max_range) d = Direction::Forward;
    return int(has_room(self->owner.get(), d));
}
void combat_adjust_start(Behavior* behavior, BehaviorTree* tree, float dt) {
    Animated* const self = static_cast<Animated*>(behavior);
    behavior_start(self, tree, dt);
    const float distance = self->owner->sight()->distance;
    self->animation = self->owner->definition->animation_set;
    if (distance < self->settings->min_range) self->animation = name_hash(self->animation, ".retreat");
    if (distance > self->settings->max_range) self->animation = name_hash(self->animation, ".advance");
    play(self, self->animation, self->settings->max_active_time, Task::CombatAdjust);
}

// ---- MeleeBackout: steps back
int melee_backout_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t) {
    // The team has to refuse. Looks like a mistake, but it is what the game does.
    if (!height_allows(tree, s) || team_allows(tree, s)) return 0;
    return near_zero(float(s->max_range - x87(s->min_range))) || tree->owner->sight()->distance < s->min_range;
}
void melee_backout_start(Behavior* behavior, BehaviorTree* tree, float dt) {
    Animated* const self = static_cast<Animated*>(behavior);
    behavior_start(self, tree, dt);
    self->animation = name_hash(self->owner->definition->animation_set, ".retreat");
    play(self, self->animation, self->settings->max_active_time, Task::CombatAdjust);
}

// ---- Circle and Pace: walk around the target
namespace {
struct Circle : Behavior { float probability; uint32_t way; };
struct Pace : Behavior { enum : uint32_t { Turning, Walking, Blocked }; uint32_t phase, way, way_before; float duration; };
constexpr uint32_t kNobodyNear = 4;                        // answer of side_of_nearest; else 0 an ally on the left, 1 on the right
uint32_t random_way() { return next_random() & 0x80000000 ? kCircleLeft : kCircleRight; }
Direction direction_of(uint32_t way) { return way == kCircleRight ? Direction::Right : way == kCircleLeft ? Direction::Left : Direction::None; }
uint32_t side_of_ally(AIEntity* owner) { return side_of_nearest(team_of(team_manager(), owner), owner, 5.5f); }
Direction turn_round(uint32_t& way, Direction d) {
    if (way == kCircleRight) { way = kCircleLeft; return Direction::Left; }
    if (way == kCircleLeft) { way = kCircleRight; return Direction::Right; }
    return d;
}
void give_circle(Behavior* self, uint32_t way) { self->give(way == kCircleLeft ? Task::CircleLeft : Task::CircleRight); }
}
int circle_can_start(Behavior* behavior, BehaviorTree* tree, float dt) {
    Circle* const self = static_cast<Circle*>(behavior);
    if (!behavior_can_start(self, tree, dt)) return 0;
    if (self->task && self->running()) return 1;
    AIEntity* const owner = self->owner.get();
    const uint32_t side = side_of_ally(owner);
    if (side == kNobodyNear) self->way = random_way();
    else if (side == 0) self->way = kCircleRight;
    else if (side == 1) self->way = kCircleLeft;
    if (self->running()) return 1;
    Direction d = direction_of(self->way);
    if (has_room(owner, d)) return 1;
    if (side != kNobodyNear) return 0;
    d = turn_round(self->way, d);
    const auto& reach = original::reach(uint32_t(d));
    float distance = reach.distance;
    if (!owner->definition->movement) distance = distance * x87(0.333333343f);
    return has_room(owner, reach.degrees, distance) != 0;
}
void circle_start(Behavior* behavior, BehaviorTree* tree, float dt) {
    Circle* const self = static_cast<Circle*>(behavior);
    behavior_start(self, tree, dt);
    name_text(self->owner.get());
    release(self->task);
    self->replace(new_attack_task(self->way));
    give_circle(self, self->way);
}
int pace_can_start(Behavior* behavior, BehaviorTree* tree, float) {
    Pace* const self = static_cast<Pace*>(behavior);
    AIEntity* const owner = self->owner.get();
    if (self->settings->force_active || self->record->delay != 0) return 0; // the other way round than in other behaviours
    if (self->settings->check_team && !may_use_behavior(team_manager(), owner, self->name, 1)) return 0;
    if (self->task && self->running()) return 1;
    const uint32_t side = side_of_ally(owner);
    if (side == kNobodyNear) {
        const bool keep = tree->previous.value == guest::to_guest(self) && int32_t(next_random()) < 0;
        if (!keep) self->way = random_way();
    } else if (side == 0) self->way = kCircleRight;
    else if (side == 1) self->way = kCircleLeft;
    if (self->running()) return 1;
    const Direction d = direction_of(self->way);
    if (has_room(owner, d)) return 1;
    return has_room(owner, turn_round(self->way, d)) != 0;
}
int pace_running(Behavior* behavior) {
    const Pace* const self = static_cast<Pace*>(behavior);
    return self->task && self->phase != Pace::Blocked && (self->task->status == Status::Running || self->task->status == Status::Done);
}
void pace_walk(Behavior* behavior) {
    Pace* const self = static_cast<Pace*>(behavior);
    self->phase = Pace::Walking;
    release(self->task);
    self->replace(new_attack_task(self->way));
    give_circle(self, self->way);
}
void pace_start(Behavior* behavior, BehaviorTree* tree, float dt) {
    Pace* const self = static_cast<Pace*>(behavior);
    behavior_start(self, tree, dt);
    AIEntity* const owner = self->owner.get();
    name_text(owner);
    TaskRunner* const tasks = owner->tasks.get();
    release(self->task);
    const BehaviorSettings* const s = self->settings.get();
    self->duration = 0;
    if (s->max_active_time > s->min_active_time) self->duration = float(random_between(s->min_active_time, s->max_active_time));
    if (tree->previous.value == guest::to_guest(self) && self->way == self->way_before) {
        self->record->countdown = self->duration;
        pace_walk(self);
        return;
    }
    self->way_before = self->way;
    self->phase = Pace::Turning;
    const uint32_t turn = owner->combat_animation(self->way == kCircleLeft ? text::kTurnLeft : text::kTurnRight);
    self->replace(new_play_task(turn, 0, 1, 0.150000006f));
    add_task(tasks, Task::PlayAnim, self->task.get());
}
void pace_update(Behavior* behavior, BehaviorTree*, float) {
    Pace* const self = static_cast<Pace*>(behavior);
    if (self->task->status != Status::Done) return;
    if (self->phase == Pace::Turning) {
        self->record->countdown = self->duration;
        pace_walk(self);
    } else if (self->phase == Pace::Walking) {
        const auto reach = original::reach(self->owner->turn_direction);
        pace_walk(self);
        if (self->record->countdown == 0 || !has_room(self->owner.get(), reach.degrees, reach.distance)) self->phase = Pace::Blocked;
    }
}

// ---- Flee
int flee_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) { return tree->owner->target ? common_condition(tree, s, node) : 0; }
int flee_can_start(Behavior* self, BehaviorTree* tree, float dt) {
    const BehaviorSettings* const s = settings_of_node(tree, self->node);
    const float far = s->flee_max_distance > 0 ? s->flee_max_distance : 9.85000038f;
    if (self->owner->sight()->distance > far) return 0;
    if (!self->settings->ignore_flee_health_check) {
        void* const damage = &self->owner->damage_interface;
        const float health = port::virtual_call<float>(damage, 1, 0);
        const x87 most = port::virtual_call<float>(damage, 2, 0);
        if (health / most > 0.100000001f) return 0;
    }
    return behavior_can_start(self, tree, dt);
}
void flee_start(Behavior* self, BehaviorTree* tree, float dt) {
    behavior_start(self, tree, dt);
    AIEntity* const owner = self->owner.get();
    name_text(owner);
    TaskRunner* const tasks = owner->tasks.get();
    const uint32_t retreat = name_hash(owner->definition->animation_set, ".retreat");
    Vec away = owner->sight()->direction;
    if (!is_nowhere(away)) normalize(away);
    across(&away, &owner->up, &away);
    const float x = away.x * x87(1.5f), y = away.y * x87(1.5f), z = away.z * x87(1.5f);
    const Vec here = owner->position();
    const Vec to{float(here.x + x87(x)), float(here.y + x87(y)), float(here.z + x87(z)), 0};
    release(self->task);
    self->replace(new_move_task(to, true, here, retreat, 0.100000001f));
    add_task(tasks, Task::Fallback, self->task.get());
}

// ---- flying
int fly_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) { return zge::find_path(tree->owner->path) ? common_condition(tree, s, node) : 0; }
int fly_can_start(Behavior* self, BehaviorTree* tree, float dt) {
    if (self->settings->play_once && self->running() && self->owner->sight()->local_direction.z < 0 && self->owner->sight()->distance > self->settings->leash) return 0;
    return behavior_can_start(self, tree, dt);
}
void fly_start(Behavior* self, BehaviorTree* tree, float dt) {
    behavior_start(self, tree, dt);
    AIEntity* const owner = self->owner.get();
    name_text(owner);
    release(self->task);
    const BehaviorSettings* const s = self->settings.get();
    AttackTask* const t = new_attack_task(s->animation);
    t->behavior = self->name;
    t->detail = owner->path;
    t->stance = s->stance;
    t->number_1c = s->velocity;
    t->number_20 = s->leash;
    t->number_24 = s->velocity_2;
    self->replace(t);
    self->give(Task::FlyOnSpline);
}
int fly_down_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t) {
    AIEntity* const owner = tree->owner.get();
    const float home = owner->home().y, here = owner->position().y;
    if (s->max_range != 0) {
        const x87 below = home - x87(here);
        if (below > s->max_vert_range || below < s->min_vert_range) return 0;
    }
    return !owner->target || (range_allows(tree, s) && team_allows(tree, s));
}
// Not higher than the greatest range, and like every move towards a target.
int fly_up_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t) {
    AIEntity* const owner = tree->owner.get();
    if (owner->position().y > s->max_range) return 0;
    return !owner->target || (range_allows(tree, s) && team_allows(tree, s));
}
void fly_up_start(Behavior* self, BehaviorTree* tree, float dt) {
    behavior_start(self, tree, dt);
    AIEntity* const owner = self->owner.get();
    TaskRunner* const tasks = owner->tasks.get();
    const float height = owner->position().y - x87(self->settings->max_range);
    AttackTask* t = static_cast<AttackTask*>(self->task.get());
    if (!t) self->replace(t = new_attack_task(name_hash(0, "Action_FlyUp")));
    t->number_1c = height;
    t->number_20 = -self->settings->velocity;
    t->number_24 = -self->settings->velocity_2;
    t->number_28 = 0;
    add_task(tasks, Task(0x18), t);                        // FlyUp
}
void fly_down_start(Behavior* self, BehaviorTree* tree, float dt) {
    behavior_start(self, tree, dt);
    AIEntity* const owner = self->owner.get();
    TaskRunner* const tasks = owner->tasks.get();
    const float home = owner->home().y;
    AttackTask* t = static_cast<AttackTask*>(self->task.get());
    if (!t) self->replace(t = new_attack_task(name_hash(0, "Action_FlyDown")));
    t->number_1c = home;
    t->number_20 = self->settings->velocity;
    t->number_24 = self->settings->velocity_2;
    t->number_28 = 1;
    add_task(tasks, Task::FlyDown, t);
}
int fly_vreg_condition(BehaviorTree* tree, BehaviorSettings*, uint32_t) { return zge::find_path(tree->owner->path) != nullptr; }
void fly_vreg_start(Behavior* self, BehaviorTree* tree, float dt) {
    behavior_start(self, tree, dt);
    AIEntity* const owner = self->owner.get();
    name_text(owner);
    release(self->task);
    const BehaviorSettings* const s = self->settings.get();
    AttackTask* const t = new_attack_task(s->animation);
    t->behavior = self->name;
    t->detail = owner->path;
    t->stance = s->stance;
    t->number_1c = s->velocity;
    t->number_20 = s->velocity_2;
    t->number_24 = s->min_range;
    t->number_28 = s->max_range;
    t->number_2c = s->init_velocity;
    t->number_30 = s->init_range;
    self->replace(t);
    self->give(Task::FlyOnSplineVReg);
}

// ---- GuardPoint: stays near a place, or near the target
namespace {
struct GuardPoint : Behavior { uint32_t unknown_34[3]; Vec place; addr nav_node; };
static_assert(offsetof(GuardPoint, nav_node) == 0x50);
constexpr uint32_t kGuardTarget = name_hash(0, "GuardTarget");
} // namespace
int sector_of(const Vec* middle, const Vec* place, int four_only) {
    const float x = place->x - x87(middle->x), z = place->z - x87(middle->z);
    const float width = absolute(x), depth = absolute(z);
    const int side = x > 0 ? 2 : 6, ahead = z > 0 ? 0 : 4;
    if (four_only) return width <= depth ? ahead : side;
    if (near_zero(x)) return ahead;
    const x87 slope = x87(width) / depth;
    if (slope < 0.414200008f) return ahead;                // tangent of 22.5 degrees
    if (!(slope < 2.41400003f)) return side;               // and of 67.5
    return ahead ? (x > 0 ? 3 : 5) : (x > 0 ? 1 : 7);
}
int target_sector(Behavior* behavior) {
    GuardPoint* const self = static_cast<GuardPoint*>(behavior);
    AIEntity* const owner = self->owner.get();
    if (void* const target = owner->target.get()) {
        if (self->settings->ex_data == kGuardTarget) { const Vec& here = owner->position(); return sector_of(&position_of(target), &here, 0); }
        const Vec& there = position_of(target);
        return sector_of(&owner->home(), &there, 0);
    }
    const Vec& here = owner->position();
    return sector_of(&owner->home(), &here, 0);
}
int own_sector(Behavior* self) {
    AIEntity* const owner = self->owner.get();
    void* const target = owner->target.get();
    const Vec& here = owner->position();
    return sector_of(target && self->settings->ex_data == kGuardTarget ? &position_of(target) : &owner->home(), &here, 0);
}
void place_in_sector(Behavior* self, int sector, float radius, Vec* at) {
    Vec& to = *at;
    AIEntity* const owner = self->owner.get();
    const Vec& middle = self->settings->ex_data == kGuardTarget ? position_of(owner->target.get()) : owner->home();
    to.x = middle.x, to.y = middle.y, to.z = middle.z;
    to.y = owner->position().y + x87(0.0500000007f);
    const x87 r = radius, slanted = sector & 1 ? r * 0.707099974f : r;
    switch (sector) {
    case 0: to.z = slanted + to.z; break;
    case 1: to.z = slanted + to.z; to.x = slanted + to.x; break;
    case 2: to.x = slanted + to.x; break;
    case 3: to.z = to.z - slanted; to.x = slanted + to.x; break;
    case 4: to.z = to.z - slanted; break;
    case 5: to.z = to.z - slanted; to.x = to.x - slanted; break;
    case 6: to.x = to.x - slanted; break;
    case 7: to.z = slanted + to.z; to.x = to.x - slanted; break;
    default: break;
    }
}
static addr free_place(AIEntity* owner, Vec& place) {
    return find_nav_node(0, &place, nullptr, 1) ? has_place(owner, &place, 0, owner) : 0;
}
// Tries all eight sectors, beginning with the best one and then to both sides in random order.
addr choose_guard_place(Behavior* behavior) {
    GuardPoint* const self = static_cast<GuardPoint*>(behavior);
    const int start = target_sector(self);
    const float radius = self->settings->leash * x87(0.850000024f);
    int above = 0, below = start, side = 1, sector = start;
    addr node = 0;
    for (int i = 0; i < 8 && !node; ++i) {
        if (i > 0) {
            if (i & 1) {
                const bool up = next_random() & 1;
                ++above;
                --below;
                sector = up ? start + above : below;
                side = up ? -1 : 1;
            } else sector = side * above + start;
            if (sector < 0) sector += 8;
            else if (sector > 7) sector %= 8;
        }
        place_in_sector(self, sector, radius, &self->place);
        node = free_place(self->owner.get(), self->place);
    }
    self->nav_node = node;
    if (node) spread_out(0, self->place, 0);
    return node;
}
void guard_point_reset(Behavior* self) {
    behavior_reset(self);
    static_cast<GuardPoint*>(self)->nav_node = 0;
}
int guard_point_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    return is_nowhere(tree->owner->home()) && !s->ex_data ? 0 : common_condition(tree, s, node);
}
int guard_point_can_start(Behavior* behavior, BehaviorTree* tree, float dt) {
    GuardPoint* const self = static_cast<GuardPoint*>(behavior);
    if (!behavior_can_start(self, tree, dt)) return 0;
    AIEntity* const owner = self->owner.get();
    const BehaviorSettings* const s = self->settings.get();
    void* const target = owner->target.get();
    float x, z;
    if (s->ex_data == kGuardTarget) {
        if (!target) return 0;
        const Vec& here = owner->position();
        const Vec& there = position_of(target);
        x = there.x - x87(here.x), z = there.z - x87(here.z);
    } else {
        if (s->ex_data) return 0;
        const Vec& here = owner->position();
        const Vec& home = owner->home();
        x = home.x - x87(here.x), z = home.z - x87(here.z);
    }
    const bool outside = x87(s->leash) * s->leash < x87(z) * z + x87(x) * x;
    if (!outside && !target) return 0;
    if (outside || (self->active && self->task && self->task->status == Status::Running)) {
        if (self->nav_node) return 1;
        return int(choose_guard_place(self));
    }
    const TargetInfo* const sight = owner->sight();
    const float inward = x87(z) * sight->direction.z + x87(x) * sight->direction.x + sight->direction.y * x87(0);
    if (inward / x87(owner->sight()->distance) < s->leash * x87(-0.5f)) return 0;
    const int wanted = target_sector(self);
    int turn = wanted - own_sector(self);
    if (turn == 0) return 0;
    if (turn < 0) turn += 8;
    if (turn <= 1 || turn == 7) {
        Local<Vec> next;
        place_in_sector(self, wanted, float(s->leash * x87(0.850000024f)), &*next);
        free_place(owner, *next);                          // the answer is not used
    }
    return int(choose_guard_place(self));
}
void guard_point_start(Behavior* behavior, BehaviorTree* tree, float dt) {
    GuardPoint* const self = static_cast<GuardPoint*>(behavior);
    behavior_start(self, tree, dt);
    AIEntity* const owner = self->owner.get();
    TaskRunner* const tasks = owner->tasks.get();
    const Vec here = owner->position();
    release(self->task);
    uint32_t animation = owner->combat_animation(text::kRun);
    if (self->settings->has_animation) animation = self->settings->animation;
    else if (squared_zyx(self->place.x - x87(here.x), self->place.y - x87(here.y), self->place.z - x87(here.z)) < 4) animation = owner->combat_animation(text::kWalk);
    self->replace(new_move_task(self->place, false, here, animation));
    add_task(tasks, Task::MoveToPoint, self->task.get());
}

// ---- MoveToStart and the distance to it
static bool leash_reaches(AIEntity* entity, const BehaviorSettings* s, const Vec& here) {
    const Vec& home = entity->home();
    return x87(s->leash) * s->leash >= squared_zyx(home.x - x87(here.x), home.y - x87(here.y), home.z - x87(here.z));
}
int outside_leash_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    AIEntity* const owner = tree->owner.get();
    if (is_nowhere(owner->home())) return 1;
    return rested_condition(tree, s, node) && leash_reaches(owner, s, owner->position());
}
int inside_leash_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    AIEntity* const owner = tree->owner.get();
    if (is_nowhere(owner->home())) return 0;
    if (!rested_condition(tree, s, node)) return 0;
    const Vec& here = owner->position();
    const Vec& home = owner->home();
    return x87(s->leash) * s->leash <= squared_zyx(home.x - x87(here.x), home.y - x87(here.y), home.z - x87(here.z));
}
int target_inside_leash_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    AIEntity* const owner = tree->owner.get();
    if (!owner->target || is_nowhere(owner->home()) || !rested_condition(tree, s, node)) return 0;
    const Vec& there = position_of(owner->target.get());
    const Vec& home = owner->home();
    return x87(s->leash) * s->leash <= squared_zyx(home.x - x87(there.x), home.y - x87(there.y), home.z - x87(there.z));
}
int move_to_start_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    const Vec& home = tree->owner->home();
    const Vec& none = original::nowhere();
    if (near_zero(float(home.x - x87(none.x))) && near_zero(float(home.y - x87(none.y))) && near_zero(float(home.z - x87(none.z)))) return 0;
    return common_condition(tree, s, node);
}
void move_to_start_start(Behavior* self, BehaviorTree* tree, float dt) {
    behavior_start(self, tree, dt);
    AIEntity* const owner = self->owner.get();
    name_text(owner);
    TaskRunner* const tasks = owner->tasks.get();
    const Vec here = owner->position();
    release(self->task);
    uint32_t animation = owner->combat_animation(text::kRun);
    if (self->settings->has_animation) animation = self->settings->animation;
    const Vec home = owner->home();
    self->replace(new_move_task(home, false, here, animation));
    add_task(tasks, Task::MoveToPoint, self->task.get());
}
void move_to_start_end(Behavior* self) {
    if (!self->task || self->settings->ex_data == name_hash(0, "DontReset")) return;
    if (self->task->status == Status::Done || self->task->status == Status::Running) self->owner->set_home(&original::nowhere());
}

// ---- Patrol
int patrol_can_start(Behavior* self, BehaviorTree* tree, float dt) {
    AIEntity* const owner = self->owner.get();
    if (!zge::find_path(owner->path)) return 0;
    if (void* const target = owner->target.get())
        if (target_info(target_manager(), owner, target)->flags & TargetInfo::Unknown2) return 0;
    return behavior_can_start(self, tree, dt);
}
void patrol_start(Behavior* self, BehaviorTree* tree, float dt) {
    behavior_start(self, tree, dt);
    AIEntity* const owner = self->owner.get();
    name_text(owner);
    TaskRunner* const tasks = owner->tasks.get();
    if (tasks->current == uint32_t(Task::Patrol)) return;
    if (!self->task) {
        AttackTask* const t = new_attack_task(0);
        t->detail = owner->path;
        self->replace(t);
    }
    add_task(tasks, Task::Patrol, self->task.get());
}

// ---- Search: goes where the target was last seen, or from place to place
namespace { struct Search : Behavior { uint32_t place; }; }
void forget_place_reset(Behavior* self) {
    behavior_reset(self);
    static_cast<Search*>(self)->place = 0;
}
int search_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    AIEntity* const owner = tree->owner.get();
    if (!owner->target || owner->sight()->flags & TargetInfo::Aware || !(owner->sight()->flags & TargetInfo::KnowsPlace)) return 0;
    return common_condition(tree, s, node);
}
void search_finish(Behavior* behavior) {
    Search* const self = static_cast<Search*>(behavior);
    if (!(self->owner->flags_508 & AIEntity::Unknown508_4) && self->place) leave_patrol_place(ai_places(), self->place);
    self->place = 0;
    self->restart_delay();
}
void search_start(Behavior* self, BehaviorTree* tree, float dt) {
    behavior_start(self, tree, dt);
    AIEntity* const owner = self->owner.get();
    name_text(owner);
    void* const target = owner->target.get();
    TaskRunner* const tasks = owner->tasks.get();
    Local<Vec> here, to;
    *here = owner->position();
    bool to_is_local = true, found = false;
    if (closest_observer(target_manager(), target) == owner) {
        if (owner->sight()->flags & TargetInfo::KnowsPlace) {
            *to = owner->sight()->last_place;
            to_is_local = false;
        } else *to = *here;
        found = find_nav_node(0, &*to, nullptr, 1) != 0;
    }
    if (!found) {
        const auto go = [&](const Vec& v) { to->x = v.x, to->y = v.y, to->z = v.z; };
        if (Vec* const place = find_patrol_place(ai_places(), &*here, 1, 30)) {
            go(*place);
            occupy_patrol_place(ai_places(), place);
        } else {
            const addr node = nearest_nav_node(&*here);
            const zge::NavPoint& point = *guest::ptr<zge::NavPoint>(node);
            addr near[10];
            uint32_t count = 0;
            for (uint32_t i = 0; i < point.link_count && i < 10; ++i) near[count++] = nav_neighbour(&point, i);
            go(guest::ref<Vec>(count ? near[next_random() % count] : node));
        }
    }
    if (!self->task) {
        const uint32_t forward = name_hash(owner->definition->animation_set, ".search.moveForward");
        self->replace(new_move_task(*to, to_is_local, *here, forward, 0.100000001f));
    } else {
        MoveTask* const t = static_cast<MoveTask*>(self->task.get());
        if (to_is_local) copy_place(t->to, *to);
        else t->to = *to;
        copy_place(t->from, *here);
    }
    add_task(tasks, Task::Search, self->task.get());
}
} // namespace xmn::world
