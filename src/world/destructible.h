#pragma once
// What the physics move and what the player can break: crates, barrels, walls, glass; also curtains.
#include "world/anim_object.h"
#include "world/health_pools.h"
#include "zge/cloth.h"

namespace xmn::world {
struct BodyTouch { addr first, second; uint32_t unknown_08; addr other; uint32_t surface, unknown_14; float strength; uint32_t is_wanted; }; // two bodies touch; first and second: their "collidables"

struct Dynamic : AnimObject {                              // xmenDynamic: a thing with a rigid body
    enum Slot : uint32_t { Place = 13, SetInWorld = 20, KindName = 22, Reset, HitBy, MostPush, Collided, Parted, Step };
    enum Flag : uint32_t { WantsWorld = 1, WorldChanges = 2, WantsReset = 4, InWorld = 8 };
    float sound_time;                                      // since its last sound; -1: none yet
    addr sounds;                                           // of collisions
    uint16_t touches, unknown_7a;
    uint32_t state;
    Vec first_place, first_turn;
    uint32_t resets_with_hero, unknown_a4[3];              // when he comes back to life

    static Dynamic* construct(Dynamic*, const char* name, const void* source);
    static Dynamic* create(const char* name, const void* source);
    static void destruct(Dynamic*);
    static Dynamic* destroy(Dynamic*, uint32_t with_memory);
    static int is_in_world(const Dynamic*);
    static void set_in_world(Dynamic*, uint32_t on);
    static const char* kind_name(Dynamic*);                // its name without a prefix and a number at the end
    static void reset(Dynamic*);
    static void hit_by(Dynamic*, float strength, void* who);
    static x87 most_push(Dynamic*);
    static void collided(Dynamic*, const BodyTouch*);
    static void parted(Dynamic*, uint32_t);
    static void step(Dynamic*, float dt);
    static int message(Dynamic*, uint32_t name, void* data);
};
static_assert(sizeof(Dynamic) == 0xb0 && offsetof(Dynamic, first_turn) == 0x90 && offsetof(Dynamic, resets_with_hero) == 0xa0);
struct BodyListener {                                      // tells it what its body does
    addr table, inner_table;
    Ptr<Dynamic> owner;
    static void touched(BodyListener*, uint32_t touch);
    static void parted(BodyListener*, uint32_t touch);
    static void body_gone(addr inner, addr body);
    static BodyListener* destroy(BodyListener*, uint32_t with_memory);
};
void make_inertia_even(addr body, float most);             // no axis has more than `most` times the least
void push_body(addr body, const Vec* force, const Vec* place, float most); // most: change of speed

// What a hero's blow says to the thing it hits, for slot TakeStrike.
struct Strike {
    uint32_t unknown_00;
    float amount;
    uint32_t unknown_08[2];
    Vec place;
    uint32_t unknown_20;
    addr from;
    uint32_t unknown_28[2];
    Vec force;
    uint32_t was_pushed;                                   // one push for all that the blow hits
};
static_assert(offsetof(Strike, force) == 0x30 && offsetof(Strike, from) == 0x24);
struct Destructible : Dynamic {
    enum Slot : uint32_t { TakeDamage = 29, EndEffects, ShowPhase, StartEffects, Restart, Stays, TakeStrike };
    static constexpr uint32_t kEffects = 10;               // the first one for the whole thing, one for each phase
    addr damage_interface, sounds_of_damage;
    uint32_t wants_reset;
    HealthPools pools;                                     // bc
    addr effects[kEffects];
    int32_t phase;                                         // that is shown
    uint32_t last_damage;                                  // its type
    uint32_t unknown_4ec;
    Vec force, force_place;                                // of the last hit
    uint32_t is_gone, unknown_514[3];

    static Destructible* construct(Destructible*, const char* name, const void* source);
    static Destructible* create(const char* name, const void* source);
    static void destruct(Destructible*);
    static Destructible* destroy(Destructible*, uint32_t with_memory);
    static void set_in_world(Destructible*, uint32_t on);
    static void reset(Destructible*);
    static void hit_by(Destructible*, float strength, void* who);
    static void collided(Destructible*, BodyTouch*);
    static void step(Destructible*, float dt);
    static int message(Destructible*, uint32_t name, void* data);
    static void end_effects(Destructible*);
    static void show_phase(Destructible*);
    static void start_effects(Destructible*);
    static void restart(Destructible*);
    static uint32_t stays(Destructible*);                  // its remains do not disappear
    static uint32_t take_damage(Destructible*, const Damage*); // is it broken now?
    static uint32_t take_strike(Destructible*, Strike*);   // did it do anything to it?
    static int hurt(addr damage_interface, const Damage*, HealthPools::Result*);
    static uint32_t is_broken(addr damage_interface);
    static int is_beaten(addr damage_interface);
};
static_assert(sizeof(Destructible) == 0x520 && offsetof(Destructible, damage_interface) == 0xb0 && offsetof(Destructible, effects) == 0x4bc && offsetof(Destructible, force) == 0x4f0);
Damage* make_damage(Damage*, float amount, uint32_t type, addr from);

struct RadarBlip { addr table; uint8_t is_visible, unknown_05[3]; };
struct TargetableDestructible : Destructible {             // the heroes aim at it
    addr watcher;
    RadarBlip blip;
    uint32_t can_be_targeted, has_kind, off_radar;
    int32_t kind;
    uint32_t unknown_53c;

    static TargetableDestructible* construct(TargetableDestructible*, const char* name, const void* source);
    static TargetableDestructible* create(const char* name, const void* source);
    static void destruct(TargetableDestructible*);
    static TargetableDestructible* destroy(TargetableDestructible*, uint32_t with_memory);
    static void restart(TargetableDestructible*);
    static int message(TargetableDestructible*, uint32_t name, void* data);
    static uint32_t take_strike(TargetableDestructible*, Strike*); // a broken one is no longer aimed at
    static int hurt(addr damage_interface, const Damage*, HealthPools::Result*);
    static uint32_t is_target(addr watcher);
    static void target_place(addr watcher, float* to);
    static uint32_t is_on_radar(addr blip);
    static void radar_place(addr blip, float* to);
};
static_assert(sizeof(TargetableDestructible) == 0x540 && offsetof(TargetableDestructible, blip) == 0x524);

struct StepTimer {                                         // called for so many steps
    addr table;
    zge::Link link;
    float interval, time_left;
    uint8_t runs, unknown_15[3];
    int32_t steps;
    static StepTimer* construct(StepTimer*, float, uint32_t runs);
    static void destruct(StepTimer*);
    static void step(StepTimer*, float dt);
};
void update_step_timers(float dt);
// A box in the world of the physics that pushes everything inside, for two steps: what was fixed breaks.
struct AreaInfo {
    int32_t steps;
    uint32_t unknown_04[3];
    Vec force, place, low, high;
    uint32_t filter, unknown_54[3];
    static AreaInfo* construct(AreaInfo*, int32_t steps);
};
struct ForceArea {
    uint8_t phantom[0xa0];                                 // hkAabbPhantom
    StepTimer timer;
    uint32_t unknown_bc;
    Vec force, place;
    static ForceArea* construct(ForceArea*, const AreaInfo*);
    static void destruct(ForceArea*);
    static ForceArea* destroy(ForceArea*, uint32_t with_memory);
    static void touched(ForceArea*, addr shape_place);
    static void elapsed(StepTimer*);
};
static_assert(sizeof(ForceArea) == 0xe0 && offsetof(ForceArea, force) == 0xc0);

struct Curtain : AnimObject {                              // xmenCloth: a cloth with a body for each point
    addr damage_interface, sounds, sounds_of_damage;
    uint32_t moves, was_moved, has_bodies;
    Ptr<zge::Cloth> figure;
    float lowest;                                          // height of its fixed points
    uint32_t hits;
    addr effect;
    float sound_time;
    uint32_t unknown_9c;
    static Curtain* construct(Curtain*, const char* name, const void* source);
    static Curtain* create(const char* name, const void* source);
    static void destruct(Curtain*);
    static Curtain* destroy(Curtain*, uint32_t with_memory);
    static void give_bodies(Curtain*);
    static int message(Curtain*, uint32_t name, void* data);
    static int hurt(addr damage_interface, const Damage*, HealthPools::Result*);
};
static_assert(sizeof(Curtain) == 0xa0 && offsetof(Curtain, figure) == 0x88 && offsetof(Curtain, sound_time) == 0x98);
} // namespace xmn::world
