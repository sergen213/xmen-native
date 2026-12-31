#pragma once
// Smaller things of a level: what can be collected, clocks, alarms and their sensors, sounds at a place, and the functions of the scripts.
#include "world/trigger.h"
#include "world/anim_object.h"
#include "zge/priority_queue.h"
#include <array>

namespace xmn::world {
// ---- pickup.cpp: xmenPickup
struct Pickup {
    enum Kind : uint32_t { SentinelTech, WeaponXDossier };
    addr table;
    uint8_t unknown_04[0x28 - 4];
    addr contact_listener;                                 // object inside it
    uint32_t kind, number;                                 // number: its bit in the saved game
    addr shape, phantom, effect, taken_effect;
    uint32_t wanted;                                       // whether it can be taken; done in the next step
    uint32_t from_checkpoint;                              // INFERENCE: what a restart brings back

    template <class R, class... A> R call(uint32_t slot, A... args) { return port::virtual_call<R>(this, slot, args...); }
    static Pickup* construct(Pickup*, const char* name, const void* source);
    static Pickup* create(const char* name, const void* source);
    static void destruct(Pickup*);
    static Pickup* destroy(Pickup*, uint32_t with_memory);
    static void create_body(Pickup*);
    static void end_effect(Pickup*);
    static void end_taken_effect(Pickup*);
    static void start_effect(Pickup*);
    static void show_enabled(Pickup*);
    static void show_disabled(Pickup*);
    static void enable(Pickup*, uint32_t on, uint32_t at_once);
    static void take(Pickup*);
    static void restore(Pickup*);
    static int message(Pickup*, uint32_t name, void* data);
    static void step(Pickup*, float dt);
    static void touched(addr contact_listener, const original::PhantomTouches*);
};
static_assert(sizeof(Pickup) == 0x4c);
void collect_checkpoint_pickups();                         // for all of the level
void forget_checkpoint_pickups();

// ---- clocks.cpp
struct Timer { uint32_t counts_up, number, receiver, message, data, is_shown; };
struct Clocks {
    uint32_t now;                                          // milliseconds
    zge::PriorityQueue queue;                              // of Timer, the one that is due first in front
    uint32_t unknown_14;
    Ptr<Timer> shown;                                      // one is on the screen
    int32_t until, value, start;
    uint32_t tells_nobody;

    static uint32_t add(Clocks*, float seconds, uint32_t receiver, uint32_t message, uint32_t data); // its number
    static uint32_t show(Clocks*, float seconds, uint32_t receiver, uint32_t message, uint32_t data, uint32_t counts_up, uint32_t tells_nobody);
    static Timer* find(Clocks*, uint32_t number);
    static int stop(Clocks*, uint32_t number);
    static int32_t time_of(Clocks*, uint32_t number);     // of the one on the screen what it shows; else how long until it is due
    static void add_time(Clocks*, int32_t milliseconds);  // to the one on the screen
    static void restart(Clocks*);
    static void update(Clocks*, float dt);
    static void clear(Clocks*);
};
static_assert(sizeof(Clocks) == 0x2c && offsetof(Clocks, shown) == 0x18);
Clocks* clocks();
// A clock of the level; with `shown` it counts down on the screen.
void start_clock(float seconds, uint32_t receiver, uint32_t message, uint32_t data, uint32_t shown);
void delete_clocks();
// Functions of the scripts of the missions.
uint32_t execute_later(float seconds, uint32_t receiver, uint32_t data, uint32_t is_shown);
uint32_t play_director_later(float seconds, uint32_t director, uint32_t is_shown);
uint32_t difficulty();
void* find_object(uint32_t name, uint32_t type);           // type 0: any
void* find_thing(uint32_t name);                           // also what is only in the scene
addr start_effect_on(uint32_t name, uint32_t ends_itself, addr model); // 0 if it ends by itself
int execute(uint32_t name, uint32_t data);
int send_script_message(uint32_t message, void* who);
int tell_objectives(uint32_t message, uint32_t objective);
void show_objective_text(uint32_t name, uint32_t stops_game);
struct Relay {                                             // after so many messages it sends one itself
    addr table;
    uint8_t unknown_04[0x28 - 4];
    uint32_t count, wanted, receiver, is_enabled, waits_for, message, data;
    static Relay* create(const char* name, const void* source);
    static int count_message(Relay*);
    static int receive(Relay*, uint32_t name, void* data);
};
static_assert(sizeof(Relay) == 0x44);
Relay* create_relay(const char* name, uint32_t receiver, uint32_t waits_for, uint32_t wanted, uint32_t data, uint32_t is_enabled);

// ---- alarm.cpp
struct Alarm {                                             // the only one of a level
    enum State : uint32_t { Calm, Broken, Rings, Ended };
    addr table;
    uint8_t unknown_04[0x28 - 4];
    uint32_t state;
    static Alarm* create(const char* name, const void* source);
    static int message(Alarm*, uint32_t name, void* data);
};
static_assert(sizeof(Alarm) == 0x2c);
void delete_alarm(Alarm*);
void ring_alarm();
void break_alarm();
void reset_alarm();
struct Sensor : AnimObject {                               // turns to and fro; whoever comes into its view starts the alarm
    uint32_t is_on;
    addr effect;
    uint32_t unknown_78[2];
    Vec first_direction;
    float yaw, pitch;                                      // since then, degrees
    uint32_t swings_back, unknown_9c;
    static Sensor* construct(Sensor*, const char* name, const void* source);
    static Sensor* create(const char* name, const void* source);
    static Sensor* destroy(Sensor*, uint32_t with_memory);
    static void swing(Sensor*, float dt);
    static void turn_on(Sensor*, uint32_t on);
    static int look(Sensor*);                              // 1: it sees the hero
    static int message(Sensor*, uint32_t name, void* data);
};
static_assert(sizeof(Sensor) == 0xa0 && offsetof(Sensor, yaw) == 0x90);

// ---- point_sound.cpp
struct PointSound {
    enum Flag : uint8_t { Flag1 = 1, Wanted = 2 };
    addr table;
    uint8_t unknown_04[0x28 - 4];
    uint32_t sound[2];
    struct Attached { addr table; SoundSlot slot; Ptr<Entity> to; addr others[2]; uint32_t unknown_18[2]; } source; // plays where somebody is
    float strength;
    float nearest, farthest;                               // of the listener
    uint8_t flags, unknown_5d[3];
    static PointSound* construct(PointSound*, const char* name, const void* source);
    static PointSound* create(const char* name, const void* source);
    static PointSound* destroy(PointSound*, uint32_t with_memory);
    static void start(PointSound*, uint32_t flag);
    static int message(PointSound*, uint32_t name, void* data);
};
static_assert(sizeof(PointSound) == 0x60 && offsetof(PointSound, strength) == 0x50);

struct StateMachine {                                      // xmenStateMachine: up to six levels of states
    enum Answer : int { Ready = 1, AskOwner = 2 };
    addr table;
    Ptr<StateMachine> owner;
    uint32_t states[6];
    float times[6];                                        // seconds in each
    static StateMachine* construct(StateMachine*, StateMachine* owner);
    static void destruct(StateMachine*);
    static void clear(StateMachine*);                      // every level and its time
    static void change(StateMachine*, uint32_t level, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t); // this level and all below it
    static void update(StateMachine*, float dt);
};
} // namespace xmn::world
