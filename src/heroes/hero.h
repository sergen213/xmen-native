#pragma once
// The characters that the player controls: Wolverine, Nightcrawler and Iceman. What all three have in common.
#include "heroes/frame.h"
#include "heroes/objects.h"
#include <cstring>

namespace xmn::heroes {
enum class Who : uint32_t { Wolverine = 0, Nightcrawler = 2, Iceman = 7 };

// A counted object of the physics.
struct PhysicsObject {
    uint32_t table;
    uint16_t size, references;                     // size 0: not counted
    void release();
};

// Interprets the controls of a hero.
struct Commands {
    uint8_t unknown_00[9];
    uint8_t current;                               // number of the command that is running; 0: standing and walking
    uint8_t action;                                // what he does within the command
    uint8_t phase;                                 // part of the action
    static constexpr uint8_t kDying = 9;
    void cancel() { port::virtual_call<void>(this, 43); }
    void reset() { port::virtual_call<void>(this, 45, 0u, 0u, 0u, 0u, 0u, 0u, 0u); }
};

// Moves a hero against the world.
struct Mover {
    uint8_t unknown_000[0x298];
    uint32_t unknown_298, unknown_29c, unknown_2a0;
    uint8_t unknown_2a4[0x340 - 0x2a4];
    uint32_t state, previous_state;                // 340: walking, in the air and so on
    uint8_t unknown_348[8];
    Vector place, velocity;                        // 350
    uint8_t unknown_370[0x10];
    Matrix axes;                                   // 380: to the right, down, ahead
    uint8_t unknown_3c0[0x10];
    Vector unknown_3d0;
};
static_assert(offsetof(Mover, state) == 0x340 && offsetof(Mover, axes) == 0x380 && offsetof(Mover, unknown_3d0) == 0x3d0);

// What has hit him in this step, at +300 of the mover. The places are added and divided by the count.
struct Blow {
    uint8_t kind, count, unknown_02[0xe];
    Vector place, direction;                       // 10
    float amount;                                  // 30
    uint32_t attacker, reaction;
    uint32_t unknown_3c;
};
static_assert(sizeof(Blow) == 0x40);

// Whom one attack has already hit, so that it does not hit him twice.
struct HitList {
    static constexpr uint32_t kMost = 60;
    uint32_t victims[kMost];                       // addresses
    uint8_t count;
    uint8_t unknown_f1[3];
};
static_assert(sizeof(HitList) == 0xf4);

// The powers of a hero that a level can forbid, as bits.
enum class Power : uint32_t { Teleport = 0, RelocatingAttack = 2, Heal = 3, HealCooldown = 4, SentinelShoulder = 5 };

struct Hero : Entity {
    static constexpr Kind kind = Kind::Character;
    enum Flag : uint32_t { Unknown1 = 1, Unknown2 = 2, Moved = 0x10 }; // Moved: put somewhere since the last step
    uint8_t unknown_010[0x18];
    Health health;                            // 28
    uint8_t unknown_02c[0xc0 - 0x2c];
    Who who;                                       // c0
    uint32_t flags, animation_done;                // c4; the second one: bit 0
    Ptr<uint8_t> camera;                           // cc
    Ptr<Mover> mover;                              // d0
    Ptr<Commands> commands;                        // d4
    float health_now;                              // d8
    uint8_t unknown_0dc[0x4dc - 0xdc];
    Ptr<uint32_t> unknown_4dc;
    float blow_damage;                             // 4e0: of the blow that is running
    uint32_t blow_is_heavy;                        // 0 or 1
    uint8_t unknown_4e8[0x14];
    uint32_t unknown_4fc, unknown_500;             // both for AttackInfo
    uint8_t unknown_504[4];
    uint32_t throws, throw_behaviour;              // 508: 0, 1: forwards, 2: upwards
    uint8_t shakes_camera, unknown_511[3];
    uint32_t lying_victim;                         // 514
    float reach;
    uint32_t only_victim;                          // 51c: 0: everybody
    uint8_t unknown_520[8];
    uint32_t unknown_528, sphere_size, unknown_530;
    uint32_t unknown_534, unknown_538;
    uint8_t unknown_53c[4];
    struct Swing { Vector last; uint32_t valid; uint8_t unknown_14[0xc]; } swings[7]; // 540: of each limb
    HitList hits[7];                               // 620
    uint32_t unknown_ccc, unknown_cd0, unknown_cd4;
    uint32_t unknown_cd8[6], unknown_count;        // cd8: addresses
    Ptr<uint8_t> body, unknown_cf8;                // cf4: rigid body of the physics
    uint32_t unknown_cfc;
    uint8_t unknown_d00[0x20];
    Matrix remembered_axes;                        // d20
    uint8_t unknown_d60[4];
    Ptr<uint8_t> transitions;                      // d64: how long one animation blends into another
    uint8_t unknown_d68[4];
    Ptr<uint8_t> cloth;                            // d6c: array
    Ptr<uint8_t> phantom;                          // d70: finds enemies near him
    uint32_t invincible;                           // d74: his health does not fall
    uint8_t unknown_d78[0xd84 - 0xd78];
    uint32_t start_place;                          // where a new attempt begins; name
    uint32_t unknown_d88;
    uint32_t allowed;                              // d8c: bits of Power
    uint32_t used;                                 // d90: bits of Power since the mission has cleared them

    // ---- powers, points
    bool is_allowed(Power);
    void allow(Power, bool);
    bool has_used(Power);
    void set_used(Power, bool);
    uint8_t scoring_class_of(uint32_t name);       // of an enemy; 0: none
    uint32_t points_of_class(uint8_t scoring_class);
    uint32_t points_of(uint32_t name);
    uint8_t scoring_class_of_entity(Entity*);
    uint8_t rank_of(float score);                  // 0 to 8
    x87 difficulty_factor(uint32_t difficulty);

    // ---- health
    void set_health(float value) { port::virtual_call<void>(this, 52, value); }
    void set_maximum_health(float value) { port::virtual_call<void>(this, 95, value); }
    void change_health(float value);               // slot 52
    void add_health(float), take_health(float);
    void show_length_of_health_bar();
    bool healthy();                                // has all of its health
    uint32_t rise_again();                         // when he is dead

    // ---- place
    x87 mass();
    uint32_t set_mover_place(const Vector*), set_mover_axes(const Matrix*), set_mover_quaternion(const Quaternion*);
    void put(const Vector*), turn(const Matrix*), turn(const Quaternion*);
    void respawn(const Vector*, const Matrix*, uint32_t reason);
    void respawn_with(const Vector*, const Quaternion*, uint32_t reason);
    // Parts of what each of the three does in every step. The offsets say where the original has a local variable.
    void obey(const Frame&, float seconds);        // the controls; then animation and way
    void look(const Frame&, uint32_t matrix, float seconds);
    void move(const Frame&, uint32_t step, float seconds); // through the world, then the parts that hang on him
    void look_at(Entity*, uint32_t level);         // level: without looking up or down
    void read_front(Vector* to);
    void move_phantom();
    void remember_axes(const Matrix*);

    // ---- animation, attacks
    void between_hands(Vector* to);
    uint32_t play_animation(const uint32_t* animation, float blend, uint32_t mode, uint32_t unknown_4, uint32_t unknown_5, uint32_t layer, float skip);
    uint32_t advance_animation(float seconds);
    void unknown_67();
    void read_bones();
    void forget_hits();
    uint32_t was_hit(uint32_t list, uint32_t victim);
    void add_hit(uint32_t list, uint32_t victim);
    void forget_unknown_534();
    void remove_unknown_cd8(uint32_t);
    void set_unknown_2(uint32_t);
    void reset_attacks();
    uint32_t receive_message(uint32_t message, const port::addr* arguments);
    void cancel_commands();
    void restart_steps(bool alive);                // their sounds
    void refresh_animation(float seconds);
    bool supported();                              // stands on or hangs at something
    void make_commands();
    uint32_t costume();                            // address of its name
    x87 cooldown();                                // Nightcrawler: milliseconds until he can disappear again
    bool teleporting();                            // Nightcrawler
};
static_assert(offsetof(Hero, health) == 0x28 && offsetof(Hero, who) == 0xc0 && offsetof(Hero, unknown_534) == 0x534 && offsetof(Hero, hits) == 0x620);
static_assert(offsetof(Hero, unknown_ccc) == 0xccc && offsetof(Hero, body) == 0xcf4 && offsetof(Hero, remembered_axes) == 0xd20 && offsetof(Hero, used) == 0xd90);

// A zeroed object on the stack of the game, for code that loads it with movaps.
template <class T> class StackObject {
    struct Room { uint8_t bytes[sizeof(T) + 32]; };
    port::Temporary<Room> room_;
    T* at_ = guest::ptr<T>((guest::to_guest(&*room_) + 31) & ~31u);
public:
    StackObject() { std::memset(static_cast<void*>(at_), 0, sizeof(T)); }
    T* operator->() const { return at_; }
    T& operator*() const { return *at_; }
    T* get() const { return at_; }
};

void stop_animation(Hero*);
Hero* the_hero();
void* cast_character(Hero*, Kind);
uint32_t index_of(Who);                            // Wolverine, Nightcrawler, Iceman
uint8_t profile_index_of(Who);                     // Wolverine, Iceman, Nightcrawler
uint8_t upgrade_of(Who, uint32_t);                 // bought by the player

// Two events of an animation for each fist and foot, of six in all: it goes out, it is back.
uint32_t is_start_event(uint32_t number);
uint32_t limb_of_event(uint32_t number);           // 9999: none
void set_bit(uint32_t* bits, uint32_t i);
uint32_t take_lowest_bit(uint32_t* bits);          // its number; 9999: none was set
void remember_direction(Hero*, const Vector*);     // in which he strikes; ahead when it has no length

// Places on the body of a character.
void read_bone_place(Entity*, uint32_t bone, Vector* to);
void read_bone_matrix(Entity*, uint32_t bone, Matrix* to);

// The part of a hero that takes damage, at +28.
x87 current_health(Health*, uint32_t);
uint32_t is_dead(Health*);
} // namespace xmn::heroes
