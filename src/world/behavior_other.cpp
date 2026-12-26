#include "world/level_things.h"
#include "world/behaviors.h"

namespace xmn::world {
using zge::name_hash;
// ---- standing and playing animations
void despawn_start(Behavior* self, BehaviorTree* tree, float dt) {
    behavior_start(self, tree, dt);
    name_text(tree->owner.get());
    add_task(tree->owner->tasks.get(), Task::Despawn, nullptr);
}
namespace {
uint32_t idle_animation(const Behavior* self) {
    return self->settings->has_animation ? self->settings->animation : name_hash(self->owner->definition->animation_set, ".idle");
}
struct PlaceAnimated : Behavior { uint32_t unknown_34[3]; Vec place; uint32_t has_place; };
static_assert(offsetof(PlaceAnimated, has_place) == 0x50);
}
void idle_start(Behavior* self, BehaviorTree* tree, float dt) {
    behavior_start(self, tree, dt);
    name_text(self->owner.get());
    const BehaviorSettings* const s = self->settings.get();
    if (!self->task) self->replace(new_play_task(idle_animation(self), s->max_active_time != 0 ? s->max_active_time : 0, s->face_target));
    self->give(Task::Idle);
}
void place_flag_reset(Behavior* self) {
    behavior_reset(self);
    static_cast<PlaceAnimated*>(self)->has_place = 0;
}
void play_anim_start(Behavior* behavior, BehaviorTree* tree, float dt) {
    PlaceAnimated* const self = static_cast<PlaceAnimated*>(behavior);
    behavior_start(self, tree, dt);
    name_text(self->owner.get());
    const BehaviorSettings* const s = self->settings.get();
    release(self->task);
    PlayTask* const t = new_play_task(idle_animation(self), s->max_active_time != 0 ? s->max_active_time : 0, s->face_target, s->anim_blend_value);
    if (self->has_place) {
        t->place = self->place;
        t->has_place = 1;
    }
    self->replace(t);
    self->give(s->ex_data == name_hash(0, "interrupt") ? Task::PlayAnimInterrupt : Task::PlayAnim);
}
void play_anim_update(Behavior* self, BehaviorTree*, float) {
    if (self->task && self->task->status == Status::Interrupted) self->give(Task::PlayAnim);
}
int play_anim_message(Behavior* behavior, Message* m) {
    if (m->name != 0xad125cd) return 0;
    PlaceAnimated* const self = static_cast<PlaceAnimated*>(behavior);
    if (const Vec* const place = guest::ptr<Vec>(guest::ref<addr>(m->data + 8))) {
        self->place.x = place->x, self->place.y = place->y, self->place.z = place->z;
        self->has_place = 1;
    }
    return 1;
}
int survival_can_start(Behavior* self, BehaviorTree* tree, float dt) {
    const TaskRunner* const tasks = self->owner->tasks.get();
    if (tasks && tasks->current != uint32_t(Task::Unknown1c) && tasks->current != uint32_t(Task::Fallback)) return 1;
    return tasks ? behavior_can_start(self, tree, dt) : 1;
}
int state_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t) { return tree->owner->state == s->state; }

// ---- impulses that wait for something
int message_activated_can_start(Behavior* self, BehaviorTree* tree, float dt) {
    if (!behavior_can_start(self, tree, dt)) {
        self->record->active_for = -1;
        self->record->message_received = 0;
    }
    return int(self->record->message_received);
}
int message_activated_message(Behavior* self, Message* m) {
    if (m->name == kActivationMessage) {
        if (self->settings->max_active_time > 0) choose_active_time(self->record.get());
        self->record->message_received = 1;
    } else if (m->name == kDeactivationMessage) self->record->message_received = 0;
    return 0;
}
static void count(BehaviorTree* tree, uint32_t node) { count_use(tree->nodes.get(), tree->owner.get(), int32_t(node)); }
int delayed_routing_can_start(Behavior* self, BehaviorTree* tree, float) {
    if (self->record->countdown != 0) return 0;
    count(tree, self->node);
    return 1;
}
int delayed_routing_message(Behavior* self, Message* m) {
    const BehaviorSettings* const s = self->settings.get();
    if (m->name == kDeactivationMessage) self->record->countdown = -1;
    else if (m->name == kActivationMessage && s->delay_time > 0) {
        x87 wait = s->delay_time;                          // min_active_time is how much it varies here
        if (s->min_active_time != 0) {
            const x87 longest = s->min_active_time + wait, shortest = wait - s->min_active_time;
            wait = random_part() * (longest - shortest) + shortest;
        }
        self->record->countdown = wait;
    }
    return 0;
}
int evade_state_off_can_start(Behavior* self, BehaviorTree*, float) {
    self->owner->blocking = 0;
    return 0;
}

// ---- impulses that act when the tree asks for their condition; they never start
static void send(BehaviorTree* tree, const BehaviorSettings* s, uint32_t message) {
    struct Address { uint32_t routing_key, one; };
    Local<Address> to;
    *to = {uint32_t(s->routing_key), 1};
    Local<Message> m;
    *m = {message, guest::to_guest(&*to)};
    tree_message(tree, 0xdc2d6b5, &*m);
}
int send_activation_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) { send(tree, s, kActivationMessage); count(tree, node); return 0; }
int send_deactivation_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) { send(tree, s, kDeactivationMessage); count(tree, node); return 0; }
int change_state_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    tree->owner->call<void>(84, s->state);
    count(tree, node);
    return 0;
}
int set_mask_bit_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    tree->mask |= mask_of_key(s->ex_data);
    count(tree, node);
    return 0;
}
int clear_mask_bit_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    tree->mask &= ~mask_of_key(s->ex_data);
    count(tree, node);
    return 0;
}
int reset_times_played_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    const BehaviorNode* const other = node_with_key(tree->nodes.get(), node, uint32_t(s->routing_key));
    forget_uses(tree->nodes.get(), tree->owner.get(), other->index);
    return 0;
}
int send_script_message_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    send_script_message(s->ex_data, tree->owner.get());
    count(tree, node);
    return 0;
}
static bool rests(BehaviorTree* tree, uint32_t node) { return find_record(tree->owner->behavior_records.get(), node)->delay == 0; }
int check_variable_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    if (!rests(tree, node)) return 0;
    count(tree, node);
    return tree->owner->call<int>(85, s->ex_data);
}
int set_variable_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    if (rests(tree, node)) {
        tree->owner->call<void>(86, s->ex_data);
        count(tree, node);
    }
    return 0;
}
int call_check_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t) { return tree->owner->call<int>(85, s->ex_data); }

// ---- conditions that look at the health
namespace {
constexpr uint32_t kPoolSize = 0x44, kInvulnerable = 0x20, kUsed = 1, kEmpty = 0x80;
uint32_t& pool_flags(AIEntity* owner, uint32_t pool) {
    const addr damageable = port::virtual_call<addr>(&owner->damage_interface, 9);
    return guest::ref<uint32_t>(damageable + 8 + pool * kPoolSize);
}
}
int shield_down_condition(BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    AIEntity* const owner = tree->owner.get();
    return pool_flags(owner, 3) & kUsed && pool_flags(owner, 3) & kEmpty ? rested_condition(tree, s, node) : 0;
}
int set_vulnerable_condition(BehaviorTree* tree, BehaviorSettings*, uint32_t) {
    AIEntity* const owner = tree->owner.get();
    uint32_t& flags = pool_flags(owner, 0);
    if (owner->flags_504 & AIEntity::Unknown10) flags |= kInvulnerable;
    else flags &= ~kInvulnerable;
    return 0;
}
int target_unknown_10_condition(BehaviorTree* tree, BehaviorSettings*, uint32_t) {
    const auto* const target = reinterpret_cast<const AIEntity*>(tree->owner->target.get()); // only trees of enemies that fight others ask this
    return target && target->flags_504 & AIEntity::Unknown10;
}
} // namespace xmn::world
