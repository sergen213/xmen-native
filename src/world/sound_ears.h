#pragma once
// Where the players hear from: position, speed and axes of up to four ears go to the library with every step.
#include "world/sound_program.h"

namespace xmn::world {
uint8_t update_ears(Ears*, float steps_per_second, uint8_t may_jump); // true: he was moved, and will hear from the new place later
void update_all_ears(float dt);                            // while a level runs. All sounds fade out, the ears jump, and they fade in again
Ears* nearest_ears(const Vec* place, float* distance);
} // namespace xmn::world
