#pragma once
// What several cameras need to compute.
#include "world/pads.h"
#include "heroes/camera.h"
#include "heroes/commands.h"
#include "heroes/geometry.h"
#include "heroes/original_cameras.h"

namespace xmn::heroes::camera_tools {
using namespace geometry;
inline const float kZero = 0, kOne = 1, kNothing = 9.99999975e-06f, kMinus = -1, kPerDegree = 182.044449f, kPerRadian = 10430.3779f, kDegrees = 0.00549316406f, kPerUnit = 9.58738019e-05f;
inline constexpr Matrix kStraight{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
inline constexpr uint32_t kLockButton = 0x22, kOtherLockButton = 0x23;
inline int32_t whole(x87 v) { return int32_t(float(v)); }
inline bool is_none(float v) { return zge::absolute(v) < kNothing; }
inline x87 square(const Vector& v) { return x87(v.z) * v.z + x87(v.y) * v.y + x87(v.x) * v.x; }
inline float level_length(const Vector& v) { return float(zge::square_root(x87(v.z) * v.z + x87(v.x) * v.x)); }
inline float degrees_of(int32_t steps) { return float(x87(int32_t(int16_t(steps))) * kDegrees); }
inline float degrees_of_cosine(x87 cosine) { // it may be a little outside of -1 to 1
    return degrees_of(int32_t(original::angle_of_cosine(cosine < kOne ? cosine > kMinus ? float(cosine) : -1.f : 1.f)));
}
inline bool is_held(Commands& c, uint32_t button) { return xmn::world::is_held(c.mask_of(button), c.pad); }
inline Targetable* chosen_target(Hero* h) { return port::virtual_call<Targetable*>(h, 49); }
// Places the sphere's phantom in the world.
PhysicsObject* make_sphere_phantom(float radius);
void end_phantom(Ptr<PhysicsObject>*);
} // namespace xmn::heroes::camera_tools
