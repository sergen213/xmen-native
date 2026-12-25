#pragma once
// How a hero meets the world: the physics (Havok) moves a capsule that is not a rigid body, and asks these functions on the way.
// Layouts of Havok 3; only what is used here.
#include "heroes/hero.h"

namespace xmn::heroes {
struct Collidable {
    uint8_t unknown_00[0x10];
    int32_t owner_offset;                          // from here to the body or phantom; 0: none
    uint8_t unknown_14[4];
    uint8_t kind, unknown_19[3];
    uint32_t filter;                               // 1c: lower half: layer
    enum Kind : uint8_t { Body = 1, Phantom = 2 };
    port::addr owner() { return owner_offset ? guest::to_guest(this) + owner_offset : 0; }
};
struct ContactPoint {
    Vector place, normal;                          // the distance is in normal.w
    uint8_t unknown_20[8];
    Ptr<Collidable> other;                         // 28
    uint8_t unknown_2c[4];
};
static_assert(sizeof(ContactPoint) == 0x30);
template <class T> struct PhysicsArray { Ptr<T> data; int32_t count; uint32_t room; };

// What the capsule may not go through while it moves.
struct Constraint {
    Vector plane, velocity;
    float friction, friction_at_rest, extra_up, extra_down;
    uint32_t priority;
    uint8_t unknown_34[0xc];
};
static_assert(sizeof(Constraint) == 0x40);
struct ConstraintInput {
    uint8_t unknown_00[0x48];
    Ptr<Constraint> constraints;
    int32_t count;                                 // 4c
};
struct PushInput {
    Vector place, normal;
    float impulse;                                 // 20
    uint8_t unknown_24[0xc];
    Ptr<uint8_t> body;                             // 30
};
struct PushOutput { Vector impulse, place; };

struct CapsuleSettings {
    Vector place, velocity;
    float unknown_20, unknown_24;
    uint8_t unknown_28[8];
    Vector up;                                     // 30
    uint8_t unknown_40[8];
    port::addr phantom;                            // 48
    float unknown_4c, radius;
    uint32_t most_planes;                          // 54
    uint8_t unknown_58[0x18];
};
struct Capsule {
    uint8_t unknown_00[0x10];
    Vector velocity;                               // 10
    uint8_t unknown_20[0x10];
    Ptr<uint8_t> phantom;
    uint8_t unknown_34[0x30];
    int32_t planes;                                // 64
    uint8_t unknown_68[0xc];
    PhysicsArray<ContactPoint> contacts;           // 74: what it touches now
    uint8_t unknown_80[0x40];
    Vector offset;                                 // c0: of its middle from the place of the hero
    uint8_t unknown_d0[0x2c];
    uint32_t unknown_fc;
};
static_assert(offsetof(CapsuleSettings, phantom) == 0x48 && offsetof(CapsuleSettings, most_planes) == 0x54 && offsetof(Capsule, planes) == 0x64 && offsetof(Capsule, offset) == 0xc0 && offsetof(Capsule, unknown_fc) == 0xfc);

// What the hero stands on, at +2c0 of the mover.
struct Support {
    uint32_t state;
    uint8_t unknown_04[0xc];
    Vector normal, velocity;
    static constexpr uint32_t kStands = 2;
};

void choose_constraints(Hero*, const PhysicsArray<ContactPoint>*, ConstraintInput*);
void choose_constraints_of_nightcrawler(Hero*, const PhysicsArray<ContactPoint>*, ConstraintInput*);
void touch(Hero*, const ContactPoint*);
void push(Hero*, const PushInput*, PushOutput*);
struct Overlap { uint32_t unknown_00; Ptr<Collidable> other; uint32_t ignored; };
void meet(Overlap*);
uint32_t is_solid(Collidable*);

uint32_t make_capsule(Hero*);
void end_capsule(Hero*);
void move_capsule(Hero*, void* world, const void* step);
void make_cloth(Hero*);
void create(Hero*);
void respawn_at(Hero*, uint32_t place, uint32_t reason);   // name; 0: where this attempt has begun
void respawn_near(Hero*, uint32_t reason);
uint32_t* make_attack_state(uint32_t* room, Hero* owner);
Director* play_scene_of_message(Hero*, const port::addr* arguments);
} // namespace xmn::heroes
