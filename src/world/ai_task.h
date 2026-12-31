#pragma once
// Orders of the behaviours to the task runner of an entity.
#include "world/ai_entity.h"
#include "zge/text.h"

namespace xmn::world {
enum class Task : uint32_t {
    MeleeAttack = 1, RangedAttack = 2, MagicAttack = 5, Reload = 6, MoveToPoint = 8, Fallback = 9, CombatAdjust = 0xa, Teleport = 0xb, FlyDown = 0xc, CombatMove = 0xd,
    Block = 0xe, TeleportEvade = 0x10, Idle = 0x12, Patrol = 0x13, FlyOnSpline = 0x14, FlyOnSplineVReg = 0x15, Ambush = 0x17, Search = 0x19, FlownToEnd = 0x1a, Unknown1b = 0x1b, Unknown1c = 0x1c, Unknown1d = 0x1d, Unknown29 = 0x29,
    PlayAnimInterrupt = 0x1f, Evade = 0x20, PlayAnim = 0x21, Delay = 0x22, Despawn = 0x23, JumpTo = 0x24, CircleLeft = 0x26, CircleRight = 0x27,
};
enum class Status : uint32_t { New, Running, Interrupted, Done, Failed }; // names from their use

struct TaskData {
    uint32_t behavior;                                     // number of its name, or 0
    uint32_t references;
    Status status;
    uint32_t cleared_0c;
};
struct MoveTask : TaskData {
    Vec from, to;
    uint16_t turn, unused_32;
    uint32_t animation, idle_animation, follows_target;
    float follow_distance;
};
struct PlayTask : TaskData {
    uint32_t animation;
    float duration;                                        // 0: once
    uint32_t is_done, face_target, has_place;
    float blend;
    uint32_t unknown_28[2];
    Vec place;
    uint32_t attack;
};
struct AttackTask : TaskData {                             // also circling and flying
    uint32_t kind, detail, stance;
    float number_1c, number_20, number_24, number_28, number_2c, number_30;
};
struct BlockTask : TaskData { uint32_t animation; Ptr<ReactionSet> reactions; };
// From a hero who throws. `from` is where the thrown one is put, `velocity` how it flies.
struct ThrowOrder { Vec from, velocity; uint32_t behaviour; Ptr<const char> animations[3]; uint32_t kept_by_thrown, unknown_34, unknown_38; };
static_assert(offsetof(ThrowOrder, animations) == 0x24 && offsetof(ThrowOrder, unknown_38) == 0x38);
struct ThrownTask : TaskData { uint32_t behaviour, unknown_14, touches, unused_1c; Vec velocity, from; uint32_t unknown_40; };
static_assert(offsetof(ThrownTask, velocity) == 0x20 && offsetof(ThrownTask, unknown_40) == 0x40);
struct CombatMoveTask : TaskData { uint32_t animation, attack; float time; };     // attack: its name; time: the behaviour's max_active_time, nobody reads it
struct RangedTask : TaskData { uint32_t kind, stance, shoot_mode, cleared_1c; addr weapon; };
struct TeleportTask : TaskData {
    uint32_t animation, unknown_14[3];
    Vec to;
    uint32_t near_target;
    float time;
    uint32_t extra;
};
static_assert(offsetof(MoveTask, animation) == 0x34 && offsetof(MoveTask, follow_distance) == 0x40);
static_assert(offsetof(PlayTask, place) == 0x30 && offsetof(PlayTask, attack) == 0x40);
static_assert(offsetof(AttackTask, number_30) == 0x30 && offsetof(TeleportTask, to) == 0x20 && offsetof(TeleportTask, extra) == 0x38);

// New task with one reference. Members that are not set keep what the block held before, like in the original.
template <class T> T* new_task() {
    T* const t = static_cast<T*>(take(original::task_pool()));
    t->behavior = 0;
    t->references = 1;
    t->status = Status::New;
    t->cleared_0c = 0;
    return t;
}
template <class T> void release(Ptr<T>& task) {
    if (!task) return;
    if (--task->references == 0) give(original::task_pool(), task.get());
    task = {};
}
int release_task(TaskData*);                               // 1: it was the last reference
PlayTask* new_play_task(uint32_t animation, float duration, uint32_t face_target, float blend = 0.1f);
AttackTask* new_attack_task(uint32_t kind);
// The place of `from` is always a local variable of the original; that of `to` only with to_is_local.
MoveTask* new_move_task(const Vec& to, bool to_is_local, const Vec& from, uint32_t animation, float follow_distance = 0, uint32_t follows_target = 0, uint32_t idle_animation = 0);
// The constructor of a move task as the original has it, into memory that the caller took.
MoveTask* construct_move_task(MoveTask*, const Vec* to, const Vec* from, uint32_t animation, uint32_t follows_target, float follow_distance, uint32_t turn, uint32_t idle_animation);
ThrownTask* construct_thrown_task(ThrownTask*, const ThrowOrder*, uint32_t touches); // like construct_move_task
TeleportTask* new_teleport_task(uint32_t animation, const Vec* to, uint32_t near_target, float time); // `to` nullptr: the original leaves garbage

int add_task(TaskRunner*, Task, TaskData*);
int queue_task(TaskRunner*, uint32_t task, TaskData*, addr done);   // behind the ones that wait; no check for room
int run_sequence(TaskRunner*);                                      // the next one when nothing runs. 0: none queued

// What an attack does to its victim.
struct Impact {
    Ptr<const char> animation, death_animation;            // ends of their names
    uint32_t unknown_08, unknown_0c, always_3, unknown_14[3], breaks_blocks, unknown_24[7], always_1, unknown_44, hit_name, attack_name, unknown_50[8], severe_damage, unknown_74[3];
};
struct Damage {
    float amount;
    uint32_t numbers_04[2], unknown_0c, type;
    Ptr<AIEntity> from;
    uint32_t unknown_18;
    addr push;
    Ptr<Impact> impact;
};
static_assert(sizeof(Impact) == 0x80 && offsetof(Impact, severe_damage) == 0x70 && offsetof(Impact, attack_name) == 0x4c && offsetof(Damage, impact) == 0x20);

struct Weapon {
    addr table;
    uint8_t unknown_04[0x50 - 4];
    uint32_t limit, unknown_54[4], kind;                                         // 1: loads all at once?
    uint32_t unknown_68, count, fired;                     // shots
    template <class R, class... A> R call(uint32_t slot, A... args) { return port::virtual_call<R>(this, slot, args...); }
    int still_fires() { return call<int>(9); }
    void shoot(void* target) { call<void>(12, target); }
    void start_shooting(void* target) { call<void>(13, target); }
    void stop_shooting() { call<void>(15); }
    void reload() { call<void>(17); }
};
static_assert(offsetof(Weapon, count) == 0x6c);

// An event for a running task: collisions, marks in animations, messages.
struct Event {
    addr table;
    uint32_t unknown_4;
    uint32_t name() { return port::virtual_call<uint32_t>(this, 2); }
};
void end_event(Event*);                                    // puts back the table of the base class (zAIBrainEvent)
struct EntityEvent : Event { Ptr<Entity> other; };         // somebody was seen, hit, ...
struct AnimationEvent : Event { uint8_t kind; };           // "AnimAttackCheck": 0 to 9, even numbers begin something, odd ones end it, and others
struct CollisionEvent : Event {
    uint32_t unknown_08[2];
    float normal[3];
    uint32_t unknown_1c;
    Ptr<Entity> other;
};
static_assert(offsetof(CollisionEvent, other) == 0x20);

// A task that is running. Every class of the original is a structure here, its functions stand in the places of its table.
struct Action {
    addr table;
    template <class R, class... A> R call(uint32_t slot, A... args) { return port::virtual_call<R>(this, slot, args...); }
    void destroy() { call<void*>(0, 1); }
    int start(AIEntity* entity, TaskData* data) { return call<int>(8, entity, data); }
    int update(AIEntity* entity, float dt) { return call<int>(9, entity, dt); } // 1: finished
    int end(AIEntity* entity) { return call<int>(10, entity); }
    int event(AIEntity* entity, Event* e) { return call<int>(11, entity, e); }
};

// Runs one task at a time: the most important of those the behaviours asked for since the last update. Beside it run "movers", one inside
// the other: a task like Advance leaves the way to them, and an entity can move while it shoots.
struct TaskRunner {
    Ptr<AIEntity> entity;
    uint32_t current;                                      // Task
    Ptr<TaskData> data;
    uint32_t next[8];
    Ptr<TaskData> next_data[8];
    uint8_t next_count;
    Ptr<Action> action, movers[3];
    Ptr<TaskData> mover_data[3];
    uint32_t mover_count;
    enum : uint32_t { Inner = 1, OwnMover = 2, MoverWaits = 4 }; // OwnMover: started by add_mover and not by the running task
    uint32_t mode;
    Ptr<Action> waiting_mover;
    Ptr<TaskData> waiting_data;
    float slow_time, usual_speed;                          // of the animation
    float look_time;                                       // until it stops to look at the target, or finds it again
    uint32_t looks, look_kind;                             // 1: at its head; 2: aims at it
    // Tasks that a director's events queued: 1 the first one waits, 2 one runs. A ring of 8 behind the object.
    uint32_t sequence, sequence_at, sequence_end;
    struct Queued { uint32_t task; Ptr<TaskData> data; addr done; }; // done: void(AIEntity*) of the game, or 0
    Queued* queue() { return reinterpret_cast<Queued*>(this + 1); }

    void slow_down(float seconds);
    void push(Action*);
    void pop();
    void clear_movers() { while (mover_count && mode != OwnMover) pop(); }
    Action* own_mover() const { return mode & OwnMover ? movers[0].get() : nullptr; }
    void forget_target();
    void stop_looking(float after) { if (looks) look_time = after; }
    void look_at_target(uint32_t kind);
    void follow_with_eyes(AIEntity*);                      // sets the point again every update
    void aim(AIEntity*);
    int finish();                                          // the running task
};
static_assert(offsetof(TaskRunner, next_data) == 0x2c && offsetof(TaskRunner, action) == 0x50 && offsetof(TaskRunner, mover_count) == 0x6c);
static_assert(offsetof(TaskRunner, sequence_end) == 0x98);
} // namespace xmn::world
