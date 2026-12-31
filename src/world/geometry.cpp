#include "zge/library_math.h"
#include "world/geometry.h"
#include "core/c_library.h"

namespace xmn::world {
// Without a length the engine makes a direction out of (1, 1, 1).
x87 normalize(Vec& v, x87 length) {
    if (length <= 0) {
        Local<Vec> to, ones;
        *ones = {1, 1, 1, 1};
        length = xmn::zge::normalize(reinterpret_cast<zge::Vector*>(&*to), reinterpret_cast<const zge::Vector*>(&*ones));
        v.x = to->x, v.y = to->y, v.z = to->z;
        return length;
    }
    const x87 factor = 1 / length;
    v.x = v.x * factor, v.y = v.y * factor, v.z = v.z * factor;
    return length;
}
namespace {
Vec cross(const Vec& a, const Vec& b) {
    return {float(x87(a.y) * b.z - x87(b.y) * a.z), float(x87(a.z) * b.x - x87(b.z) * a.x), float(x87(a.x) * b.y - x87(b.x) * a.y), 0};
}
}
x87 normalize(Vec& v) { return normalize(v, root(squared_zyx(v.x, v.y, v.z))); }

void across(Vec* to, const Vec* n, const Vec* v) {
    const x87 along = n->x * x87(v->x) + v->z * x87(n->z) + v->y * x87(n->y);
    const float up = along * n->y, ahead = along * n->z;
    to->x = v->x - along * n->x;
    to->y = v->y - x87(up);
    to->z = v->z - x87(ahead);
}
void basis_along(Matrix* to, const Vec* direction) {
    Vec forward = *direction;
    normalize(forward, root(squared_xyz(forward.x, forward.y, forward.z)));
    to->forward.x = forward.x, to->forward.y = forward.y, to->forward.z = forward.z;
    static const float one = 1;
    Vec up{0, 1, 0, 0};
    const float slope = forward.y * x87(up.y) + forward.x * x87(up.x) + up.z * x87(forward.z);
    if (near_zero(float(absolute(slope) - one))) up = {1, 0, 0, 0}; // looks straight up or down
    Vec right = cross(up, forward);
    normalize(right, root(squared_xyz(right.x, right.y, right.z)));
    to->right = right;
    to->up = cross(forward, right);
}
void euler_angles(float* yaw, float* pitch, float* roll, Matrix* m) {
    float& up = m->forward.y;
    if (up > 1) up = 1;
    if (up < -1) up = -1;
    const x87 angle = -(angle_steps(c_library::arc_sine(up) * kStepsPerRadian) * x87(kDegreesPerStep));
    *pitch = angle;
    if (angle > 88) {                                      // straight up or down: no roll
        *roll = 0, *pitch = 90;
        *yaw = degrees_between(m->right.z, m->right.x);
    } else if (angle < -88) {
        *roll = 0, *pitch = -90;
        *yaw = -degrees_between(m->right.z, m->right.x);
    } else {
        *roll = degrees_between(m->right.y, m->up.y);
        *yaw = degrees_between(m->forward.x, m->forward.z);
    }
}
void set_axes(Matrix* to, const Vec& q) {
    const x87 x2 = x87(q.x) + q.x, y2 = x87(q.y) + q.y;
    const float z2 = x87(q.z) + q.z;
    const float xx = q.x * x2, xy = q.x * y2, xz = q.x * x87(z2), yy = q.y * y2, yz = q.y * x87(z2), zz = q.z * x87(z2), wx = q.w * x2;
    const x87 wy = q.w * y2, wz = q.w * x87(z2);
    to->right.x = 1 - (x87(zz) + yy); to->right.y = xy + wz; to->right.z = xz - wy;
    to->up.x = xy - wz; to->up.y = 1 - (x87(zz) + xx); to->up.z = x87(wx) + yz;
    to->forward.x = wy + xz; to->forward.y = x87(yz) - wx; to->forward.z = 1 - (x87(yy) + xx);
}
void axes_of(Matrix* to, const Vec& q) {
    const x87 x2 = q.x + x87(q.x), y2 = q.y + x87(q.y), z2_exact = q.z + x87(q.z);
    const float z2 = z2_exact;
    const float xx = x2 * q.x, xy = y2 * q.x, xz = z2 * x87(q.x), yy = y2 * q.y, yz = z2 * x87(q.y), zz = z2 * x87(q.z), xw = x2 * q.w;
    const x87 yw = y2 * q.w, zw = z2 * x87(q.w);
    to->right.x = 1 - (zz + x87(yy));
    to->right.y = xy + zw;
    to->right.z = xz - yw;
    to->up.x = xy - zw;
    to->up.y = 1 - (zz + x87(xx));
    to->up.z = xw + x87(yz);
    to->forward.x = yw + xz;
    to->forward.y = yz - x87(xw);
    to->forward.z = 1 - (yy + x87(xx));
}
} // namespace xmn::world
