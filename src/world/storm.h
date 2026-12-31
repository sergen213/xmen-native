#pragma once
// Storm, who flies along with the hero and strikes with lightning (xmenStorm), and the place where she appears (xmenStormSpawn).
#include "world/anim_object.h"
#include "world/destructible.h"
#include "world/health_pools.h"

namespace xmn::world {
struct Storm : AnimObject {
    enum Slot : uint32_t { SetPlace = 2, SetRotation = 4, Place = 13, GetAxes = 14, PlayAnimation = 18, ChangeState = 20, Reset, Start, Update };
    enum Does : uint32_t { Flies, Stands, Gathers, Strikes, HasStruck }; // variable of the original; there is only one Storm
    static constexpr uint32_t kLevels = 6;
    addr damage_interface, watcher;
    RadarBlip blip;                                        // 78
    uint32_t states[kLevels];
    float times[kLevels];
    uint32_t data[kLevels][8];
    uint32_t cleared_170[4];
    Vec first_place;
    uint32_t unknown_190[4];
    Matrix first_axes;
    Ptr<CoverNode> goal;                                   // the place next to the one she helps
    addr library;                                          // her animations
    // How her animation turns her, as RootMotion does it for a hero, but kept here: tracks of the bone, what they were at the last step.
    uint32_t turns, places, unknown_1f0, turn_is_there, place_is_there, unknown_1fc; // 1e8
    Vec place_of_bone_then, turn_of_bone_then;             // 200
    uint32_t unknown_220[4];
    float animation_start, animation_time;                 // 230
    float health;
    HealthPools pools;                                     // 23c
    addr phantom, proxy, target;                           // target: whom she helps
    uint32_t unknown_648[22];
    float time_a, time_b;
    uint32_t unknown_6a8[6];

    static Storm* construct(Storm*, const char* name, const void* source);
    static Storm* create(const char* name, const void* source);
    static void destruct(Storm*);
    static Storm* destroy(Storm*, uint32_t with_memory);
    static uint32_t type(Storm*);
    static int message(Storm*, uint32_t name, void* data);
    static void enter(Storm*, uint32_t level, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
    static int change_state(Storm*, uint32_t level, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t); // virtual
    static void count_times(Storm*, float dt);
    static void reset(Storm*);
    static int start(Storm*, float dt);
    static int fly(Storm*, float dt);
    static void update(Storm*, float dt);
    static void create_body(Storm*);
    static void remove_body(Storm*);
    static void set_place(Storm*, const Vec*);
    static void set_rotation(Storm*, const Vec* quaternion);
    static void set_axes(Storm*, const Matrix*);
    static void set_first_axes(Storm*, const Matrix*);
    static void turn_with_animation(Storm*, uint32_t model, uint32_t, uint32_t, float time); // called by the player of her animation
    static void pelvis_place(AnimObject*, Vec* to);        // also of heroes
    static void foot_place(AnimObject*, Vec* to);
    // of the objects inside her
    static uint32_t is_busy(addr damage_interface);
    static x87 points_now(addr damage_interface, uint32_t pool);
    static x87 most_points(addr damage_interface, uint32_t pool);
    static uint32_t may_be_aimed_at(addr watcher);
    static void radar_place(addr blip, float* to);
};
static_assert(sizeof(Storm) == 0x6c0 && offsetof(Storm, first_axes) == 0x1a0 && offsetof(Storm, health) == 0x238 && offsetof(Storm, pools) == 0x23c);
static_assert(offsetof(Storm, turns) == 0x1e8 && offsetof(Storm, animation_start) == 0x230);
static_assert(offsetof(Storm, target) == 0x644 && offsetof(Storm, time_b) == 0x6a4 && offsetof(Storm, first_place) == 0x180);
void storm_gathers();
void storm_strikes();
void storm_has_struck();

struct StormSpawn {
    addr table;
    uint32_t unknown_04[9];
    uint32_t waits;

    static StormSpawn* create(const char* name, const void* source);
    static uint32_t type(StormSpawn*);
    static int message(StormSpawn*, uint32_t name, void* data);
    static addr find(StormSpawn*);                         // her, when she is there already
    static int spawn(StormSpawn*);
    static int place_is_free(StormSpawn*);
    static void update(StormSpawn*, float dt);
};
static_assert(sizeof(StormSpawn) == 0x2c);
} // namespace xmn::world
