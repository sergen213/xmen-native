#pragma once
// What moves the capsule of an enemy: states of Havok's "character context", which asks them for a velocity.
#include "world/physics_original.h"

namespace xmn::world {
struct CharacterState {
    enum Kind : uint32_t { OnGround, Jumping, InAir, Climbing };
    addr table;
    uint16_t bytes, references;
    uint32_t unknown_08;
    float speed;
    uint8_t holds_ground, unknown_11[3];                   // INFERENCE: goes down slopes without falling
    float time_to_fall;                                    // still on the ground for so long

    static CharacterState* destroy(CharacterState*, uint32_t with_memory);
    static CharacterState* construct_in_air(CharacterState*);
    static CharacterState* construct_on_ground(CharacterState*);
    static void move_in_air(CharacterState*, void* context, const original::CharacterInput*, Vec* velocity);
    static void move_on_ground(CharacterState*, void* context, const original::CharacterInput*, Vec* velocity);
};
static_assert(offsetof(CharacterState, time_to_fall) == 0x14);
} // namespace xmn::world
