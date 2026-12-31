#pragma once
// Behaviours: what an enemy does next. A tree of them (assets/BTrees/*.xml) is asked in order; the first that can start gives the entity a task.
// "Impulses" are behaviours that act at once. Every class of the original is a set of functions here, bound to the places of its table.
#include "world/ai_task.h"
#include "zge/text.h"

namespace xmn::world {
// Attributes of a behaviour in the tree file; the names are those of the file.
struct BehaviorSettings {
    uint32_t check_team, unknown_04, has_attack_data, has_animation, interruptible, play_once, impulse, container, lockout, face_target;
    float probability, min_range, max_range, init_range, min_vert_range, max_vert_range, dist_adjust_pct, max_angle_off, delay_time, min_active_time, max_active_time;
    float velocity, velocity_2, init_velocity, leash;
    uint32_t max_num_allowed, repeat, scheme, attack_data, animation;
    int32_t routing_key, link_key;                         // -1: none
    uint32_t block_key, my_key, chatter_key, play_director_set, stop_director_set, ex_data, stance, shoot_mode;
    float low_health_fraction, low_ammo_fraction;
    uint32_t ignore_flee_health_check;
    float flee_max_distance;
    uint32_t force_active;
    float anim_blend_value, random_active_time_min, random_active_time_max;
    uint32_t has_random_active_time, state, mask;
};
static_assert(offsetof(BehaviorSettings, delay_time) == 0x48 && offsetof(BehaviorSettings, leash) == 0x60 && offsetof(BehaviorSettings, attack_data) == 0x70);
static_assert(offsetof(BehaviorSettings, link_key) == 0x7c && offsetof(BehaviorSettings, ex_data) == 0x94 && offsetof(BehaviorSettings, force_active) == 0xb0);
static_assert(offsetof(BehaviorSettings, state) == 0xc4);

// What an entity remembers of one behaviour, also while the behaviour is not there.
struct BehaviorRecord {
    addr table;
    float active_time, has_random_active_time, random_max, random_min;
    float delay;                                           // counts down; while it is not 0 the behaviour stays off
    float active_for;                                      // below 0: not active
    float countdown;                                       // for the behaviour's own use
    uint32_t message_received;
};
static_assert(offsetof(BehaviorRecord, message_received) == 0x20);

constexpr uint32_t kReactionMessage = 0x463b8bb;        // an attack or an animation has come to its moment
void count_times(BehaviorRecord*, float dt);
struct Behavior {
    addr table;
    Ptr<AIEntity> owner;
    uint32_t name, block_key_before, active, node;
    Ptr<TaskData> task;
    uint32_t unknown_1c;
    Ptr<BehaviorSettings> settings;
    Ptr<BehaviorRecord> record;
    uint32_t distance_kind;                                // which counter of the tree runs while it is active
    uint32_t updates;
    uint32_t last_status;

    template <class R, class... A> R call(uint32_t slot, A... args) { return port::virtual_call<R>(this, slot, args...); }
    bool running() { return call<int>(4) != 0; }
    void restart_delay() { call<void>(12); }
    bool attack_has_room() { return call<int>(15) != 0; }
    void give(Task t) { add_task(owner->tasks.get(), t, task.get()); }
    void replace(TaskData* t) { task = to_ptr(t); }
};
static_assert(sizeof(Behavior) == 0x34);

struct Message { uint32_t name; addr data; };
constexpr uint32_t kActivationMessage = 0x232e095, kDeactivationMessage = 0x4c86565;

struct CoverPlace { Vec position; uint8_t unknown_10[0x24 - 0x10]; uint32_t name; uint8_t unknown_28[0x38 - 0x28]; Ptr<uint8_t> properties; };
static_assert(offsetof(CoverPlace, properties) == 0x38);
struct CoverNode { Ptr<CoverNode> next, unknown_4; Ptr<CoverPlace> place; };

// ---- the class AIBehavior: also the base of the others
constexpr uint32_t kCircleLeft = zge::name_hash(0, "CircleLeft"), kCircleRight = zge::name_hash(0, "CircleRight");
void behavior_forget(Behavior*);                           // leaves the registry and deletes itself
Behavior* destroy_base_behavior(Behavior*, uint32_t with_memory); // of the class AIBehavior itself
void behavior_reset(Behavior*);
int behavior_can_start(Behavior*, BehaviorTree*, float dt);
int behavior_running(Behavior*);
void behavior_start(Behavior*, BehaviorTree*, float dt);
void behavior_finish(Behavior*);
void behavior_restart_delay(Behavior*);
int behavior_message(Behavior*, Message*);
int behavior_attack_has_room(Behavior*);
int impulse_has_route(Behavior*, BehaviorTree*);

void choose_active_time(BehaviorRecord*);
int within_active_time(const BehaviorSettings*, const BehaviorRecord*);
BehaviorSettings* settings_of_node(BehaviorTree*, uint32_t node);
// Leaves a text in the ring of buffers of format_text, which nobody reads: left over from messages for developers.
inline void name_text(const AIEntity* entity) { original::format_text(text::kNameNotActivated, entity->name); }

// Conditions stand in the registry of behaviours, one for each name. They are asked while the behaviour object does not exist yet.
using Condition = int(BehaviorTree*, BehaviorSettings*, uint32_t node);
int common_condition(BehaviorTree*, BehaviorSettings*, uint32_t node);
x87 target_speed_factor(AIEntity*);                        // how fast a character that is the target comes nearer, -1 to 1 (7 a second)
int range_allows(BehaviorTree*, BehaviorSettings*);
int height_allows(BehaviorTree*, BehaviorSettings*);
int team_allows(BehaviorTree*, BehaviorSettings*);
int angle_allows(BehaviorTree*, BehaviorSettings*);
int team_has_place(Behavior*);
inline int no_delay(const BehaviorSettings*, const BehaviorRecord* r) { return r->delay == 0; }
int rested_condition(BehaviorTree*, BehaviorSettings*, uint32_t node); // common, and no delay is running
} // namespace xmn::world
