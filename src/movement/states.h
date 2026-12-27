#pragma once
// What a character does at the moment: it stands, jumps, falls. The states themselves belong to the game; here is what holds them. Also what
// moves a body to a place.
#include "movement/world.h"

namespace xmn::movement {
struct CharacterInput;                             // of one step; layout in src/world
struct Context;
struct State : Counted {
    void enter(Context* c, uint32_t before, const CharacterInput* in, Vector* speed) { port::virtual_call<void>(this, 3, c, before, in, speed); }
    void leave(Context* c, uint32_t next, const CharacterInput* in, Vector* speed) { port::virtual_call<void>(this, 4, c, next, in, speed); }
    void update(Context* c, const CharacterInput* in, Vector* speed) { port::virtual_call<void>(this, 5, c, in, speed); }
};
struct JumpingState : State {
    float height;
    JumpingState* construct();
};
struct InAirState : State {
    float gain, most_acceleration;                 // 08: how fast he takes the wanted speed
    InAirState* construct();
};
struct OnGroundState : State {
    float gain, most_acceleration;
    uint8_t follows_ground, unknown_11, unknown_12;
    OnGroundState* construct();
};
struct States : Counted {
    static constexpr uint32_t kMost = 11;
    Ptr<State> all[kMost];                         // 08
    States* construct();
    void destruct();
    States* destroy(uint32_t with_memory);
    void set(State*, uint32_t which);
    State* get(uint32_t which) const { return all[which].get(); }
};
static_assert(sizeof(States) == 0x34);
struct Context : Counted {
    Ptr<States> states;                            // 08
    uint32_t state;
    Context* construct(States*, uint32_t first);
    Context* destroy(uint32_t with_memory);
    void change(uint32_t to, const CharacterInput*, Vector* speed);
    void update(const CharacterInput*, Vector* speed);
};
void set_number(void* object, float);              // at 0c: the most acceleration of a state; other classes share it

struct MassOfShape {
    float volume, mass;
    uint32_t unknown_08[2];
    Vector centre, inertia[3];                     // 10
};
uint32_t mass_of_sphere(float radius, float mass, MassOfShape*); // 1: there is none
// Gives a body the speed that brings it to a place within one step.
void pull_body(const Vector* place, const Quaternion* turn, float per_second, Body*);
} // namespace xmn::movement
