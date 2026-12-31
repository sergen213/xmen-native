#include <cmath>
#include "zge/math.h"
#include "port/port.h"
#include "zge/original.h"
#include "zge/random.h"

namespace xmn::zge {
x87 power(x87 base, x87 exponent) { return std::pow(double(base), double(exponent)); }
x87 power_of(float base, float exponent) { return power(x87(base), x87(exponent)); }
namespace {
const float kUnits = 10430.3779296875f;                   // of one radian
const float kSmall = 1e-5f, kOne = 1, kMinusOne = -1, kZero = 0;

// The rows change in place. a, b: the two numbers of a row that are turned; both signs as the original writes them.
template <float Vector::*A, float Vector::*B, int kRows> void turn_rows(Matrix* to, const Matrix* from, int16_t angle, bool first_adds) {
    if (from != to) *to = *from;
    const auto [s, c] = turn(angle);
    for (int i = 0; i < kRows; ++i) {
        float &a = to->row[i].*A, &b = to->row[i].*B;
        const float old = a;
        if (first_adds) { a = b * s + old * c; b = b * c - old * s; }
        else { a = old * c - b * s; b = b * c + old * s; }
    }
}
Vector cross(const Vector& a, const Vector& b) { return {a.y * b.z - b.y * a.z, b.x * a.z - b.z * a.x, b.y * a.x - b.x * a.y, 0}; }
} // namespace

int64_t whole_towards_zero(x87 v) { return _mm_cvttss_si32(_mm_set_ss(float(v))); }
x87 float_absolute(float v) { return absolute(v); }
x87 float_sine(float v) { return sine(v); }
x87 float_cosine(float v) { return cosine(v); }

Turn turn(int16_t angle) {
    const float radians = float(x87(angle) * kRadiansPerUnit);
    const float c = float(cosine(radians)), s = float(sine(radians));
    return {s, c};
}
float normalize(Vector* to, const Vector* from) {
    const x87 x = from->x, y = from->y, z = from->z;
    const float length = float(square_root(x * x + y * y + z * z));
    if (length <= 0) {                                    // the original tests the unrounded length; no square of a float gets between
        const Vector ones{1, 1, 1, 1};
        return normalize(to, &ones);
    }
    const float factor = 1.0f / length;
    to->x = from->x * factor;
    to->y = from->y * factor;
    to->z = from->z * factor;
    return length;
}
void absolute(Vector* to, const Vector* from) {
    to->x = __builtin_fabsf(from->x);
    to->y = __builtin_fabsf(from->y);
    to->z = __builtin_fabsf(from->z);
}
void add_scaled(Vector* to, const Vector* from, const Vector* step, float factor) {
    to->x = step->x * factor + from->x;
    to->y = step->y * factor + from->y;
    to->z = step->z * factor + from->z;
}
void rotate_x(Vector* to, const Vector* from, int16_t angle) {
    const float y = from->y, z = from->z;
    const auto [s, c] = turn(angle);
    to->x = from->x;
    to->y = c * y - s * z;
    to->z = c * z + s * y;
}
void rotate_y(Vector* to, const Vector* from, int16_t angle) {
    const float x = from->x, z = from->z;
    const auto [s, c] = turn(angle);
    to->x = s * z + c * x;
    to->y = from->y;
    to->z = 0.0f - s * x + c * z;
}
void rotate_z(Vector* to, const Vector* from, int16_t angle) {
    const float x = from->x, y = from->y;
    const auto [s, c] = turn(angle);
    to->x = c * x - s * y;
    to->y = c * y + s * x;
    to->z = from->z;
}
void turn_axes_x(Matrix* to, const Matrix* from, int16_t angle) { turn_rows<&Vector::y, &Vector::z, 3>(to, from, angle, false); }
void turn_axes_y(Matrix* to, const Matrix* from, int16_t angle) { turn_rows<&Vector::x, &Vector::z, 3>(to, from, angle, true); }
void turn_axes_z(Matrix* to, const Matrix* from, int16_t angle) { turn_rows<&Vector::x, &Vector::y, 3>(to, from, angle, false); }
void turn_x(Matrix* to, const Matrix* from, int16_t angle) { turn_rows<&Vector::y, &Vector::z, 4>(to, from, angle, false); }
void turn_y(Matrix* to, const Matrix* from, int16_t angle) { turn_rows<&Vector::x, &Vector::z, 4>(to, from, angle, true); }
void turn_z(Matrix* to, const Matrix* from, int16_t angle) { turn_rows<&Vector::x, &Vector::y, 4>(to, from, angle, false); }

Matrix* invert_rigid(Matrix* to, const Matrix* from) {
    const Vector a = from->row[0], b = from->row[1], c = from->row[2], place = from->row[3];
    Vector *const r = to->row;
    r[0].x = a.x; r[0].y = b.x; r[0].z = c.x;
    r[1].x = a.y; r[1].y = b.y; r[1].z = c.y;
    r[2].x = a.z; r[2].y = b.z; r[2].z = c.z;
    const float x = 0.0f - place.x, y = 0.0f - place.y, z = 0.0f - place.z;
    r[3].x = a.x * x + a.z * z + a.y * y;
    r[3].y = b.y * y + z * b.z + x * b.x;
    r[3].z = c.z * z + c.y * y + c.x * x;
    return to;
}
void box_around(Box* to, const Matrix* m, const Box* box) {
    const auto axis = [&](int i, float v) { const Vector& a = m->row[i]; return _mm_setr_ps(a.x * v, a.y * v, a.z * v, 0); };
    const __m128 x[2] = {axis(0, box->low.x), axis(0, box->high.x)}, y[2] = {axis(1, box->low.y), axis(1, box->high.y)}, z[2] = {axis(2, box->low.z), axis(2, box->high.z)};
    const __m128 place = _mm_setr_ps(m->row[3].x, m->row[3].y, m->row[3].z, 0);
    const auto corner = [&](int i) { return _mm_add_ps(_mm_add_ps(y[i >> 1 & 1], x[i >> 2]), _mm_add_ps(place, z[i & 1])); };
    __m128 low = corner(7), high = low;
    for (int i = 6; i >= 0; --i) {
        low = _mm_min_ps(low, corner(i));
        high = _mm_max_ps(high, corner(i));
    }
    _mm_storeu_ps(&to->low.x, low);
    _mm_storeu_ps(&to->high.x, high);
    port::garbage(&to->low.w, 4);
    port::garbage(&to->high.w, 4);
}
void random_vector(Vector* to) {
    const uint32_t bits = next_random();
    const auto part = [](uint32_t b) { return float(int16_t(b << 6)) * 0x1p-15f; };
    to->x = part(bits);
    to->y = part(bits >> 10);
    to->z = part(bits >> 20);
}
Quaternion quaternion_of(const Matrix& m) {
    const Vector &a = m.row[0], &b = m.row[1], &c = m.row[2];
    const float rest = 1.0f - a.x, last = c.z * 0.25f;
    const float squares[4] = {(b.y + a.x + 1.0f) * 0.25f + last, (a.x + 1.0f - b.y - c.z) * 0.25f, (b.y + rest - c.z) * 0.25f, (rest - b.y) * 0.25f + last}; // w x y z
    int largest = 0;
    for (int i = 1; i < 4; ++i) if (squares[i] > squares[largest]) largest = i;
    const float root = float(square_root(__builtin_fabsf(squares[largest]))), factor = 1.0f / (root * 4.0f);
    switch (largest) {
    case 0: return {(c.y - b.z) * factor, (a.z - c.x) * factor, (b.x - a.y) * factor, 0.0f - root};
    case 1: return {root, (b.x + a.y) * factor, (c.x + a.z) * factor, (b.z - c.y) * factor};
    case 2: return {(b.x + a.y) * factor, root, (c.y + b.z) * factor, (c.x - a.z) * factor};
    default: return {(c.x + a.z) * factor, (c.y + b.z) * factor, root, (a.y - b.x) * factor};
    }
}
Angles angles_of(const Matrix& m) {
    static const float kFlat = 0.001f;
    const Vector &a = m.row[0], &b = m.row[1], &c = m.row[2];
    const x87 length = square_root(__builtin_fabsf(a.x * a.x + a.y * a.y)); // of the first row's shadow on the x-y plane
    const auto angle = [](x87 y, x87 x) { return int16_t(whole_towards_zero(arc_tangent(y, x) * x87(kUnits))); };
    if (length > x87(kFlat)) return {angle(b.z, c.z), angle(-x87(a.z), length), angle(a.y, a.x)};
    return {angle(-x87(c.y), b.y), angle(-x87(a.z), length), 0};
}
Quaternion quaternion_of(const Angles& angles) {
    const auto half = [](int16_t a) { return turn(int16_t(int32_t(float(a) * kRadiansPerUnit * 0.5f * kUnits))); };
    const Turn x = half(angles.x), y = half(angles.y), z = half(angles.z);
    const float cc = z.cosine * x.cosine, sc = z.sine * x.cosine, cs = z.cosine * x.sine, ss = z.sine * x.sine;
    return {cs * y.cosine - sc * y.sine, ss * y.cosine + cc * y.sine, sc * y.cosine - cs * y.sine, ss * y.sine + cc * y.cosine};
}
Quaternion quaternion_around(const Vector& axis, int16_t angle) {
    const float half = float(x87(int16_t(angle / 2)) * kRadiansPerUnit);
    const float w = float(cosine(half));
    const x87 s = sine(half);
    return {float(s * axis.x), float(s * axis.y), float(s * axis.z), w};
}
Quaternion multiply(const Quaternion& a, const Quaternion& b) {
    return {b.w * a.x + b.x * a.w + b.z * a.y - b.y * a.z, b.y * a.w - b.z * a.x + a.y * b.w + a.z * b.x,
            b.z * a.w + b.y * a.x - a.y * b.x + a.z * b.w, b.w * a.w - a.x * b.x - b.y * a.y - b.z * a.z};
}
void rotate(Vector* to, const Quaternion& q, const Vector& from) {
    // The original keeps all steps in memory of its own, 0x49b51d0 and up. Nobody reads them, they are written to be able to compare.
    auto* const steps = guest::ptr<Quaternion>(original::kRotateSteps);
    Quaternion &result = steps[0], &half = steps[1], &v = steps[2], &back = steps[3];
    const float x = 0.0f - q.x, y = 0.0f - q.y, z = 0.0f - q.z;
    const float factor = 1.0f / float(square_root(__builtin_fabsf(q.w * q.w + z * z + y * y + x * x)));
    v = {from.x, from.y, from.z, 0};
    back = {factor * x, factor * y, factor * z, factor * q.w};
    half = {back.z * v.y + back.w * v.x + back.x * 0.0f - back.y * v.z, back.y * 0.0f - back.z * v.x + back.w * v.y + back.x * v.z,
            back.y * v.x + back.z * 0.0f - back.x * v.y + back.w * v.z, back.w * 0.0f - back.x * v.x - back.y * v.y - back.z * v.z};
    result = {q.y * half.z + q.w * half.x + q.x * half.w - q.z * half.y, q.w * half.y - q.x * half.z + q.y * half.w + q.z * half.x,
              q.w * half.z + q.x * half.y - q.y * half.x + q.z * half.w, q.w * half.w - q.x * half.x - q.y * half.y - q.z * half.z};
    to->x = result.x;
    to->y = result.y;
    to->z = result.z;
}
bool is_identity(const Quaternion& q) {
    const auto small = [](float v) { return kSmall > __builtin_fabsf(v); };
    return small(q.x) && small(q.y) && small(q.z) && (small(q.w - kOne) || small(q.w - kMinusOne));
}
void set_axes(Matrix* to, const Quaternion& q) {
    const float x2 = q.x * 2.0f, y2 = q.y * 2.0f, z2 = q.z * 2.0f;
    const float xx = q.x * x2, xy = q.x * y2, xz = q.x * z2, yy = q.y * y2, yz = q.y * z2, zz = q.z * z2;
    const float wx = q.w * x2, wy = q.w * y2, wz = q.w * z2;
    Vector* const r = to->row;
    r[0].x = 1.0f - (zz + yy); r[0].y = wz + xy; r[0].z = xz - wy;
    r[1].x = xy - wz; r[1].y = 1.0f - (zz + xx); r[1].z = wx + yz;
    r[2].x = wy + xz; r[2].y = yz - wx; r[2].z = 1.0f - (yy + xx);
}
void set_axes_towards(Matrix* to, const Vector& direction) {
    Vector *const x = &to->row[0], *const y = &to->row[1], *const z = &to->row[2];
    z->x = direction.x;
    z->y = direction.y;
    z->z = direction.z;
    normalize(z, z);
    Vector up{0, -1, 0, 0};
    const float along = float(x87(z->y) * kMinusOne + x87(z->z) * kZero + x87(z->x) * kZero);
    const float parallel = float(x87(__builtin_fabsf(along)) - kOne);
    if (kSmall > __builtin_fabsf(parallel)) up = {0, 0, 1, 0};
    *x = cross(*z, up);
    normalize(x, x);
    *y = cross(*z, *x);
}
void multiply(Matrix* to, const Matrix& m, const Matrix& by) {
    const auto put = [](Vector& at, float x, float y, float z) { at.x = x; at.y = y; at.z = z; };
    const Vector *const r = by.row;
    const auto combine = [r](const Vector& v, float Vector::*c) { return v.x * r[0].*c + v.y * r[1].*c + v.z * r[2].*c; };
    for (int i = 0; i < 3; ++i) { const Vector v = m.row[i]; put(to->row[i], combine(v, &Vector::x), combine(v, &Vector::y), combine(v, &Vector::z)); }
    const Vector v = m.row[3];
    const auto carry = [&](float Vector::*c) { return r[3].*c + v.x * r[0].*c + v.y * r[1].*c + v.z * r[2].*c; };
    put(to->row[3], carry(&Vector::x), carry(&Vector::y), carry(&Vector::z));
}
namespace {
float along(const Vector& a, const Vector& b) { return a.z * b.z + a.y * b.y + a.x * b.x; }
void turn_round(Vector& v) { v.x = v.x * -1.0f; v.y = v.y * -1.0f; v.z = v.z * -1.0f; }
} // namespace
bool is_right_handed(const Matrix* m) {
    const Vector *const r = m->row;
    return !(along(r[2], cross(r[0], r[1])) < 0) && !(along(r[0], cross(r[1], r[2])) < 0) && !(along(r[1], cross(r[2], r[0])) < 0);
}
void make_orthogonal(Matrix* to, const Matrix* from) {
    if (to != from) *to = *from;
    Vector *const r = to->row;
    normalize(&r[0], &r[0]);
    const Vector z = r[2];
    r[2] = cross(r[0], r[1]);
    if (along(r[2], z) < 0) turn_round(r[2]);
    normalize(&r[2], &r[2]);
    const Vector y = r[1];
    r[1] = cross(r[2], r[0]);
    if (along(r[1], y) < 0) turn_round(r[1]);
}
void mirror_x_axis(Matrix* to, const Matrix* from) {
    if (to != from) *to = *from;
    turn_round(to->row[0]);
}
void start_box(Box* b, const Vector* v) {
    b->low.x = b->high.x = v->x;
    b->low.y = b->high.y = v->y;
    b->low.z = b->high.z = v->z;
}
} // namespace xmn::zge
