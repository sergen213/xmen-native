#pragma once
// Only for the sources of this module.
#include "physics/physics.h"

#include <Jolt/Jolt.h>

#include <Jolt/Physics/Collision/Shape/Shape.h>

namespace xmn::physics {
class Shape { public: JPH::ShapeRefC jolt; };

void start_jolt();                                         // once for the process
uint32_t part_of(const JPH::Shape&, JPH::SubShapeID);      // the triangle, else the place in the innermost together()
inline JPH::Vec3 to_jolt(Vec3 v) { return {v.x, v.y, v.z}; }
inline JPH::Quat to_jolt(Quat q) { return JPH::Quat(q.x, q.y, q.z, q.w).Normalized(); }
inline Vec3 from_jolt(JPH::Vec3Arg v) { return {v.GetX(), v.GetY(), v.GetZ()}; }
inline Quat from_jolt(JPH::QuatArg q) { return {q.GetX(), q.GetY(), q.GetZ(), q.GetW()}; }
} // namespace xmn::physics
