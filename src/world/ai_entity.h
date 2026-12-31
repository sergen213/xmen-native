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

struct AttackInfo;
struct ReactionSet;
struct WeaponOfDefinition;
struct Director;
struct HealthPool;
struct DamageFilter;
template <class T> struct Array;
struct AIDefinition {                                      // see definitions.h
    template <class T> struct List { Ptr<T> items; int32_t count; uint32_t room; Array<T>& array() { return reinterpret_cast<Array<T>&>(*this); } };
    uint8_t loaded;
    char text[0x23];                                       // its name
    uint32_t name;
    Ptr<AIDefinition> parent;                              // what the file does not say comes from it
    uint32_t voice, figure;
    float height, radius, phantom_offset;                  // of the capsule that stands for it
    float body_angles[2];                                  // in degrees
    addr body_shape;
    uint8_t collides_by_bones, blocked_by_player, unknown_04e[2];
    float eye_height;                                      // above the bone "HEAD"
    char animation_bank[0x20];
    uint32_t animation_set;                                // number of the name in front of ".idle" and so on
    uint8_t ragdoll_touches, falls_as_ragdoll, spawns_quietly, unknown_07b;
    enum : uint32_t { Grunt, Lieutenant, Boss };
    uint32_t body;
    char behaviors[0x20], attack_file[0x20], reaction_file[0x20];
    float circle_time, idle_time;
    uint32_t hits_to_counter;
    uint32_t boss_camera;
    float boss_camera_distance, boss_camera_angle, boss_camera_height, boss_camera_offset;
    uint32_t minds_allies;                                 // does not shoot through them
    addr animation_library;
    struct Attacks { uint32_t table; Ptr<Ptr<AttackInfo>> list; } attacks;
    struct Reactions { uint32_t table; Ptr<ReactionSet> list[128]; } reactions;
    zge::AnyPtr animations;                                // which animation blends how into which other one
    float animation_factor;
    float turn_speed;                                      // degrees a second
    uint32_t unknown_320;
    enum : uint32_t { Walks, FollowsSpline, FliesToWaypoints, FollowsSplineVReg, Hovers };
    uint32_t movement;                                     // Walks: always turns to its target
    uint32_t has_factors[2];                               // factors for: easy, hard
    float health_factor[2], regeneration_factor[2], bonus_factor[2], armor_factor[2];
    int8_t health_bar;                                     // of a boss: 0, 1 or none (-1)
    uint8_t unknown_351[3];
    uint32_t shows_health;
    char health_icon[0x20];
    uint32_t invulnerable;
    uint32_t has_ragdoll;
    int32_t most_hits;                                     // that it reacts to; -1: all
    float vulnerable_factor;
    int32_t collision_damage;
    float serious_factor;
    uint32_t targetable, always_targetable;
    uint32_t chooses_target;                               // 1: by the next two; else it fights the player
    addr target_order, target_choice;
    uint32_t middle_bone, head_bone;
    uint32_t freezable;
    uint32_t looks_around;
    List<WeaponOfDefinition> weapons;
    uint32_t first_weapons[4][5];
    uint32_t pools[8][0x13];                               // HealthPool
    List<DamageFilter> filters;
    uint32_t first_filters[4][9];
    List<Director> directors;
    uint32_t first_directors[16][4];
    List<Setting> settings;
    Setting first_settings[4];
    addr effects;
    uint32_t scene, has_hit_effects;
    uint32_t hit_effect[3];                                // for light, medium and heavy hits, which begin at
    float hit_damage[3];
    uint32_t death_record, freezes_at_origin, ambient_effect;
    addr sounds;
    addr voices;                                           // what it says while it does something
    uint32_t sound_bones[32], sound_bone_count;
    uint32_t health_bar_of_two, radar_kind;
    int32_t current_director;                              // of first_director, next_director
};
static_assert(offsetof(AIDefinition, movement) == 0x324 && offsetof(AIDefinition, effects) == 0x854 && offsetof(AIDefinition, eye_height) == 0x50);
static_assert(offsetof(AIDefinition, minds_allies) == 0x100 && offsetof(AIDefinition, animations) == 0x314 && offsetof(AIDefinition, health_bar) == 0x350);
static_assert(offsetof(AIDefinition, chooses_target) == 0x398 && offsetof(AIDefinition, looks_around) == 0x3b0 && offsetof(AIDefinition, radar_kind) == 0x914);
static_assert(offsetof(AIDefinition, filters) == 0x670 && offsetof(AIDefinition, directors) == 0x70c && offsetof(AIDefinition, settings) == 0x818);
static_assert(sizeof(AIDefinition) == 0x91c);
Setting* setting_named(const AIDefinition*, uint32_t name);

// How a victim shows a hit or a blocked one; a list of up to ten that play one after the other.
struct Reaction {
    uint32_t table;
    Ptr<const char> animation, death_animation;            // ends of their names
    uint32_t loops;
    enum : uint32_t { NoTime, FixedTime, Forever, WholeAnimation };
    uint32_t time_kind;
    float time;
    uint32_t gravity, effect, order;
    float blend;
    uint32_t effect_does_not_stay, shocked;
    uint32_t defence;                                      // what it answers with: 0 nothing, 1 blocks, ...
    float defence_chance;                                  // percent
    float defence_time, defence_distance;
    Ptr<const char> block_animation;
    uint32_t block_side_animations[2];
    Ptr<const char> message;                               // for its behaviours
    uint32_t mask, serious_damage_percent, blocks_again, may_go_on, overrides_block_lock; // 54: percent of the damage that gets through armor
};
static_assert(offsetof(Reaction, block_animation) == 0x40 && offsetof(Reaction, overrides_block_lock) == 0x60);
struct ReactionSet {
    uint32_t table, name, damage_factor, random;
    Ptr<Reaction> list[10];
    uint8_t count;
    Reaction* at(uint32_t i) const { return i < 10 ? list[i].get() : nullptr; }
};
static_assert(offsetof(ReactionSet, count) == 0x38);

struct SoundRef { addr sound; uint32_t flags; addr get() const { return (flags & 7) == 4 ? sound : 0; } };
struct AttackInfo {
    uint32_t table, name, move, animation_data, weapon; // move: number in front of ".front", ".left" and ".right"
    float damage;
    uint32_t severe_damage, damage_type, most_hits;
    float push;
    uint32_t tells_victim, counterable, recovery_time, asks_victim;
    uint32_t end_blend, turns_first, impact_animation, death_animation, turns_always, exchange, checks_group, starts_loud, hit_name, forward_speed, up_speed;
    uint32_t direction;                                    // number of "dir_left" and so on
    uint32_t blocked_value, breaks_blocks, director, first_director, last_director; float radius; uint32_t power;
    float blend;
    SoundRef hit_effect_2, hit_effect;
    uint32_t voice[2], blocked_effect[2], start_sound[2];
    uint32_t grabbed_sound[2], throw_sound[2];
};
static_assert(sizeof(AttackInfo) == 0xc0 && offsetof(AttackInfo, end_blend) == 0x38 && offsetof(AttackInfo, direction) == 0x64 && offsetof(AttackInfo, start_sound) == 0xa8);

// "May I hit you?"
struct AttackNotice {
    uint32_t unknown_00, other;
    Ptr<AIEntity> attacker;
    uint32_t hit_name;                                     // reactions to it
    uint32_t certain;                                      // no luck needed to defend
};

struct TaskRunner;
struct BehaviorTree;
struct Damageable;
struct HealthPools;
struct WeaponSlot;
struct Cloth;
struct Component;                                          // part of an entity that hears of all its changes: weapons, ...
struct SoundPlayer { addr table; uint8_t unknown_04[0x14 - 4]; addr sound; };
struct AIEntity {
    addr table;
    uint32_t unknown_004[2], name;
    uint8_t unknown_010[0x28 - 0x10];
    SoundPlayer sound;
    addr playing;                                          // that it plays
    uint32_t play_flags;                                   // of it; and:
    enum : uint32_t { Leaves = 0x10000, HiddenByScene = 0x40000 };
    uint8_t unknown_048[0x64 - 0x48];
    addr voice_bone;
    uint32_t unknown_068[2];
    addr damage_interface;                                 // object inside the entity: its virtual functions get this address
    uint8_t unknown_074[0xa4 - 0x74];
    addr pools;                                            // object inside the entity: health and others, see health_pools()
    uint8_t unknown_0a8[0x4a4 - 0xa8];
    addr middle_bone;
    uint8_t unknown_4a8[0x4b8 - 0x4a8];
    addr watcher;                                          // object inside the entity: hears when its target goes away
    addr radar_mark;                                       // object inside the entity
    uint32_t on_radar;
    uint32_t since_collision_sound;
    addr collision_sounds, death_sound;
    Ptr<AIDefinition> definition;
    Ptr<Entity> target;
    Ptr<AIEntity> wanted_target;                           // a script chose it
    uint32_t wanted_name;
    Ptr<TargetInfo> known_target;
    Ptr<TaskRunner> tasks;
    Ptr<BehaviorTree> behaviors;
    Ptr<BehaviorRecords> behavior_records;
    float no_cover_time;                                     // above 0: takes no cover
    Ptr<AIEntity> ally_in_the_way;
    Ptr<Ptr<WeaponSlot>> weapons;                          // hkArray
    int32_t weapon_count;
    uint32_t weapon_room;
    enum : uint32_t { VortexRequested = 4, Unknown10 = 0x10, MayMove20 = 0x20, Stunned = 0x40, Unknown80 = 0x80, AttackAnswered = 0x100, HasSplit = 0x200, ReactsNoMore = 0x400, IgnoresAttacks = 0x1000, Counters = 0x2000, Untouchable = 0x4000, AlwaysReacts = 0x8000 };
    uint32_t flags_504;
    enum : uint32_t { Unknown508_4 = 4, UpdatesNow = 8, GoesAtOnce = 0x10 }; // places the entity uses are not given back
    uint32_t flags_508;
    enum : uint32_t { Gravity = 2, Moves = 4, TurnsToWanted = 8, RagdollRuns = 0x10, Ragdoll = 0x20, HasBoneBodies = 0x40, HasImpulse = 0x100, Unknown200 = 0x200, Unknown400 = 0x400, Pushed = 0x800,
        FollowsWay = 0x4000, FollowsSpline = 0x8000, Fixed = 0x10000, IgnoresHeroes = 0x20000,
        Thrown = 0x80000, ObeysVelocity = 0x100000, UnknownVelocity = 0x200000, BodyTurned = 0x400000 };
    uint32_t flags_50c;
    enum : uint32_t { Unknown1 = 1, HeadJumps = 4, SpineJumps = 8, AimsAtTarget = 0x10, LooksAtTarget = 0x20, TurnsBones = 0x40, StartsAnew = 0x80, SlowMotion = 0x100 };
    uint32_t flags_510, team, path, stance;
    Vec home_place;
    enum : uint32_t { NoGrab, Free, Held, ThrownBack, ThrownForward };
    uint32_t grab, state, turn_number;
    float time_since_turn, time_dead;                      // time_dead: until the body goes away
    uint32_t blocking, block_key;
    Ptr<ReactionSet> blocked;                              // reactions to the attack it saw coming
    Ptr<Reaction> reaction;                                // the one it took
    uint32_t hits, time_of_hit;                            // hits since it could defend itself; milliseconds
    float defence_time;
    uint32_t vulnerable;
    Ptr<uint8_t> speech;                                   // the sound that speaks for it
    addr speaker;                                          // object inside the entity: plays the voices
    uint8_t unknown_56c[0x588 - 0x56c];
    uint32_t voice, voice_about, voice_task;               // what it says, about whom and during which task
    float frozen_time;
    addr frozen_effect, frozen_definition, ambient_effect;
    uint32_t spawner_name;
    addr spawner;
    uint32_t unknown_5ac;
    Vec moves_by;                                          // velocity
    zge::AnyPtr ragdoll;
    addr physics_state, physics_proxy, physics_body, physics_world;
    uint8_t unknown_5d4[0x5e0 - 0x5d4];
    Vec velocity_wanted, velocity_pushed;
    float next_corner[3];                                  // of its way
    uint32_t cleared_60c[5];
    Matrix wanted;                                         // it turns to this rotation
    Vec ragdoll_push;
    Vec up;
    uint32_t collision_group;
    uint8_t unknown_684[12];
    Vec ordered_velocity;                                  // of a message, for a while
    float ordered_time, landing_time;                      // landing_time: a thrown one may land from then on
    uint32_t unknown_6a8[2];
    Vec cleared_6b0;
    float ragdoll_part, ragdoll_change;
    enum : uint32_t { TurningLeft, TurningRight, NotTurning };
    uint32_t turning, turn_direction;
    float speed;
    addr ground;
    uint32_t ground_part;
    Ptr<List<Cloth>> cloth;
    Ptr<addr> ragdoll_bones;
    Ptr<Matrix> ragdoll_matrices;
    addr impulse_bone;
    uint32_t unknown_6ec;
    Vec impulse;
    Ptr<addr> bone_bodies;                                 // of those that collide by their bones
    addr death_animation;
    float animation_start, root_time, animation_time;
    uint32_t unknown_714[3];
    Vec root_place, root_turn, turned, played_at;          // of the skeleton's first bone in the animation that moves the entity
    uint32_t stepped_object, blended_animation, blended_animation_run;        // blended_animation: a second animation, blended over the other
    uint32_t thrown_animations[3], from_throw_order;
    Vec head_turn, spine_turn;
    uint32_t unknown_79c;
    float look_at[3];
    uint32_t unknown_7ac;
    float aim_at[3];
    uint32_t unknown_7bc, animation_for_bones, unknown_7c4;
    struct RagdollListener { addr table; Ptr<AIEntity> entity; uint8_t touches[18], unknown_1a[2]; uint32_t cleared_1c; } ragdoll_listener;
    addr freeze_effect, thruster_effect;
    static constexpr uint32_t kEffects = 8;
    addr effect_definitions[kEffects], effects[kEffects];
    uint32_t effect_flags[kEffects], effect_count, effects_on;              // effects_on: bits of the groups
    Ptr<List<Component>> components;                            // hear of all changes
    uint32_t unknown_85c;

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
    Setting* setting(uint32_t setting_name) { return setting_named(definition.get(), setting_name); }
};
static_assert(offsetof(AIEntity, frozen_time) == 0x594 && offsetof(AIEntity, wanted) == 0x620 && offsetof(AIEntity, ordered_velocity) == 0x690 && offsetof(AIEntity, ragdoll_part) == 0x6c0);
static_assert(offsetof(AIEntity, root_place) == 0x720 && offsetof(AIEntity, look_at) == 0x7a0 && offsetof(AIEntity, ragdoll_listener) == 0x7c8 && offsetof(AIEntity, freeze_effect) == 0x7e8);
static_assert(offsetof(AIEntity, definition) == 0x4d0 && offsetof(AIEntity, tasks) == 0x4e4 && offsetof(AIEntity, flags_504) == 0x504);
static_assert(offsetof(AIEntity, path) == 0x518 && offsetof(AIEntity, state) == 0x534 && offsetof(AIEntity, blocking) == 0x544);
static_assert(offsetof(AIEntity, weapons) == 0x4f8 && offsetof(AIEntity, spawner) == 0x5a8 && offsetof(AIEntity, impulse) == 0x6f0 && offsetof(AIEntity, components) == 0x858);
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
