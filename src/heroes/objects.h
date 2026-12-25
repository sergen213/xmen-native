#pragma once
// What missions and attacks need to know of the objects of the game. Only the known fields have names.
#include "port/port.h"
#include "zge/math.h"
#include "zge/random.h"
#include "zge/text.h"
#include <cstddef>

namespace xmn::heroes {
using port::Ptr;
consteval uint32_t operator""_id(const char* text, size_t) { return zge::name_hash(0, text); }

enum class Kind : uint8_t { Group, Fighter, Spawn, Character, Wolverine, Trigger, Sabretooth, Button, SpawnManager, Animated, Destructible, Target }; // of an entity

struct Vector {
    float x, y, z, w;
};

struct Matrix {
    Vector row[4];                                 // the last one is the position
};

struct Director {                                  // a running scene
    uint32_t table;
    uint8_t unknown_04[0x38];
    uint32_t unknown_3c;
    uint8_t unknown_40[0x54];
    uint32_t model;                                // 94: where it happens
    uint8_t unknown_98[0x28];
    void restart() { port::virtual_call<void>(this, 15); }
    void start() { port::virtual_call<void>(this, 3, 0u); }
    void attach(uint32_t to) { port::virtual_call<void>(this, 19, to); }
};
static_assert(offsetof(Director, unknown_3c) == 0x3c && offsetof(Director, model) == 0x94 && sizeof(Director) == 0xc0);
struct Clock;                                      // calls directors and functions later

// How much of one kind of damage counts.
struct DamageRule {
    uint8_t unknown_00[5], unknown_05, unknown_06[2];
    float factor;
};
static_assert(sizeof(DamageRule) == 0xc);

// Counts calls from scripts and calls a function of the mission when there were enough.
struct Relay {
    uint8_t unknown_00[0x28];
    uint32_t count;
    uint8_t unknown_2c[8];
    uint32_t enabled;                              // 34
};

struct HealthState {
    uint32_t table;
    uint8_t unknown_04[8];
    int32_t phase;                                 // c: of a boss
    void set(float value, uint32_t unknown_2 = 0) { port::virtual_call<void>(this, 3, value, unknown_2); }
    void clear_rules() { port::virtual_call<void>(this, 7); }
};

// Part of everything that can be hurt.
struct Health {
    uint32_t table;
    zge::x87 current() { return port::virtual_call<zge::x87>(this, 1, 0u); }
    zge::x87 maximum() { return port::virtual_call<zge::x87>(this, 2, 0u); }
    void protect(uint32_t a, uint32_t b) { port::virtual_call<void>(this, 4, a, b); }
    bool frozen() { return port::virtual_call<uint32_t>(this, 11) != 0; }
    HealthState* state() { return port::virtual_call<HealthState*>(this, 9); }
    bool dead() { return port::virtual_call<uint32_t>(this, 5) != 0; }
};

struct Entity {
    uint32_t table;
    uint8_t unknown_04[8];
    uint32_t name;                                 // hash
    void set_position(const Vector* v) { port::virtual_call<void>(this, 2, v); }
    void set_orientation(const Matrix* m) { port::virtual_call<void>(this, 3, m); }
    uint32_t model() { return port::virtual_call<uint32_t>(this, 6); }
    const Vector* position() { return port::virtual_call<const Vector*>(this, 13); } // may be missing
    void read_orientation(Matrix* to) { port::virtual_call<void>(this, 14, to); }
    void receive(uint32_t message, uint32_t argument = 0) { port::virtual_call<void>(this, 8, message, argument); }
};
static_assert(offsetof(Entity, name) == 0xc);

template <class T> Ptr<T> keep(T* object) { return {guest::to_guest(object)}; }

// What a hero does: the interpreter of his controls.
struct Commands {
    uint8_t unknown_00[9];
    uint8_t current;                               // number of the command that is running
};

// The powers of a hero that a level can forbid, as bits.
enum class Power : uint32_t { Teleport = 0, RelocatingAttack = 2, Heal = 3, HealCooldown = 4, SentinelShoulder = 5 };

// Wolverine, Iceman and Nightcrawler.
struct Hero : Entity {
    static constexpr Kind kind = Kind::Character;
    uint8_t unknown_10[0x18];
    Health health;                                 // 28
    uint8_t unknown_2c[0xd4 - 0x2c];
    Ptr<Commands> commands;                        // d4
    uint8_t unknown_d8[0xd74 - 0xd8];
    uint32_t unknown_d74;                          // Wolverine does not regain health
    uint8_t unknown_d78[0xd84 - 0xd78];
    uint32_t start_place;                          // where a new attempt begins
    uint8_t unknown_d88[4];
    uint32_t allowed;                              // d8c: bits of Power, 1 = allowed
    uint32_t used;                                 // d90: bits of Power since the mission has cleared them

    void allow(Power, bool);
    bool has_used(Power);
    bool healthy();                                // has all of its health
    void set_health(float value) { port::virtual_call<void>(this, 52, value); }
    void set_maximum_health(float value) { port::virtual_call<void>(this, 95, value); }
    zge::x87 cooldown();                            // Nightcrawler: milliseconds until he can disappear again
    bool teleporting();                            // Nightcrawler
};
static_assert(offsetof(Hero, health) == 0x28 && offsetof(Hero, unknown_d74) == 0xd74 && offsetof(Hero, start_place) == 0xd84 && offsetof(Hero, used) == 0xd90);

struct Wolverine : Hero {
    static constexpr Kind kind = Kind::Wolverine;
    uint8_t unknown_d94[0xf30 - 0xd94];
    float fury;                                    // f30
    uint8_t in_fury;
};
static_assert(offsetof(Wolverine, fury) == 0xf30 && offsetof(Wolverine, in_fury) == 0xf34);

// Part of everything that can be attacked.
struct Attackable {
    uint32_t table;
    uint32_t owner() { return port::virtual_call<uint32_t>(this, 1); } // address
};

struct Behaviour {
    uint8_t unknown_00[0x10];
    uint32_t allowed;                              // bits of what the character may do
};

constexpr uint32_t kSpawnNow = 0xb0300ce;           // message to a spawn; its name is unknown

// Everyone who is moved by the computer.
struct Fighter : Entity {
    static constexpr Kind kind = Kind::Fighter;
    uint8_t unknown_10[0x54];
    uint32_t mouth;                                // 64: name of the bone
    uint8_t unknown_68[8];
    Health health;                                 // 70
    uint8_t unknown_74[4];
    Attackable attackable;                         // 78
    uint8_t unknown_7c[0xa4 - 0x7c];
    uint32_t damage_filter;                        // a4: start of an object
    uint8_t unknown_a8[0x4c0 - 0xa8];
    uint8_t unknown_4c0;                           // Pyro: 0 as long as the mission controls him
    uint8_t unknown_4c1[0xf];
    struct Unknown4d0 { uint8_t unknown_00[0x354]; uint32_t unknown_354; };
    Ptr<Unknown4d0> unknown_4d0;
    uint8_t unknown_4d4[0x10];
    Ptr<uint32_t> actions;                         // 4e4
    Ptr<Behaviour> behaviour;                      // 4e8
    uint8_t unknown_4ec[0x504 - 0x4ec];
    uint32_t flags;                                // 504
    uint8_t unknown_508[0x518 - 0x508];
    uint32_t patrol_path;                          // 518: name
    uint8_t unknown_51c[0x48];
    uint32_t voice;                                // 564

    void speak(uint32_t line);                     // heard everywhere; the dead say nothing
    void set_health(float value) { port::virtual_call<void>(this, 32, value); }
    int32_t variant() { return port::virtual_call<int32_t>(this, 35); }
    void order(uint32_t behaviour, uint32_t argument); // the computer player may refuse
    void teleport(const Vector* to) { port::virtual_call<void>(this, 99, to); }
    void move_to(const void* point) { port::virtual_call<void>(this, 38, point); }
};
static_assert(offsetof(Fighter, health) == 0x70 && offsetof(Fighter, behaviour) == 0x4e8 && offsetof(Fighter, flags) == 0x504 && offsetof(Fighter, patrol_path) == 0x518);

// A vector on the stack of the game, for functions that load it with movaps.
class StackVector {
    struct Room { float f[8]; };
    port::Temporary<Room> room_;
    Vector* at_ = guest::ptr<Vector>((guest::to_guest(&*room_) + 15) & ~15u);
public:
    explicit StackVector(const Vector& v) { *at_ = v; }
    const Vector* get() const { return at_; }
};

class StackMatrix {
    struct Room { uint8_t bytes[sizeof(Matrix) + 32]; };
    port::Temporary<Room> room_;
public:
    Matrix* get() const { return guest::ptr<Matrix>((guest::to_guest(&*room_) + 31) & ~31u); }
};

// A place that the radar shows while its objective is open.
struct Marker;
struct Objective {
    uint8_t unknown_000[0x47c];
    Ptr<Ptr<Marker>> markers;                      // 47c
    uint32_t marker_count, marker_room;            // room: the two highest bits are flags
};
struct Marker {
    uint32_t table;
    uint8_t unknown_04[4];
    Ptr<Objective> objective;
    uint32_t visible;
    uint32_t place;                                // name
    void attach(uint32_t objective);               // name
};
static_assert(sizeof(Marker) == 0x14);

struct Vortex {
    uint8_t unknown_00[0x20];
    Vector centre;
    uint8_t unknown_30[0x20];
};
static_assert(sizeof(Vortex) == 0x50);

struct Damage {
    uint8_t unknown_00[0x20];
};

// The same for everything within a radius.
struct BlastDamage {
    float amount;
    uint8_t unknown_04[0xc];
    uint32_t kind;
    uint8_t unknown_14[0x10];
};
static_assert(sizeof(BlastDamage) == 0x24);

struct Destructible : Entity {
    uint8_t unknown_10[0xa0];
    Health health;                                 // b0
    uint8_t unknown_b4[0x10];
    uint32_t flags;                                // c4
    uint8_t unknown_c8[0x4bc - 0xc8];
    uint32_t unknown_4bc;
    bool destroyed() const { return flags >> 31; }
};
static_assert(offsetof(Destructible, health) == 0xb0 && offsetof(Destructible, unknown_4bc) == 0x4bc);

struct Trigger : Entity {
    static constexpr Kind kind = Kind::Trigger;
    void switch_to(bool on) { port::virtual_call<void>(this, 18, uint32_t(on)); }
};

struct Button : Entity {
    uint8_t unknown_10[0x90];
    uint32_t usable;                               // a0
};

struct SpawnManager : Entity {
    uint8_t unknown_10[0x24];
    uint32_t running;                              // 34
};

struct AnimatedObject : Entity {
    static constexpr Kind kind = Kind::Animated;
    uint8_t unknown_10[0x2c];
    uint32_t unknown_3c;
};
static_assert(offsetof(Button, usable) == 0xa0 && offsetof(SpawnManager, running) == 0x34 && offsetof(AnimatedObject, unknown_3c) == 0x3c);

struct Group : Entity {
    static constexpr Kind kind = Kind::Group;
    uint8_t unknown_10[0x1c];
    Ptr<Fighter> members[0x80];                    // 2c: with gaps
    uint8_t unknown_22c[0x430 - 0x22c];
    uint32_t living;                               // 430
    void reset() { port::virtual_call<void>(this, 38); }
};
static_assert(offsetof(Group, living) == 0x430);

Hero* the_hero();
Entity* find_entity(uint32_t name);                // nullptr when there is none
void* cast_entity(Entity*, Kind);                  // nullptr when it is something else
template <class T> T* as(Entity* e) { return static_cast<T*>(cast_entity(e, T::kind)); }
void* cast_character(Hero*, Kind);
Fighter* fighter_with(Health*);                    // nullptr when it belongs to something else
void hurt_protected(Fighter*, float amount, uint32_t kind); // although nothing else can hurt him now
uint32_t find_animation(const char* name);
Relay* new_relay(const char* name, uint32_t function, uint32_t calls, uint32_t unknown_5, uint32_t enabled);
bool read_position(Entity*, Vector* to);           // three numbers, or none
// Complains when there is none or when it is something else, and returns it in any case.
Entity* require_entity(uint32_t name, Kind, uint32_t unknown_2 = 0);
template <Kind K> Entity* require(uint32_t name, uint32_t unknown_2) { return require_entity(name, K, unknown_2); }
inline Destructible* require_target(uint32_t name) { return static_cast<Destructible*>(require_entity(name, Kind::Target)); }
Group* require_group(uint32_t name);               // complains when there is none
Director* new_director(const void* definition);    // not started yet; nullptr without memory
Fighter* group_slot(Group*, uint32_t slot);
Fighter* living_member(Group*, uint32_t index);

// A sound that a mission keeps loaded.
struct Voice {
    uint32_t sound;
    uint32_t state;
    void load(uint32_t name);
    void play();
};

using zge::next_random;                            // every call counts for everything that happens later
uint32_t random_below(uint32_t count);             // 0 without using a number when count is 0
template <size_t N> uint32_t random_choice(const uint32_t (&names)[N]) { return names[next_random() % N]; }
} // namespace xmn::heroes
