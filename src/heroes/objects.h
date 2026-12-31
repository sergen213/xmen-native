#pragma once
// What missions and attacks need to know of the objects of the game. Only the known fields have names.
#include "port/port.h"
#include "zge/math.h"
#include "zge/random.h"
#include "zge/text.h"
#include <cstddef>
#include <cstring>

// Fields called set_only_<offset>, cleared_<offset> and value_<offset>: the rewritten code writes or copies them and does not read them; who does in
// the rest of the original program is not known yet.
namespace xmn::heroes {
using port::Ptr;
consteval uint32_t operator""_id(const char* text, size_t) { return zge::name_hash(0, text); }

enum class Kind : uint8_t { Group, Fighter, Spawn, Character, Wolverine, Trigger, Sabretooth, Button, SpawnManager, Animated, Destructible, Target, TriggerHurt }; // of an entity

using zge::Vector;
using zge::Matrix;
using zge::Quaternion;
using zge::x87;

struct Director {                                  // a running scene
    uint32_t table;
    uint8_t unknown_04[0x38];
    uint32_t is_kept;
    uint8_t unknown_40[0x54];
    uint32_t model;                                // 94: where it happens
    uint8_t unknown_98[0x28];
    void restart() { port::virtual_call<void>(this, 15); }
    void start() { port::virtual_call<void>(this, 3, 0u); }
    void attach(uint32_t to) { port::virtual_call<void>(this, 19, to); }
};
static_assert(offsetof(Director, is_kept) == 0x3c && offsetof(Director, model) == 0x94 && sizeof(Director) == 0xc0);
struct Clock;                                      // calls directors and functions later

// How much of one kind of damage counts.
struct DamageRule {
    uint8_t unknown_00[5], output, unknown_06[2];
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
    void set(float value, uint32_t pool = 0) { port::virtual_call<void>(this, 3, value, pool); }
    void clear_rules() { port::virtual_call<void>(this, 7); }
};

// Part of everything that can be hurt.
struct Hero;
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
// Number of its creation (+0x10); unlike the address, no later entity has it again.
inline uint32_t serial_of(const Entity* e) { return e ? guest::ref<uint32_t>(guest::to_guest(e) + 0x10) : 0; }

template <class T> Ptr<T> keep(T* object) { return {guest::to_guest(object)}; }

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
    uint8_t on_radar;                           // Pyro: 0 as long as the mission controls him
    uint8_t unknown_4c1[0xf];
    struct EnemyDefinition { uint8_t unknown_00[0x24]; uint32_t name; uint8_t unknown_28[0x32c]; uint32_t shows_health; };
    Ptr<EnemyDefinition> definition;
    uint8_t unknown_4d4[0x10];
    Ptr<uint32_t> actions;                         // 4e4
    Ptr<Behaviour> behaviour;                      // 4e8
    uint8_t unknown_4ec[0x504 - 0x4ec];
    uint32_t flags;                                // 504
    uint8_t unknown_508[0x518 - 0x508];
    uint32_t patrol_path;                          // 518: name
    uint8_t unknown_51c[0x48];
    uint32_t voice;                                // 564

    bool attackable_active() { return port::virtual_call<uint32_t>(&attackable, 2) != 0; }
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

// What nobody writes into it, like the place of a rotation, is garbage in the original.
class StackMatrix {
    struct Room { uint8_t bytes[sizeof(Matrix) + 32]; };
    port::Temporary<Room> room_;
public:
    StackMatrix() {
        const float unset = port::undefined_number();
        for (Vector& row : get()->row) row = {unset, unset, unset, unset};
    }
    Matrix* get() const { return guest::ptr<Matrix>((guest::to_guest(&*room_) + 31) & ~31u); }
};

struct Text { char characters[64]; };
// The original wants texts in its own memory. It only reads them.
template <class F> void with_text(const char* text, F call) {
    port::Temporary<Text> copy;
    std::strncpy(copy->characters, text, sizeof copy->characters - 1);
    call(static_cast<const char*>(copy->characters));
}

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

// An attack, as whoever is hit gets it.
struct AttackInfo {
    Ptr<const char> impact_sound, death_sound;     // endings of names
    uint32_t unknown_08, set_only_0c, set_only_10, unknown_14, set_only_18;
    uint8_t unknown_1c[4];
    uint32_t unavoidable;                          // 20
    uint8_t unknown_24[4];
    uint32_t set_only_28, set_only_2c;
    float set_only_30;
    uint32_t unknown_34, unknown_38;
    uint8_t unknown_3c[4];
    uint32_t set_only_40;
    uint32_t missed;                               // 44: Wolverine was out of reach
    uint32_t reaction, attack_name;                 // 48: how the victim moves; name
    Vector place, normal;                          // 50
    float severe;                                  // 70: part of the damage that heals slowly
    uint8_t unknown_74[0xc];
};
struct HitPlace {
    Vector place, direction;
    Ptr<struct Collidable> what;                   // 20
    uint8_t unknown_24[0xc];
    Vector normal;                             // counts instead of `direction` as long as the victim has none in this step; of projectiles: the normal
    uint32_t material;                             // 40: number of the material at the place
    uint8_t unknown_44[0xc];
};
struct Damage {
    struct Source { uint8_t unknown_00[0x10]; uint32_t kind; };
    float amount, bleeding_seconds;                      // the second one: seconds of bleeding
    uint32_t unknown_08, unknown_0c, kind;                     // 10
    Ptr<Hero> attacker;
    Ptr<Source> source;
    Ptr<const HitPlace> hit;                       // 1c
    Ptr<const AttackInfo> attack;
};
static_assert(sizeof(AttackInfo) == 0x80 && offsetof(AttackInfo, reaction) == 0x48 && sizeof(HitPlace) == 0x50 && sizeof(Damage) == 0x24);

// The same for everything within a radius.
struct BlastDamage {
    float amount;
    uint8_t unknown_04[0xc];
    uint32_t kind;
    Ptr<Entity> attacker;
    uint32_t source, unknown_1c, unknown_20;
};
static_assert(sizeof(BlastDamage) == 0x24);

struct Destructible : Entity {
    uint8_t unknown_10[0xa0];
    Health health;                                 // b0
    uint8_t unknown_b4[0x10];
    uint32_t flags;                                // c4
    uint8_t unknown_c8[0x4bc - 0xc8];
    uint32_t whole_effect;
    bool destroyed() const { return flags >> 31; }
};
static_assert(offsetof(Destructible, health) == 0xb0 && offsetof(Destructible, whole_effect) == 0x4bc);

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
    uint32_t own_sound;
};
static_assert(offsetof(Button, usable) == 0xa0 && offsetof(SpawnManager, running) == 0x34 && offsetof(AnimatedObject, own_sound) == 0x3c);

struct Group : Entity {
    static constexpr Kind kind = Kind::Group;
    uint8_t unknown_10[0x1c];
    Ptr<Fighter> members[0x80];                    // 2c: with gaps
    uint8_t unknown_22c[0x430 - 0x22c];
    uint32_t living;                               // 430
    void reset() { port::virtual_call<void>(this, 38); }
};
static_assert(offsetof(Group, living) == 0x430);

Entity* find_entity(uint32_t name);                // nullptr when there is none
void* cast_entity(Entity*, Kind);                  // nullptr when it is something else
template <class T> T* as(Entity* e) { return static_cast<T*>(cast_entity(e, T::kind)); }
Fighter* fighter_with(Health*);                    // nullptr when it belongs to something else
void hurt_protected(Fighter*, float amount, uint32_t kind); // although nothing else can hurt him now
uint32_t find_animation(const char* name);
Relay* new_relay(const char* name, uint32_t function, uint32_t calls, uint32_t data, uint32_t enabled);
bool read_position(Entity*, Vector* to);           // three numbers, or none
// Complains when there is none or when it is something else, and returns it in any case.
Entity* require_entity(uint32_t name, Kind, uint32_t type = 0);
template <Kind K> Entity* require(uint32_t name, uint32_t type) { return require_entity(name, K, type); }
inline Destructible* require_target(uint32_t name) { return static_cast<Destructible*>(require_entity(name, Kind::Target)); }
Group* require_group(uint32_t name);               // complains when there is none
Director* new_free_director(const void* definition); // the same for scenes without parts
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
