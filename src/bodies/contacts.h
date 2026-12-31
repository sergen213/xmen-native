#pragma once
// The touches of Jolt's step as the events that the game's listeners are told: for our step (own.h) and for the comparison of the step beside
// Havok's (step_compare.h).
#include "bodies/own.h"

namespace xmn::bodies::own {
// From now on the touches of this world are added to `to`; owners: the body in the program of each of Jolt's (others are left out).
void collect_touches(physics::World&, const std::unordered_map<physics::BodyId, addr>& owners, std::vector<Event>& to);
} // namespace xmn::bodies::own
