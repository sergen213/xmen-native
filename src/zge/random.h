#pragma once
// The one random number generator of the game. Every use moves it on, so the order of the calls is part of the course of a mission.
#include <cstdint>

namespace xmn::zge {
void set_random_state(uint32_t);
uint32_t random_state();
uint32_t next_random();                                 // the new state, all 32 bits
float random_part();                                    // from 0 to 1, both included
float random_part(uint32_t* state);                     // the same with numbers of its own
constexpr uint32_t random_after(uint32_t state) {
    const uint32_t mixed = ((state << 4 | state >> 28) + (state << 16 | state >> 16)) ^ 0x87654321;
    return mixed << 16 | mixed >> 16;
}
} // namespace xmn::zge
