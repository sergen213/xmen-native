#pragma once
// Moves a hero as the bone "Root" of his animation moves: attacks step forwards, blows turn him round.
#include "world/movement.h"

namespace xmn::world {
struct RootMotion {
    uint32_t turns, places;                                // tracks of the animation; 0: none
    uint32_t unknown_08, turn_is_there, place_is_there;    // whether the last sample found something
    uint32_t unknown_14[3];
    Vec place, turn;                                       // of the bone at the last step; turn: a quaternion
    Ptr<Vec> velocity, place_of_hero;                      // of his Movement
    uint32_t unknown_48[2];
    Vec first_place;
    Ptr<Matrix> axes;
    uint32_t unknown_64[3];
    Vec way;                                               // since the last step
    float start, time;                                     // of the animation
    uint32_t in_real_time;                                 // else slow motion counts

    static void begin(MovingHero*, addr animation, RootMotion*);
    static void step(addr model, uint32_t, uint32_t run, float time, RootMotion*); // called by the player of the animation
};
static_assert(sizeof(RootMotion) == 0x8c && offsetof(RootMotion, turn) == 0x30 && offsetof(RootMotion, axes) == 0x60 && offsetof(RootMotion, way) == 0x70 && offsetof(RootMotion, start) == 0x80);
// The two nearest places of two pieces of line; on_cd may be 0. False: they are parallel.
bool nearest_of_two(const Vec* a, const Vec* b, const Vec* c, const Vec* d, Vec* on_ab, Vec* on_cd, float* s, float* t);
enum class Side : uint32_t { Here, Front, Behind, Left, Right }; // INFERENCE: which is which
uint32_t side_of(const Vec* from, const Matrix* axes, const Vec* place, float most_ahead); // a Side
} // namespace xmn::world
