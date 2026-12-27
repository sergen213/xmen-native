#pragma once
#include "physics/physics.h"
#include "runtime/guest.h"
#include <functional>

namespace xmn::havok {
// Each asks Havok the same question again, with a collector that keeps everything, and counts how far Jolt's answers are off.
void compare_ray(guest::addr world, guest::addr ray, physics::Vec3 from, physics::Vec3 to, const std::vector<physics::Hit>& jolt);
using AskHavok = std::function<void(guest::addr hits, guest::addr start)>; // the very function that the game called: they do not ask the same things
void compare_cast(const AskHavok& ask, guest::addr asker, guest::addr cast, physics::Vec3 from, physics::Vec3 to, const std::vector<physics::Hit>& jolt,
    const std::vector<physics::Near>* start);
void compare_support(const AskHavok& ask, guest::addr asker, float within, const std::vector<physics::Near>& jolt); // what a character touches where it is
void compare_contacts(const AskHavok& ask, guest::addr asker, float within, const std::vector<physics::Near>& jolt); // the same for a shape of the game
void compare_touched(const std::function<void(guest::addr pairs)>& ask, guest::addr asker, const std::vector<physics::Near>& jolt); // only who
// One step of the world: take before Havok makes it, compare afterwards.
void take_step(guest::addr world);
void finish_step(guest::addr world, float seconds, bool keep); // keep: the bodies go where Jolt puts them, not where Havok did
void report_comparison();
} // namespace xmn::havok
