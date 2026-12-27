#pragma once
// Vectors in x87 numbers. All of these leave the fourth number alone.
#include "port/port.h"
#include "zge/math.h"

namespace xmn::heroes::geometry {
using zge::Vector, zge::x87;
inline void put(Vector* to, const Vector& v) {
    to->x = v.x;
    to->y = v.y;
    to->z = v.z;
}
inline Vector cross(const Vector& a, const Vector& b) {
    return {float(x87(a.y) * b.z - x87(a.z) * b.y), float(x87(a.z) * b.x - x87(a.x) * b.z), float(x87(a.x) * b.y - x87(a.y) * b.x), 0};
}
inline Vector between(const Vector& from, const Vector& to) { return {float(x87(to.x) - from.x), float(x87(to.y) - from.y), float(x87(to.z) - from.z), 0}; }
inline void scale(Vector* v, x87 by) { put(v, {float(by * v->x), float(by * v->y), float(by * v->z), 0}); }
// A zero vector becomes the direction (1, 1, 1). The order of the sum decides about the last digits.
inline void make_unit(Vector* v, x87 square) {
    static const float kOne = 1;
    const x87 length = zge::square_root(square);
    if (length > 0) return scale(v, kOne / length);
    const port::Temporary<Vector> diagonal, result;
    *diagonal = {1, 1, 1, 1};
    zge::normalize(&*result, &*diagonal);
    *v = *result;
}
inline void make_unit(Vector* v) { make_unit(v, x87(v->z) * v->z + x87(v->y) * v->y + x87(v->x) * v->x); }
} // namespace xmn::heroes::geometry
