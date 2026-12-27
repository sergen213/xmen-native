#pragma once
#include "physics/physics.h"
#include "runtime/guest.h"

namespace xmn::havok {
// Each asks Havok the same question again, with a collector that keeps everything, and counts how far Jolt's answers are off.
void compare_ray(guest::addr world, guest::addr ray, physics::Vec3 from, physics::Vec3 to, const std::vector<physics::Hit>& jolt);
void compare_cast(guest::addr world, guest::addr asker, guest::addr cast, physics::Vec3 from, physics::Vec3 to, const std::vector<physics::Hit>& jolt,
    const std::vector<physics::Near>* start);
// One step of the world: take before Havok makes it, compare afterwards.
void take_step(guest::addr world);
void finish_step(guest::addr world, float seconds, bool keep); // keep: the bodies go where Jolt puts them, not where Havok did
void report_comparison();
} // namespace xmn::havok
