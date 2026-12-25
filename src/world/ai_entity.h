#pragma once
// What the behaviours of the artificial intelligence see of an enemy. Not the complete class yet.
#include "world/geometry.h"
#include <cstddef>

namespace xmn::world {
struct TaskData;

// The knowledge of one entity about another one.
struct TargetInfo {
    enum : uint32_t { KnowsPlace = 1, Unknown2 = 2, Fighting = 4, Aware = 8, LineOfSight = 0x10 }; // names from their use in the behaviours
    Ptr<Entity> target;
    uint32_t unknown_04[3];
    Vec direction;                                         // to the target, in the world
    Vec local_direction;                                   // to the target, as the entity sees it: z is ahead
    float distance;
    uint32_t flags;
    uint32_t unknown_38[2];
    Vec last_place;
    uint32_t time_seen;                                    // milliseconds
    uint32_t unknown_54[3];
};
static_assert(offsetof(TargetInfo, last_place) == 0x40);

// "Setting" elements of an AI type: named numbers.
struct Setting { uint32_t name, type; union { float number; int32_t integer; }; };

struct AIDefinition {
    uint8_t unknown_000[0x24];
    uint32_t name;
    uint8_t unknown_028[0x50 - 0x28];
    float eye_height;                                      // above the bone "HEAD"
    uint8_t unknown_054[0x74 - 0x54];
    uint32_t animation_set;                                // number of the name in front of ".idle" and so on
    uint32_t unknown_078, body;
    uint8_t unknown_080[0x100 - 0x80];
    uint32_t minds_allies;                                 // does not shoot through them
    uint8_t unknown_104[0x31c - 0x104];
    float turn_speed;                                      // degrees a second
    uint32_t unknown_320;
    uint32_t movement;                                     // 0: always turns to its target; 2: flies
    uint8_t unknown_328[0x854 - 0x328];
    addr effects;
};
static_assert(offsetof(AIDefinition, movement) == 0x324 && offsetof(AIDefinition, effects) == 0x854);

// How a victim shows a hit or a blocked one; a list of up to ten that play one after the other.
struct Reaction {
    uint32_t unknown_00;
    Ptr<const char> animation, death_animation;            // ends of their names
    uint32_t loops;
    enum : uint32_t { NoTime, FixedTime, Forever, WholeAnimation };
    uint32_t time_kind;
    float time;
    uint32_t gravity, effect, order;
    float blend;
    uint32_t effect_unknown_28, shocked;
    uint32_t unknown_30[4];
    Ptr<const char> block_animation;
    uint32_t unknown_44[7], unknown_60;
};
static_assert(offsetof(Reaction, block_animation) == 0x40 && offsetof(Reaction, unknown_60) == 0x60);
struct ReactionSet {
    uint32_t unknown_00[3], random;
    Ptr<Reaction> list[10];
    uint8_t count;
    Reaction* at(uint32_t i) const { return i < 10 ? list[i].get() : nullptr; }
};
static_assert(offsetof(ReactionSet, count) == 0x38);

struct SoundRef { addr sound; uint32_t flags; addr get() const { return (flags & 7) == 4 ? sound : 0; } };
struct AttackInfo {
    uint32_t unknown_00, animation, move, animation_data, weapon; // move: number in front of ".front", ".left" and ".right"
    float damage;
    uint32_t unknown_18, damage_type, most_hits;
    float push;
    uint32_t tells_victim, unknown_2c, unknown_30, asks_victim;
    uint32_t unknown_38, turns_first, impact_animation, death_animation, turns_always, exchange, unknown_50, starts_loud, hit_name, unknown_5c[2];
    uint32_t direction;                                    // number of "dir_left" and so on
    uint32_t blocked_value, unknown_6c, unknown_70, unknown_74, unknown_78, unknown_7c, power;
    float blend;
    SoundRef hit_effect_2, hit_effect;
    uint32_t voice[2], blocked_effect[2], start_sound[2];
};
static_assert(offsetof(AttackInfo, unknown_38) == 0x38 && offsetof(AttackInfo, direction) == 0x64 && offsetof(AttackInfo, start_sound) == 0xa8);

struct TaskRunner;
struct BehaviorTree;
struct Damageable;
struct AIEntity {
    addr table;
    uint32_t unknown_004[2], name;
    uint8_t unknown_010[0x64 - 0x10];
    addr unknown_064;
    uint32_t unknown_068[2];
    addr damage_interface;                                 // object inside the entity: its virtual functions get this address
    uint8_t unknown_074[0x4d0 - 0x74];
    Ptr<AIDefinition> definition;
    Ptr<Entity> target;
    Ptr<AIEntity> wanted_target;                           // a script chose it
    uint32_t unknown_4dc;
    Ptr<TargetInfo> known_target;
    Ptr<TaskRunner> tasks;
    Ptr<BehaviorTree> behaviors;
    Ptr<BehaviorRecords> behavior_records;
    float unknown_4f0;                                     // above 0: takes no cover
    Ptr<AIEntity> ally_in_the_way;
    uint32_t unknown_4f8[3];
    enum : uint32_t { VortexRequested = 4, Unknown10 = 0x10, MayMove20 = 0x20 };
    uint32_t flags_504;
    enum : uint32_t { Unknown508_4 = 4 };                  // places the entity uses are not given back
    uint32_t flags_508;
    enum : uint32_t { Gravity = 2, Moves = 4, TurnsToWanted = 8, Ragdoll = 0x20, FollowsWay = 0x4000, FollowsSpline = 0x8000 };
    uint32_t flags_50c;
    enum : uint32_t { AimsAtTarget = 0x10, LooksAtTarget = 0x20 };
    uint32_t flags_510, team, path, stance, unknown_520[5], state, unknown_538[2];
    float time_dead;                                       // until the body goes away
    uint32_t blocking, block_key;
    Ptr<ReactionSet> blocked;         // reactions to the attack it saw coming
    uint32_t unknown_550[4], vulnerable, unknown_564[23], ragdoll;
    uint8_t unknown_5c4[0x600 - 0x5c4];
    float next_corner[3];                                  // of its way
    uint8_t unknown_60c[0x620 - 0x60c];
    Matrix wanted;                                         // it turns to this rotation
    uint8_t unknown_660[0x670 - 0x660];
    Vec up;
    uint8_t unknown_680[0x6c0 - 0x680];
    float ragdoll_part, ragdoll_change;
    enum : uint32_t { TurningLeft, TurningRight, NotTurning };
    uint32_t turning, turn_direction;
    float speed;
    uint8_t unknown_6d4[0x704 - 0x6d4];
    addr death_animation;
    uint8_t unknown_708[0x764 - 0x708];
    uint32_t unknown_764;
    uint8_t unknown_768[0x7a0 - 0x768];
    float look_at[3];
    uint32_t unknown_7ac;
    float aim_at[3];

    template <class R, class... A> R call(uint32_t slot, A... args) { return port::virtual_call<R>(this, slot, args...); }
    const Vec& position() { return *call<Vec*>(13); }
    int transform(Matrix* to) { return call<int>(14, to); }
    int rotation(Vec* to) { return call<int>(15, to); }
    Vec& home() { return *call<Vec*>(37); }
    void set_home(const Vec* place) { call<void>(38, place); }
    void end_shooting(uint32_t attack) { call<void>(49, attack); }
    void end_melee(uint32_t attack) { call<void>(51, attack); }
    addr weapon(uint32_t name) { return call<addr>(60, name); }
    uint32_t combat_animation(const char* suffix) { return call<uint32_t>(109, suffix); }

    void set_position(const Vec* place) { call<void>(2, place); }
    void set_matrix(const Matrix* to) { call<void>(3, to); }
    addr model() { return call<addr>(6); }                 // the drawn figure with its skeleton
    uint32_t message(uint32_t name, void* data) { return call<uint32_t>(8, name, data); }
    // Blends to an animation. Flags: 1 loops, 4 plays once, 0x10 at once. `done` runs with every event of the animation.
    void play(void* animation, float blend, uint32_t flags, addr done = original::kAnimationEvent) { call<void>(18, animation, blend, flags, done, this); }
    const Vec& velocity() { return *call<Vec*>(26); }
    void set_velocity(const Vec* v, int a, int b) { call<void>(97, v, a, b); }
    void stop(int a = 0) { set_velocity(&original::nowhere(), a, 0); }
    void set_nearby_position(const Vec* v) { call<void>(99, v); }
    void despawn(int now) { call<void>(34, now); }
    void show(int on) { call<void>(102, on); }
    uint32_t animation_name(const char* suffix) { return call<uint32_t>(109, suffix); }
    void* animation(const char* suffix) { return call<void*>(110, suffix); }
    bool flies() const { return definition->movement == 2; }

    TargetInfo* sight();                                   // of the current target; nullptr without one
    Setting* setting(uint32_t setting_name) { return original::find_setting(definition.get(), setting_name); }
};
static_assert(offsetof(AIEntity, definition) == 0x4d0 && offsetof(AIEntity, tasks) == 0x4e4 && offsetof(AIEntity, flags_504) == 0x504);
static_assert(offsetof(AIEntity, path) == 0x518 && offsetof(AIEntity, state) == 0x534 && offsetof(AIEntity, blocking) == 0x544);
static_assert(offsetof(AIEntity, blocked) == 0x54c && offsetof(AIEntity, up) == 0x670 && offsetof(AIEntity, turn_direction) == 0x6cc);
static_assert(offsetof(AIEntity, wanted) == 0x620 && offsetof(AIEntity, vulnerable) == 0x560 && offsetof(AIEntity, ragdoll) == 0x5c0 && offsetof(AIEntity, aim_at) == 0x7b0);

// Position of anything in the scene.
inline const Vec& position_of(void* entity) { return *port::virtual_call<Vec*>(entity, 13); }

// Turns to a rotation: at once, or a little in every update.
void turn_to(AIEntity*, const Matrix*, uint8_t at_once);
void look_along(AIEntity*, const Vec& direction, bool at_once = false);
void look_flat_along(AIEntity*, Vec direction);            // keeps its feet on the ground
void face_target(AIEntity*, int at_once);
// 1: looks at the target, or will before the next update. `state` remembers which turning animation plays.
int turn_toward_target(AIEntity*, uint32_t* state, float tolerance, int animate, float dt);
int turn_toward_place(AIEntity*, const Vec* place, float tolerance, uint32_t animation, uint32_t* nearly);
int set_direction(AIEntity*, uint32_t name);               // where the animation takes it: number of "dir_left" and so on
int step_is_free(AIEntity*, float dt);
void spread_out(addr nav_node, Vec& place, addr start_node); // moves a place away from others

enum class Direction : uint32_t { None, Left, Right, Back, Forward, Up, Down };
// Can the entity walk this far? Angle in degrees from where it looks.
addr has_room(AIEntity*, float degrees, float distance, addr start_node = 0);
bool direction_named(uint32_t name, Direction&);
inline addr has_room(AIEntity* entity, Direction d) { const auto& r = original::reach(uint32_t(d)); return has_room(entity, r.degrees, r.distance); }
} // namespace xmn::world
