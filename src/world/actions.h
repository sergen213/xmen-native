#pragma once
// The tasks of enemies. Each class has start, update (1: finished), end and event; those it does not name are the empty ones of the base.
#include "world/task_runner.h"
#include "world/navigation.h"

namespace xmn::world {
struct AdvanceAction : Action {
    void prepare() {}
    static int start(AdvanceAction*, AIEntity*, MoveTask*);
    static int update(AdvanceAction*, AIEntity*, float dt);
    static int end(AdvanceAction*, AIEntity*);
};
struct AmbushAction : Action {
    enum : uint32_t { Walks = 1, Waits = 2 };
    uint32_t state, animation, idle, unknown_10, turning;
    void prepare() { state = 0, animation = 0, idle = 0, turning = AIEntity::NotTurning; }
    static int start(AmbushAction*, AIEntity*, MoveTask*);
    static int update(AmbushAction*, AIEntity*, float dt);
    static int end(AmbushAction*, AIEntity*);
};
struct SearchAction : Action {
    enum : uint32_t { Walks = 2, LooksLeft = 3, LooksRight = 4 };
    uint32_t state, animation, looks;
    void prepare() { state = 0, animation = 0; }
    static int start(SearchAction*, AIEntity*, MoveTask*);
    static int update(SearchAction*, AIEntity*, float dt);
};
int clear_movers_at_end(Action*, AIEntity*);               // Fallback, Search
struct BlockAction : Action {
    Ptr<ReactionSet> reactions;
    uint8_t next;
    uint32_t cleared_0c, cleared_10;
    float animation_time, least_time;
    uint32_t animation, shown, open;                       // open: an attack that hits now is answered
    void prepare() { cleared_0c = 0, animation = 0, cleared_10 = 0, open = 0; }
    static void show(BlockAction*, AIEntity*, Reaction*);
    static int start(BlockAction*, AIEntity*, BlockTask*);
    static int update(BlockAction*, AIEntity*, float dt);
    static int end(BlockAction*, AIEntity*);
    static int event(BlockAction*, AIEntity*, Event*);
};
struct CombatAdjustAction : Action {
    uint32_t animation, started;
    float time;
    uint32_t met_ally, met_wall;
    void prepare() { animation = started = 0, time = 0, met_ally = met_wall = 0; }
    static int start(CombatAdjustAction*, AIEntity*, AttackTask*);
    static int update(CombatAdjustAction*, AIEntity*, float dt);
    static int event(CombatAdjustAction*, AIEntity*, Event*);
};
struct CombatMoveAction : Action {                         // a step of an attack, towards the target
    uint32_t unknown_04, looked, started, turn;            // looked: the animation is asked whether it ended from the second update on
    float time;                                            // of a flying one; set when it starts
    Ptr<CombatMoveTask> task;
    uint32_t attack;                                       // name
    void prepare() { unknown_04 = looked = started = 0, turn = 2, attack = 0; }
    static int start(CombatMoveAction*, AIEntity*, CombatMoveTask*);
    static int update(CombatMoveAction*, AIEntity*, float dt);
    static int end(CombatMoveAction*, AIEntity*);
};
static_assert(sizeof(CombatMoveAction) == 0x20);
struct CircleAction : Action {
    uint32_t started;
    float time;                                            // -2: asks the entity, -1: without end
    uint32_t met_ally, met_wall;
    void prepare() { time = -2, met_ally = met_wall = 0; }
    static int start_left(CircleAction*, AIEntity*, TaskData*);
    static int start_right(CircleAction*, AIEntity*, TaskData*);
    static int update_left(CircleAction*, AIEntity*, float dt);
    static int update_right(CircleAction*, AIEntity*, float dt);
    static int event(CircleAction*, AIEntity*, Event*);
};
struct DelayAction : Action {
    float time;
    addr done;                                             // function of the original, or 0
    void prepare() { time = 0; }
    static int start(DelayAction*, AIEntity*, PlayTask*);
    static int update(DelayAction*, AIEntity*, float dt);
    static int end(DelayAction*, AIEntity*);
};
struct DespawnAction : Action {
    void prepare() {}
    static int start(DespawnAction*, AIEntity*, TaskData*);
};
struct IdleAction : Action {
    float time;
    uint32_t limited, faces_target;
    // The original sets neither and nearly always finds a limit that has run out, left by the last owner: the action ends at its
    // first update, whatever duration the data gives.
    void prepare() { limited = 1; time = 0; }
    static int start(IdleAction*, AIEntity*, PlayTask*);
    static int update(IdleAction*, AIEntity*, float dt);
};
struct SpawnAction : Action {
    float time;
    uint32_t started;
    addr animation;
    uint32_t shown, moved;                                 // moved: had MayMove20 before
    void prepare() { time = 0, started = 0; }
    static int start(SpawnAction*, AIEntity*, PlayTask*);
    static int update(SpawnAction*, AIEntity*, float dt);
    static int end(SpawnAction*, AIEntity*);
};
struct ReloadAction : Action {
    uint32_t started;
    addr weapon;
    void prepare() { started = 0, weapon = 0; }
    static int start(ReloadAction*, AIEntity*, TaskData*);
    static int update(ReloadAction*, AIEntity*, float dt);
};
struct PlayAnimAction : Action {
    uint32_t unknown_04;
    float time;
    uint32_t animation;
    addr done;
    uint32_t faces_target, has_place, faces;
    float place[3];
    uint32_t unknown_2c;
    void prepare() { animation = 0, time = 0, has_place = 0, done = 0; }
    static int start(PlayAnimAction*, AIEntity*, PlayTask*);
    static int update(PlayAnimAction*, AIEntity*, float dt);
    static int end(PlayAnimAction*, AIEntity*);
    static int event(PlayAnimAction*, AIEntity*, Event*);
};
struct MagicAttackAction : PlayAnimAction {
    uint32_t director, first_director, last_director, attack;
    addr power;                                            // object with the attack itself
    void prepare() { PlayAnimAction::prepare(), director = first_director = last_director = attack = 0, power = 0; }
    static int start(MagicAttackAction*, AIEntity*, PlayTask*);
    static int update(MagicAttackAction*, AIEntity*, float dt);
    static int end(MagicAttackAction*, AIEntity*);
    static int event(MagicAttackAction*, AIEntity*, Event*);
};
struct RangedAttackAction : Action {
    uint32_t cleared_04, fired, cleared_0c;
    addr weapon;
    uint32_t turned, turning, stance;
    float pause;                                           // of those that fly
    Ptr<RangedTask> data;
    uint32_t attack;
    void prepare() { cleared_04 = fired = 0, weapon = 0, turned = 0, turning = AIEntity::NotTurning, attack = 0; }
    static int start(RangedAttackAction*, AIEntity*, RangedTask*);
    static int update(RangedAttackAction*, AIEntity*, float dt);
    static int end(Action*, AIEntity*);
    static int event(RangedAttackAction*, AIEntity*, Event*);
};
struct TeleportAction : Action {
    uint32_t animation, unknown_08[2];
    Vec to;
    uint32_t away;
    float time;
    uint32_t near_target;
    addr place;
    Ptr<TeleportTask> data;
    addr smoke, trail;                                     // effects; the engine clears these when they end
    void prepare() { animation = 0, away = 0, near_target = 0, place = 0, smoke = trail = 0; }
    static void leave(TeleportAction*, AIEntity*);
    static void arrive(TeleportAction*, AIEntity*);
    static int start(TeleportAction*, AIEntity*, TeleportTask*);
    static int update(TeleportAction*, AIEntity*, float dt);
    static int end(TeleportAction*, AIEntity*);
    static int event(TeleportAction*, AIEntity*, Event*);
    static void release_effects(TeleportAction*);
};
struct TakeDamageAction : Action {
    Ptr<ReactionSet> reactions;
    float until_next;
    uint32_t hits;
    uint8_t moved, next;
    float time;
    Ptr<AIEntity> entity;
    addr effect;
    void prepare() { reactions = {}, until_next = 0, hits = 0, moved = 1, next = 0, time = 0, entity = {}, effect = 0; }
    static void show(TakeDamageAction*, AIEntity*, Reaction*);
    static int start(TakeDamageAction*, AIEntity*, BlockTask*);
    static int update(TakeDamageAction*, AIEntity*, float dt);
    static int end(TakeDamageAction*, AIEntity*);
    static int event(TakeDamageAction*, AIEntity*, Event*);
};
struct DeathAction : Action {
    float time;
    uint32_t started, had_flag_2;
    float stay_time;
    uint32_t leaves;                                       // after stay_time, without fading
    float fade_time;
    uint32_t fades, look;
    void prepare() { had_flag_2 = 0, stay_time = 0, leaves = 0; }
    static int start(DeathAction*, AIEntity*, TaskData*);
    static int update(DeathAction*, AIEntity*, float dt);
};
struct RagdollDeathAction : DeathAction {
    float left;                                            // of the fading
    uint32_t disappears, figure;
    uint32_t part, unknown_34[3];                          // where the push hits
    Vec push;
    void prepare() { DeathAction::prepare(), disappears = 0, figure = 0; }
    static int start(RagdollDeathAction*, AIEntity*, TaskData*);
    static int update(RagdollDeathAction*, AIEntity*, float dt);
};
struct RagdollDeathTask { uint32_t unknown_00[4], part, unknown_14[3]; Vec push; };
static_assert(offsetof(RagdollDeathAction, left) == 0x24 && offsetof(RagdollDeathAction, push) == 0x40 && offsetof(RagdollDeathTask, push) == 0x20);
static_assert(offsetof(RangedAttackAction, attack) == 0x28 && offsetof(TeleportAction, trail) == 0x38 && offsetof(MagicAttackAction, power) == 0x40);
static_assert(offsetof(TakeDamageAction, effect) == 0x1c && offsetof(DeathAction, look) == 0x20 && offsetof(BlockAction, open) == 0x24);

// ---- walking
struct WalkAction : Action {
    float animation_speed;
    uint32_t unknown_08[2];
    float to[3];
    uint32_t never_set_1c, cleared_20, plays;
    float time;
    addr animation;
    int16_t turn;                                          // looks this much to the side
    uint16_t unused_32;
    uint32_t follows_target;
    float follow_distance;
    addr nav_node;
    uint32_t always_2;
    static int start(WalkAction*, AIEntity*, TaskData*);
    static int update(WalkAction*, AIEntity*, float dt);
    static int end(WalkAction*, AIEntity*);
};
WalkAction* construct_walk(WalkAction*, const Vec* to, uint32_t animation, float speed, addr nav_node);
struct MoveToPointAction : Action {
    enum : uint32_t { Starts = 1, Turns = 2, Walks = 3, Arrived = 4, NoWay = 5 };
    uint32_t state;
    int32_t at;                                            // node of the way it goes to
    uint8_t has_from, has_to;
    int16_t turn;
    float from[3];
    uint32_t unknown_1c;
    Vec to, next;
    Way way;
    addr way_nodes[32];
    uint32_t animation, wait_animation, waits, follows_way, follows_target;
    float follow_distance;
    Ptr<MoveTask> data;
    void prepare();
    static void set_from(MoveToPointAction*, const Vec*);
    static uint8_t next_is_straight(MoveToPointAction*, AIEntity*);
    static int start(MoveToPointAction*, AIEntity*, MoveTask*);
    static int update(MoveToPointAction*, AIEntity*, float dt);
    static int end(MoveToPointAction*, AIEntity*);
    static int event(MoveToPointAction*, AIEntity*, Event*);
};
static_assert(offsetof(MoveToPointAction, way) == 0x40 && offsetof(MoveToPointAction, animation) == 0xdc && offsetof(MoveToPointAction, data) == 0xf4);
Action* new_move_to_point();
int follow_target(AIEntity*, float* distance, Vec* to, addr nav_node);
int cut_corner(const Vec* here, const Vec* node, const Vec* next, Vec* to);

struct PatrolAction : Action {
    addr path;
    uint8_t on_path;
    float at;                                              // part of the path, 0 to 1
    uint32_t segment, unknown_14[3];
    float last_path_place[3];
    uint32_t cleared_2c;
    uint8_t forward;
    float pause, at_before;
    uint32_t loops;
    int32_t alarm;
    void prepare();
    static int start(PatrolAction*, AIEntity*, PlayTask*);
    static int update(PatrolAction*, AIEntity*, float dt);
};
static_assert(offsetof(PatrolAction, alarm) == 0x40);

// ---- flying
struct FlyVerticalAction : Action {
    float height, wanted_speed, speed, acceleration, up, brake_distance;
    uint32_t brakes_at_end, brakes;
    void prepare() {}
    static int start(FlyVerticalAction*, AIEntity*, AttackTask*);
    static int update(FlyVerticalAction*, AIEntity*, float dt);
    static int end(FlyVerticalAction*, AIEntity*);
};
struct FlyOnSplineAction : Action {
    addr path;
    uint32_t on_path;
    float at, most_speed, least_speed, distance;           // distance: keeps this far from the target
    uint32_t stance, animation, plays_new, segment, unknown_2c;
    float last_path_place[3];
    uint32_t cleared_3c;
    void prepare();
    static int start(FlyOnSplineAction*, AIEntity*, AttackTask*);
    static int update(FlyOnSplineAction*, AIEntity*, float dt);
};
struct FlyOnSplineVRegAction : Action {
    addr path;
    float time_off_path, at;
    uint32_t segment, unknown_14[3];
    float last_path_place[3];
    uint32_t cleared_2c;
    float first_speed, near_speed, far_speed, first_way, near_distance, far_distance;
    uint32_t stance, animation, plays_new, unknown_54[3];
    float start_place[3];
    void prepare();
    static int start(FlyOnSplineVRegAction*, AIEntity*, AttackTask*);
    static int update(FlyOnSplineVRegAction*, AIEntity*, float dt);
};
static_assert(offsetof(FlyOnSplineVRegAction, start_place) == 0x60 && offsetof(FlyOnSplineAction, cleared_3c) == 0x3c);
int fly_on_spline_end(Action*, AIEntity*);
struct FlyWaypointsAction : Action {
    uint32_t unknown_04, cleared_08[7];
    void prepare() { for (uint32_t& u : cleared_08) u = 0; }
    static int update(FlyWaypointsAction*, AIEntity*, float dt);
};
int can_fly(AIEntity*, const Vec* velocity, float dt);

// ---- hitting
struct MeleeAttackAction : Action {
    uint32_t started;
    float time;
    uint32_t cleared_0c, recovery_time, over, refused, sets_flag_80, combo, hits;
    Ptr<Entity> victims[3];
    uint32_t attack, exchange_done, exchange, past_turning, cleared_44;
    Ptr<AttackInfo> info;
    float starts_at_half;
    uint32_t turned, turning, first_touch;
    void prepare();
    static int start(MeleeAttackAction*, AIEntity*, AttackTask*);
    static int update(MeleeAttackAction*, AIEntity*, float dt);
    static int end(MeleeAttackAction*, AIEntity*);
    static int event(MeleeAttackAction*, AIEntity*, Event*);
    static int may_hit(MeleeAttackAction*, Entity* other, Entity* target);
    static int has_hit(MeleeAttackAction*, Entity*);
};
static_assert(offsetof(MeleeAttackAction, first_touch) == 0x58);
// An attack that goes on until something tells it to stop: a way in, a loop and a way out.
struct MeleeAttackContinuousAction : Action {
    uint32_t attack;                                       // name
    Ptr<AttackInfo> info;
    uint32_t turned, started, over, sets_flag_80, exchange;
    float time;                                            // of the way in: after it the loop is played
    uint32_t looping, turning, last_mark;
    void prepare() { attack = 0, info = {}, turned = started = over = 0, sets_flag_80 = 1, exchange = 0, time = 0, looping = 0, turning = AIEntity::NotTurning; }
    static void play(MeleeAttackContinuousAction*, AIEntity*, const char* part); // the part of the attack's animation
    static int start(MeleeAttackContinuousAction*, AIEntity*, AttackTask*);
    static int update(MeleeAttackContinuousAction*, AIEntity*, float dt);
    static int end(MeleeAttackContinuousAction*, AIEntity*);
    static int event(MeleeAttackContinuousAction*, AIEntity*, Event*);
};
static_assert(sizeof(MeleeAttackContinuousAction) == 0x30);
// Thrown through the air until it hits something. Its data is what the throw ordered.
struct FlyThroughAirAction : Action {
    float time;                                            // of the animation
    uint32_t started, animation;                           // name
    Vec velocity;
    float delay;                                           // until it minds what it hits again
    uint32_t touches;
    float left;                                            // of the flight, if it is timed
    uint32_t timed, ended, kind;
    float extra;                                           // of the damage when the time runs out
    void prepare() { animation = 0, velocity = {}, touches = 0, timed = 0, ended = 0, extra = 0; }
    static void dropped(FlyThroughAirAction*, void* parts);
    static int heard(FlyThroughAirAction*, void* parts, Event*);
    static int start(FlyThroughAirAction*, AIEntity*, ThrownTask*);
    static int update(FlyThroughAirAction*, AIEntity*, float dt);
    static int event(FlyThroughAirAction*, AIEntity*, Event*);
};
static_assert(sizeof(FlyThroughAirAction) == 0x3c);
void knock_over_others(AIEntity*);                         // hurts what stands around a flying enemy
struct GetUpAction : Action {
    float time;
    uint32_t started, waits, unknown_10;
    void prepare() { time = 0, started = 0, waits = 0, unknown_10 = 1; }
    static int start(GetUpAction*, AIEntity*, TaskData*);
    static int update(GetUpAction*, AIEntity*, float dt);
    static int heard(GetUpAction*, void*, Event*);
    static int event(GetUpAction*, AIEntity*, Event*);
};
// Walks away: like Advance, but without a look back.
struct FallbackAction : Action {
    void prepare() {}
    static int start(FallbackAction*, AIEntity*, MoveTask*);
    static int update(FallbackAction*, AIEntity*, float dt);
};
struct JumpToPointAction : Action {
    enum : uint32_t { Turns = 0, TakesOff = 1, Crouches = 2, Flies = 3, Lands = 4, Done = 5 };
    uint32_t state, unknown_08, unused_0c;
    Vec place;
    float half_length, bottom, zero, unused_2c, curve, length, unused_38[2]; // the height follows a parabola over the way
    Vec velocity;
    void prepare() { state = 0, unknown_08 = 0; }
    static int start(JumpToPointAction*, AIEntity*, MoveTask*);
    static int update(JumpToPointAction*, AIEntity*, float dt);
};
static_assert(sizeof(JumpToPointAction) == 0x50 && offsetof(JumpToPointAction, velocity) == 0x40);
} // namespace xmn::world
