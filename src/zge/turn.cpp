// Turns between directions, and between turns.
#include "zge/math.h"
#include "zge/original.h"
#include "core/c_library.h"
#include <cmath>

namespace xmn::zge {
namespace {
const float kUnits = 10430.3779296875f, kRadians = 9.58738019107841e-05f; // of one radian, of one angle unit
const float kSmall = 1e-5f, kOne = 1, kNothing = 0;
bool is_number(const Quaternion& q) { return q.x == q.x && q.y == q.y && q.z == q.z && q.w == q.w; }
void put(Quaternion* to, float x, float y, float z, float w) { *to = {x, y, z, w}; }
float length_of(float squares) { return float(square_root(x87(__builtin_fabsf(squares)))); }
x87 length_of(const Vector& v) { return square_root(x87(v.z) * v.z + x87(v.y) * v.y + x87(v.x) * v.x); }
float sine_of(float units) { // the angle is cut to 16 bits
    return float(int16_t(int32_t(units))) * kRadians;
}
}

int32_t angle_of_cosine(float c) {
    if (c >= 1) c = 1;
    else if (-1 >= c) c = -1;
    return int32_t(float(c_library::arc_cosine(c) * x87(kUnits)));
}
Quaternion* invert(Quaternion* to, const Quaternion* q) {
    to->x = 0 - q->x;
    to->y = 0 - q->y;
    to->z = 0 - q->z;
    const float w = q->w;
    const float scale = 1 / length_of(to->x * to->x + to->y * to->y + to->z * to->z + w * w);
    put(to, to->x * scale, to->y * scale, to->z * scale, w * scale);
    return to;
}
void turn_part(Quaternion* to, const Quaternion* a, const Quaternion* b, float part) {
    float along = a->x * b->x + a->z * b->z + a->y * b->y + b->w * a->w;
    const bool other_way = 0 > along;                   // the shorter one of both ways
    if (other_way) along = 0 - along;
    const float angle = float(int16_t(angle_of_cosine(along)));
    const float sine_all = float(sine(x87(sine_of(angle))));
    float first, second;
    if (x87(kSmall) > absolute(x87(sine_all))) {
        first = 1 - part;
        second = part;
    } else {
        const float scale = float(x87(kOne) / sine_all), done = angle * part;
        first = float(sine(x87(sine_of(angle - done))) * scale);
        second = float(sine(x87(sine_of(done))) * scale);
    }
    if (other_way) second = 0 - second;
    to->x = a->x * first + b->x * second;
    to->y = a->y * first + b->y * second;
    to->z = a->z * first + b->z * second;
    to->w = b->w * second + a->w * first;
    const float scale = 1 / length_of(to->w * to->w + to->x * to->x + to->y * to->y + to->z * to->z);
    put(to, to->x * scale, to->y * scale, to->z * scale, to->w * scale);
}
Quaternion* turn_between(Quaternion* to, const Vector* from, const Vector* towards) {
    const Vector f = *from, t = *towards;
    const float along = f.x * t.x + t.z * f.z + t.y * f.y;
    if (along >= 1) {
        *to = {0, 0, 0, 1};
        return to;
    }
    if (-0.99999f >= along) {                           // half a turn, around any axis across
        const float x = __builtin_fabsf(f.y) > __builtin_fabsf(f.x) ? 1.0f : 0.0f, y = x != 0 ? 0.0f : 1.0f;
        Vector axis = {f.y * 0.0f - y * f.z, x * f.z - f.x * 0.0f, f.x * y - x * f.y, 0};
        const x87 length = length_of(axis);
        if (x87(kNothing) >= length) {
            const Vector any = {1, 1, 1, 1};
            normalize(&axis, &any);
        } else {
            const float scale = 1 / float(length);
            axis = {axis.x * scale, axis.y * scale, axis.z * scale, 0};
        }
        put(to, axis.x, axis.y, axis.z, 0);
    } else {
        const Vector axis = {t.z * f.y - t.y * f.z, t.x * f.z - t.z * f.x, t.y * f.x - t.x * f.y, 0};
        const x87 length = length_of(axis);
        if (x87(kSmall) > length) {
            *to = {0, 0, 0, 1};
            return to;
        }
        const float half = along * 0.5f;
        const float scale = float(square_root(x87(__builtin_fabsf(0.5f - half))) / length);
        put(to, axis.x * scale, axis.y * scale, axis.z * scale, length_of(half + 0.5f));
    }
    if (!is_number(*to)) *to = {0, 0, 0, 1};
    return to;
}
Quaternion* turn_towards(Quaternion* to, const Vector* direction, const Vector* up_wanted) {
    auto* const first = guest::ptr<Quaternion>(original::kFirstTurn);
    auto* const up = guest::ptr<Vector>(original::kTurnRoom);
    turn_between(first, guest::ptr<Vector>(original::kZAxis), direction);
    rotate(up, *first, *guest::ptr<Vector>(original::kYAxis));
    return turn_between(to, up, up_wanted);
}
} // namespace xmn::zge
