#include "movement/proxy.h"
#include "zge/entity.h"
#include "world/behavior_tree.h"
#include "world/entity.h"
#include "world/places.h"
#include "world/sights.h"
#include "world/teams.h"

namespace xmn::world {
// ---- records of an entity
void choose_active_time(BehaviorRecord* record) {
    record->active_for = 0;
    record->active_time = random_between(record->random_min, record->random_max);
}
int within_active_time(const BehaviorSettings* settings, const BehaviorRecord* record) {
    if (record->active_for < 0) return true;
    const float most = record->has_random_active_time != 0 ? record->active_time : settings->max_active_time;
    return near_zero(most) || !(record->active_for > most);
}
BehaviorSettings* settings_of_node(BehaviorTree* tree, uint32_t node) { return settings_at(tree->nodes.get(), int32_t(node)); }

// ---- conditions
x87 target_speed_factor(AIEntity* entity) {
    void* const character = original::cast<void>(entity->target.get(), original::kCharacterType);
    if (!character) return 0;
    constexpr uint32_t kProxy = 59;                        // slot of a character
    const movement::Vector speed = *port::virtual_call<const movement::Proxy*>(character, kProxy)->get_speed();
    Local<Vec> back, turn, local;
    *back = {-speed.x, 0, -speed.z, 0};
    port::virtual_call<int>(entity, zge::Entity::GetTurn, &*turn);
    to_local(&*local, &*turn, &*back);
    const x87 factor = x87(local->z) * (1.0f / 7);
    if (factor > 1) return 1;
    return factor < -1 ? x87(-1) : factor;
}
int range_allows(BehaviorTree* tree, BehaviorSettings* s) {
    if (near_zero(float(s->max_range - x87(s->min_range)))) return true;
    const float distance = tree->owner->sight()->distance;
    x87 adjust = 0;
    if (s->dist_adjust_pct != 0) adjust = target_speed_factor(tree->owner.get()) * x87(s->dist_adjust_pct);
    if (distance < s->min_range) return false;
    return !(s->max_range > s->min_range && adjust + s->max_range < distance);
}
int height_allows(BehaviorTree* tree, BehaviorSettings* s) {
    if (near_zero(float(s->max_vert_range - x87(s->min_vert_range)))) return true;
    AIEntity* const owner = tree->owner.get();
    void* const target = owner->target.get();
    const Vec& here = owner->position();
    const x87 above = here.y - x87(position_of(target).y);
    return above > s->min_vert_range && !(above > s->max_vert_range);
}
int team_allows(BehaviorTree* tree, BehaviorSettings* s) {
    if (!s->max_num_allowed || s->link_key == -1) return true;
    Team* const team = team_of(team_manager(), tree->owner.get());
    if (!team) return true;
    const BehaviorSettings* const other = settings_with_key(tree->nodes.get(), 0, uint32_t(s->link_key));
    if (!other) return true;
    return count_in_range(team, tree->owner.get(), other->min_range, other->max_range) < int32_t(s->max_num_allowed);
}
int angle_allows(BehaviorTree* tree, BehaviorSettings* s) {
    if (near_zero(s->max_angle_off)) return true;
    const Vec& there = tree->owner->sight()->local_direction;
    const x87 degrees = angle_steps(zge::arc_tangent(there.x, there.z) * kStepsPerRadian) * x87(kDegreesPerStep);
    return !(degrees < -x87(s->max_angle_off)) && !(degrees > s->max_angle_off);
}
int common_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t) {
    if (!tree->owner->target || s->force_active) return 1;
    return range_allows(tree, s) && height_allows(tree, s) && team_allows(tree, s) && angle_allows(tree, s);
}
int rested_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    if (!common_condition(tree, s, node)) return 0;
    const BehaviorRecord* const record = find_record(tree->owner->behavior_records.get(), node);
    return record->delay == 0 && within_active_time(s, record);
}

// ---- functions of the class
void behavior_forget(Behavior* self) {
    behavior_registry();                         // creates it when it is missing
    if (self->active) self->call<void>(2);
    self->call<void*>(0, 1);
}
Behavior* destroy_base_behavior(Behavior* self, uint32_t with_memory) {
    constexpr addr kBehaviors = 0x8cb4f0;                  // their pool
    BehaviorRecord* const record = self->record.get();
    self->table = original::kBehaviorTable;
    record->active_for = -1;
    if (with_memory & 1) give(guest::ref<Pool>(kBehaviors), self);
    return self;
}
void behavior_reset(Behavior* self) {
    if (self->active) {
        self->restart_delay();
        self->call<void>(7);
        self->call<void>(8);
    }
    release(self->task);
    self->active = 0;
    self->last_status = 0;
    self->updates = 0;
}
int team_has_place(Behavior* self) {
    return !self->settings->check_team || may_use_behavior(team_manager(), self->owner.get(), self->name, 1);
}
int behavior_can_start(Behavior* self, BehaviorTree*, float) {
    if (self->settings->force_active) return 1;
    return self->record->delay == 0 && within_active_time(self->settings.get(), self->record.get()) && team_has_place(self);
}
int behavior_running(Behavior* self) {
    return self->task && self->task->status == Status::Running && within_active_time(self->settings.get(), self->record.get());
}
void behavior_start(Behavior* self, BehaviorTree*, float) {
    name_text(self->owner.get());
    if (!self->active) choose_active_time(self->record.get());
    self->active = 1;
    if (self->task && self->task->status == Status::Running) release(self->task);
}
void behavior_finish(Behavior* self) { self->restart_delay(); }
void behavior_restart_delay(Behavior* self) { if (self->record) self->record->delay = self->settings->delay_time; }
int behavior_message(Behavior*, Message* m) { return m->name == kActivationMessage; }
int impulse_has_route(Behavior* self, BehaviorTree* tree) { return settings_of_node(tree, self->node)->routing_key != -1; }

int behavior_attack_has_room(Behavior* self) {
    const AttackInfo* const attack = find_attack(self->owner.get(), self->settings->attack_data);
    if (self->running() || !attack) return 1;
    Direction d;
    if (!direction_named(attack->direction, d) || d == Direction::None) return 1;
    return has_room(self->owner.get(), d) != 0;
}
void count_times(BehaviorRecord* r, float dt) {
    const auto count_down = [dt](float& t) {
        if (t > 0) if (t = t - x87(dt); t < 0) t = 0;
    };
    count_down(r->delay);
    if (r->active_for >= 0) r->active_for = dt + x87(r->active_for);
    count_down(r->countdown);
}
} // namespace xmn::world
