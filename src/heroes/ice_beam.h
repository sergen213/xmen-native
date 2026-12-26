#pragma once
// Iceman's ice beam: its picture, what it hits, and the ice that it leaves on walls.
#include "heroes/physics_original.h"

namespace xmn::heroes {
struct Iceman;
struct SceneInstance;
struct SoundGroup;
struct IceBeam {
    static constexpr uint32_t kHits = 5;
    uint32_t table;
    uint8_t unknown_04[0xc];
    Ptr<Iceman> hero;                              // 10
    Ptr<uint8_t> picture, target_picture;          // the beam, and its end
    float range;                                   // 1c: grows after the start
    Ptr<PhysicsObject> sphere, phantom;            // 20
    Ptr<SceneInstance> hits[kHits];                // 28: ice where it hits something; the first one: at the end of the beam
    uint32_t hit_shown[kHits];                     // 3c
    float since_ice;                               // 50: seconds since it has left ice on a wall
    uint8_t unknown_54[0xc];
    Vector last_ice;                               // 60
    uint32_t victims;                              // 70: in this step

    IceBeam* construct_for(Iceman*);
    void destroy();
    uint32_t is_on();
    void show(uint32_t on);
    void update(float seconds);
    void show_hit(uint32_t which, const Vector* place); // nullptr: ends
    void leave_ice(const Vector* place, const Vector* unknown_1, const Vector* direction);
    uint32_t is_way_free(const Vector* from, const Vector* to, Entity* target);
};
static_assert(offsetof(IceBeam, sphere) == 0x20 && offsetof(IceBeam, hit_shown) == 0x3c && offsetof(IceBeam, last_ice) == 0x60 && offsetof(IceBeam, victims) == 0x70);

// Two of Havok's collectors and phantoms with rules of the game.
struct BeamContact {                               // what Havok has found
    Vector place, normal;                          // the distance is in normal.w
    Ptr<Collidable> one, other;                    // 20
};
void add_beam_contact(Contacts*, const BeamContact*); // one for each pair of bodies: the nearest
void meet_beam(PhysicsObject* phantom, Collidable*);  // only what can be hurt
PhysicsObject* destroy_beam_phantom(PhysicsObject*, uint32_t frees);
void switch_beam_sound(uint8_t* state, SoundGroup*, uint32_t on, const Vector* place, const Vector* velocity, const Vector* end);
} // namespace xmn::heroes
