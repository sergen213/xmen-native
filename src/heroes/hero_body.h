#pragma once
// How a hero meets the world: the physics (Havok) moves a capsule that is not a rigid body, and asks these functions on the way.
#include "heroes/hero.h"

namespace xmn::heroes {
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
void meet(Overlap*);
uint32_t is_solid(Collidable*);
// The speed of the point of a rigid body at which a capsule touches it: its own, and what its turning adds.
void velocity_at(uint8_t* body, const ContactPoint*, Vector* to);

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
