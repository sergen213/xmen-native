#pragma once
// Bolts of electricity of the level, and what starts, moves and ends the effects of a mission.
#include "heroes/objects.h"

namespace xmn::heroes {
void start_electricity(), end_electricity(), update_electricity(float seconds);
uint32_t draw_electricity();
void start_effects_of_game(), start_effects(), end_effects(), update_effects(float seconds);
} // namespace xmn::heroes
