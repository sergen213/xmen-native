#pragma once
// More enemies with a class of their own: the Silver Samurai, the giant Sentinel and the fire serpent. Others are in bosses.h.
#include "world/ai_task.h"
#include "world/entity.h"
#include "zge/animation.h"

namespace xmn::world {
struct Behavior;
struct SilverSamurai : AIEntity {
    float state_time;
    uint32_t debugs;                                       // from here on: settings of its definition
    float wound_step, wounded_below;                       // health; below it a hit makes it "Wounded"
    uint32_t unknown_870[4];

    static SilverSamurai* construct(SilverSamurai*, const char* name, const void* source);
    static SilverSamurai* create(const char* name, const void* source);
    static SilverSamurai* destroy(SilverSamurai*, uint32_t with_memory);
    static uint32_t type(SilverSamurai*);
    static uint32_t message(SilverSamurai*, uint32_t name, void* data);
    static int hurt(addr damage_interface, Damage*, uint32_t);
    static int react(SilverSamurai*, ReactionSet*, const Damage*, uint32_t shown);
    static void update(SilverSamurai*, float dt);
    static void set_state(SilverSamurai*, uint32_t);
    static void become_untouchable(SilverSamurai*);
    static void end_charge(SilverSamurai*);
    static void pool_event(void* damageable, uint32_t pool, uint32_t phase);
};
static_assert(sizeof(SilverSamurai) == 0x880 && offsetof(SilverSamurai, wounded_below) == 0x86c);

struct BlendStep {                                         // a zge::PoseStep of the giant Sentinel's own
    uint32_t name;
    Ptr<zge::Pose> first, second, to;
    addr next, run, release;
    float weight;                                          // rises while the second one plays, then falls
    uint32_t unknown_20[8];
    Ptr<AIEntity> owner;
};
static_assert(sizeof(BlendStep) == 0x44);
struct GiantSentinel : AIEntity {                          // dies when all six parts are destroyed
    struct PartListener { addr table; Ptr<GiantSentinel> owner; } listener;
    int32_t parts_destroyed;
    uint32_t sees_all;
    uint32_t unknown_870[4];

    static GiantSentinel* construct(GiantSentinel*, const char* name, const void* source);
    static GiantSentinel* create(const char* name, const void* source);
    static void destruct(GiantSentinel*);
    static GiantSentinel* destroy(GiantSentinel*, uint32_t with_memory);
    static uint32_t type(GiantSentinel*);
    static void update(GiantSentinel*, float dt);
    static int hurt(addr damage_interface, Damage*, uint32_t);
    static int is_on_radar(addr radar_mark);
    static void set_up(GiantSentinel*);
    static void arm(GiantSentinel*, uint32_t part);
    static void part_was_hit(GiantSentinel*, void* part, const Damage*);
    static void tell_part_was_hit(PartListener*, void* part, const Damage*);
    static PartListener* destroy_listener(PartListener*, uint32_t with_memory);
};
static_assert(sizeof(GiantSentinel) == 0x880);
int set_body_group(zge::SceneObject*, AIEntity*);          // visitors
int is_sentinel_part(zge::SceneObject*, struct NamedPart*);
void blend_upper_body(zge::SceneObject*, BlendStep*);
void blend_hit(zge::SceneObject*, BlendStep*);
void release_blend(zge::SceneObject*, BlendStep*);

struct FireSerpent : AIEntity {
    float shake_time;
    addr skeleton, bone;
    float state_time;
    uint32_t volleys;                                      // since it opened the last time
    float health_when_opened;
    addr shield;                                           // effect
    uint8_t has_shield, unknown_87d[3];
    float age, shield_delay, slow_duration, slow_time;
    uint8_t is_slow, unknown_891[3];
    float slow_factor, shake_duration;
    uint32_t unknown_89c;
    Vec shake;
    float shake_speed, shake_wait, shake_delay;
    uint32_t debugs, shake_state;
    float most_open_time;
    uint32_t most_volleys;
    float open_health, volley_pause;                       // open_health: closes when it lost so much
    uint32_t unknown_8d4[3];

    static FireSerpent* construct(FireSerpent*, const char* name, const void* source);
    static FireSerpent* create(const char* name, const void* source);
    static FireSerpent* destroy(FireSerpent*, uint32_t with_memory);
    static uint32_t type(FireSerpent*);
    static uint32_t message(FireSerpent*, uint32_t name, void* data);
    static void set_state(FireSerpent*, uint32_t);
    static void update(FireSerpent*, float dt);
    static void update_state(FireSerpent*, float dt);
    static void update_shake(FireSerpent*, float dt);
    static int react(FireSerpent*, ReactionSet*, const Damage*, uint32_t shown);
};
static_assert(sizeof(FireSerpent) == 0x8e0 && offsetof(FireSerpent, shake) == 0x8a0 && offsetof(FireSerpent, volley_pause) == 0x8d0);
} // namespace xmn::world
