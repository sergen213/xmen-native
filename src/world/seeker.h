#pragma once
// The seeker of a Sentinel (xmenSentinelDroneCommand_Seeker): waits, flies to the hero, blinks and explodes. It steers a mobile.
#include "world/level_things.h"
#include "world/mobile.h"

namespace xmn::world {
struct Seeker : StateMachine {
    enum Slot : uint32_t { Change = 6, Begin = 10, SeesHero, Activate, GoAhead, Chase, IsNear, Brake, Charge };
    enum State : uint32_t { Begins = 0, Dies = 4, Vanishes = 5, Arms = 1000, Waits, Wakes, Chases, Blinks, Burns }; // states[0]
    Ptr<Mobile> mobile;
    addr hero;
    float arming_time, activation_range;                   // the ranges are squares
    float activation_time, detonation_range, detonation_delay, burning_time;
    uint32_t explodes_by_touch, checks_sight;
    uint32_t at_path_end;                                  // what it does there: a name
    uint32_t is_active;

    static Seeker* construct(Seeker*, Mobile*);
    static Seeker* create(Mobile*);
    static Seeker* destroy(Seeker*, uint32_t with_memory);
    static int update_state(Seeker*, float dt);            // StateMachine::Answer
    static int message(Seeker*, uint32_t name, void* data);
    static void touches(Seeker*, const void* news);
    static void begin(Seeker*);
    static int sees_hero(Seeker*);
    static void activate(Seeker*);
    static void go_ahead(Seeker*, uint32_t on);
    static void chase(Seeker*);
    static int is_near(Seeker*);
    static void brake(Seeker*);
    static void charge(Seeker*);
};
static_assert(sizeof(Seeker) == 0x68 && offsetof(Seeker, mobile) == 0x38 && offsetof(Seeker, at_path_end) == 0x60);
} // namespace xmn::world
