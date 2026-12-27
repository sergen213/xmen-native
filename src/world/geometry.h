#pragma once
// Directions and rotations as the game code computes them. The order of every operation decides about the last bit.
#include "world/original.h"

namespace xmn::world {
// "Nowhere", the place (0, 0, 0), stands for a missing place or direction.
inline bool is_nowhere(const Vec& v) {
    const Vec& none = original::nowhere();
    return near_zero(float(v.x - x87(none.x))) && near_zero(float(v.y - x87(none.y))) && near_zero(float(v.z - x87(none.z)));
}
inline float length_xyz(const Vec& v) { return root(squared_xyz(v.x, v.y, v.z)); }
inline float length_zyx(const Vec& v) { return root(squared_zyx(v.x, v.y, v.z)); }
inline Vec difference(const Vec& a, const Vec& b) { return {float(a.x - x87(b.x)), float(a.y - x87(b.y)), float(a.z - x87(b.z)), 0}; }
inline Vec sum(const Vec& a, const Vec& b) { return {float(a.x + x87(b.x)), float(a.y + x87(b.y)), float(a.z + x87(b.z)), 0}; }
inline Vec scaled(const Vec& v, x87 by) { return {float(v.x * by), float(v.y * by), float(v.z * by), 0}; }
inline x87 degrees_between(float across, float ahead) { return angle_steps(zge::arc_tangent(across, ahead) * kStepsPerRadian) * x87(kDegreesPerStep); }

x87 normalize(Vec&);                                       // returns the length it had
x87 normalize(Vec&, x87 length);                           // the length depends on the order of the sum
void across(Vec* to, const Vec* normal, const Vec*);       // the part of a vector across a normal; leaves w
void basis_along(Matrix* to, const Vec* forward);          // upright rotation that looks along a direction; leaves the position and forward.w
void euler_angles(float* yaw, float* pitch, float* roll, Matrix*); // in degrees; clamps forward.y
void set_axes(Matrix* to, const Vec& rotation);            // the three axes; leaves position and fourth words
void axes_of(Matrix* to, const Vec& quaternion);           // like zge::matrix_of(), but the products are rounded and the sums are not. Leaves position and fourth words
constexpr Vec kDown{0, -1, 0, 0};
} // namespace xmn::world
