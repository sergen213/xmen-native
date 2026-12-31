#include "zge/rotations.h"
#include "zge/original.h"
#include "core/c_library.h"
#include <bit>
#include <initializer_list>
#include <utility>

namespace xmn::zge::rotations {
namespace {
const float kOne = 1, kZero = 0, kHalf = 0.5f, kMinus = -1;
float number(const Vector& v, uint32_t i) { return (&v.x)[i]; }
const Vector& axis(const Quaternion& q) { return reinterpret_cast<const Vector&>(q); }
// The compiler does float(x87(a) * b) with SSE, which gives the same number, except for the tiniest ones: x87 rounds those twice, to its own
// digits and then to the few that are left. Some scales in the files are such numbers.
float product(float a, float b) {
    x87 r = a;
    asm volatile("" : "+t"(r));
    return float(r * b);
}
// An estimate of 1 / root and one step of Newton's.
float inverse_root(float square) {
    const float r = zge::inverse_root_estimate(square);
    return 0.5f * r * (3.0f - square * r * r);
}
}
void put(Vector* to, const Vector& v) {
    to->x = v.x;
    to->y = v.y;
    to->z = v.z;
}
Vector cross(const Vector& a, const Vector& b) {
    return {float(x87(a.y) * b.z - x87(a.z) * b.y), float(x87(a.z) * b.x - x87(a.x) * b.z), float(x87(a.x) * b.y - x87(a.y) * b.x), 0};
}
x87 dot_zyx(const Vector& a, const Vector& b) { return x87(a.z) * b.z + x87(a.y) * b.y + x87(a.x) * b.x; }
bool nearly(const Vector& a, const Vector& b, float most) {
    const auto far = [&](float v, float w) { return most < float(zge::absolute(x87(v) - w)); };
    return !far(a.x, b.x) && !far(a.y, b.y) && !far(a.z, b.z);
}

// ---- quaternions -----------------------------------------------------------------------------------------------------------------------
void normalize(Quaternion* q) {
    const float k = inverse_root(q->z * q->z + q->x * q->x + (q->w * q->w + q->y * q->y));
    *q = {k * q->x, k * q->y, k * q->z, k * q->w};
}
void multiply(Quaternion* to, const Quaternion* p, const Quaternion* q) {
    const Quaternion a = *p, b = *q;
    const float along = a.z * b.z + (a.y * b.y + a.x * b.x);
    to->x = a.y * b.z - a.z * b.y + a.w * b.x + b.w * a.x;
    to->y = a.z * b.x - a.x * b.z + a.w * b.y + b.w * a.y;
    to->z = a.x * b.y - a.y * b.x + a.w * b.z + b.w * a.z;
    to->w = float(x87(b.w) * a.w - along);
}
void difference(Quaternion* to, const Quaternion* p, const Quaternion* q) {
    const Quaternion a = *p, b = *q;
    const x87 y = x87(a.x) * b.z - x87(a.z) * b.x, z = x87(a.y) * b.x - x87(a.x) * b.y;
    to->x = float(x87(a.z) * b.y - x87(a.y) * b.z);
    to->x = float(to->x - x87(a.w) * b.x);
    to->y = float(y - x87(a.w) * b.y);
    to->z = float(z - x87(a.w) * b.z);
    to->x = float(x87(b.w) * a.x + to->x);
    to->y = float(x87(b.w) * a.y + to->y);
    to->z = float(x87(b.w) * a.z + to->z);
    to->w = float(x87(a.x) * b.x + x87(a.y) * b.y + x87(b.w) * a.w + x87(a.z) * b.z);
}
void axis_of(const Quaternion* q, Vector* to) {
    const float k = inverse_root(q->z * q->z + (q->y * q->y + q->x * q->x));
    const bool other_way = q->w < 0;
    const auto signed_ = [&](float v) { return std::bit_cast<float>(std::bit_cast<uint32_t>(v) ^ uint32_t(other_way) << 31); };
    *to = {signed_(k * q->x), signed_(k * q->y), signed_(k * q->z), signed_(k * q->w)};
}
void turn_around(Quaternion* to, const Vector* around, float angle) {
    const x87 half = x87(angle) * kHalf, s = zge::sine(half);
    to->x = float(s * around->x);
    to->y = float(s * around->y);
    to->z = float(s * around->z);
    to->w = float(zge::cosine(half));
}
void turn_between(Quaternion* to, const Quaternion* p, const Quaternion* q, float part) {
    static const float kNearlySame = 0.999000013f;
    const Quaternion a = *p, b = *q;
    float along = float(x87(b.w) * a.w + x87(b.z) * a.z + x87(a.x) * b.x + x87(b.y) * a.y), sign = 1;
    if (along < 0) {                               // both name the same turn; this one is nearer
        along = -along;
        sign = -1;
    }
    x87 first, second;
    if (along < kNearlySame) {
        const x87 angle = c_library::arc_cosine(along), k = kOne / zge::square_root(kOne - x87(along) * along), way = angle * part;
        first = zge::sine(angle - way) * k;
        second = zge::sine(way) * k * sign;
    } else {
        first = x87(kOne) - part;
        second = x87(sign) * part;
    }
    const auto mix = [&](float v, float w) { return float(second * w + float(first * v)); };
    *to = {mix(a.x, b.x), mix(a.y, b.y), mix(a.z, b.z), mix(a.w, b.w)};
    normalize(to);
}
void turn_of(Quaternion* to, const Matrix* m) {
    const Vector (&r)[4] = m->row;
    const x87 sum = x87(r[1].y) + r[0].x + r[2].z;
    if (sum > 0) {
        const x87 root = zge::square_root(sum + kOne), k = kHalf / root;
        to->x = float((x87(r[1].z) - r[2].y) * k);
        to->y = float((x87(r[2].x) - r[0].z) * k);
        to->z = float((x87(r[0].y) - r[1].x) * k);
        to->w = float(root * kHalf);
        return;
    }
    uint32_t i = r[1].y > r[0].x ? 1 : 0;
    if (r[2].z > number(r[i], i)) i = 2;
    const uint32_t j = (i + 1) % 3, k = (j + 1) % 3;
    const auto at = [&](uint32_t line, uint32_t column) { return x87(number(r[line], column)); };
    float* const out = &to->x;
    const x87 root = zge::square_root(at(i, i) - (at(k, k) + at(j, j)) + kOne), f = kHalf / root;
    out[i] = float(root * kHalf);
    to->w = float((at(j, k) - at(k, j)) * f);
    out[j] = float((at(j, i) + at(i, j)) * f);
    out[k] = float((at(k, i) + at(i, k)) * f);
}
void set_turn(Matrix* to, const Quaternion* from) {
    const Quaternion q = *from;
    const x87 x2 = x87(q.x) + q.x, y2 = x87(q.y) + q.y;
    const float z2 = float(x87(q.z) + q.z);
    const float xx = float(x2 * q.x), xy = float(y2 * q.x), xz = float(x87(z2) * q.x), yy = float(y2 * q.y), yz = float(x87(z2) * q.y), zz = float(x87(z2) * q.z), xw = float(x2 * q.w);
    const x87 yw = y2 * q.w, zw = x87(z2) * q.w;
    to->row[0] = {float(kOne - (x87(zz) + yy)), float(xy + zw), float(xz - yw), 0};
    to->row[1] = {float(xy - zw), float(kOne - (x87(zz) + xx)), float(x87(xw) + yz), 0};
    to->row[2] = {float(yw + xz), float(x87(yz) - xw), float(kOne - (x87(yy) + xx)), 0};
}
bool* is_finite(const Quaternion* q, bool* result) {
    constexpr uint32_t kExponent = 0x7f800000;
    *result = true;
    for (const float v : {q->x, q->y, q->z, q->w})
        if ((std::bit_cast<uint32_t>(v) & kExponent) == kExponent) *result = false;
    return result;
}
bool* is_turn(const Quaternion* q, bool* result) {
    static const float kAway = 0.00100000005f;
    bool finite;
    is_finite(q, &finite);
    const x87 square = x87(q->x) * q->x + x87(q->y) * q->y + x87(q->z) * q->z + x87(q->w) * q->w;
    *result = finite && zge::absolute(square - kOne) < kAway;
    return result;
}
x87 quick_arc_tangent(float y, float x) {
    static const float kTiny = 1.1920929e-07f, kSquare = 0.121078998f, kCube = 0.0935228169f, kQuarter = 1.57079637f, kTurn = 3.14159274f;
    const x87 high = zge::absolute(y), wide = zge::absolute(x);
    const auto curve = [&](x87 t) { return t - x87(kSquare) * (t * t) - t * t * t * kCube; };
    x87 angle = high <= wide ? curve(high / (wide + kTiny)) : kQuarter - curve(wide / (high + kTiny));
    if (x < 0) angle = kTurn - angle;
    return y < 0 ? -angle : angle;
}

// ---- matrices ----------------------------------------------------------------------------------------------------------------------------
namespace {
// Of three numbers with the same place in each of the rows.
template <float Vector::* N> x87 column(const Matrix* m, x87 x, x87 y, x87 z) { return z * (m->row[2].*N) + y * (m->row[1].*N) + x * (m->row[0].*N); }
x87 along(const Vector& r, x87 x, x87 y, x87 z) { return z * r.z + y * r.y + x * r.x; }
// The same sums as `column` and `along`, but z is added before y.
template <float Vector::* N> float column_xzy(const Matrix* m, const Vector& v) { return float(x87(v.x) * (m->row[0].*N) + x87(v.z) * (m->row[2].*N) + x87(v.y) * (m->row[1].*N)); }
float along_xzy(const Vector& r, x87 x, x87 y, x87 z) { return float(x * r.x + z * r.z + y * r.y); }
}
void rotate(Vector* to, const Matrix* m, const Vector* from) {
    const Vector v = *from;
    *to = {float(column<&Vector::x>(m, v.x, v.y, v.z)), float(column<&Vector::y>(m, v.x, v.y, v.z)), float(column<&Vector::z>(m, v.x, v.y, v.z)), 0};
}
void rotate_back(Vector* to, const Matrix* m, const Vector* from) {
    const Vector v = *from;
    *to = {float(along(m->row[0], v.x, v.y, v.z)), float(along(m->row[1], v.x, v.y, v.z)), float(along(m->row[2], v.x, v.y, v.z)), 0};
}
void place(Vector* to, const Matrix* m, const Vector* from) {
    const Vector v = *from, &p = m->row[3];
    *to = {float(column<&Vector::x>(m, v.x, v.y, v.z) + p.x), float(column<&Vector::y>(m, v.x, v.y, v.z) + p.y), float(column<&Vector::z>(m, v.x, v.y, v.z) + p.z), 0};
}
void place_back(Vector* to, const Matrix* m, const Vector* v) {
    const Vector& p = m->row[3];
    const x87 x = x87(v->x) - p.x, y = x87(v->y) - p.y, z = x87(v->z) - p.z;
    *to = {float(along(m->row[0], x, y, z)), float(along(m->row[1], x, y, z)), float(along(m->row[2], x, y, z)), 0};
}
void multiply_axes(Matrix* to, const Matrix* a, const Matrix* b) {
    for (uint32_t i = 0; i < 3; ++i) {
        const Vector v = b->row[i];
        to->row[i] = {column_xzy<&Vector::x>(a, v), column_xzy<&Vector::y>(a, v), column_xzy<&Vector::z>(a, v), 0};
    }
}
void multiply(Matrix* to, const Matrix* a, const Matrix* b) {
    multiply_axes(to, a, b);
    const Vector v = b->row[3], &p = a->row[3];
    Vector& r = to->row[3];
    r = {column_xzy<&Vector::x>(a, v), column_xzy<&Vector::y>(a, v), column_xzy<&Vector::z>(a, v), 0};
    r = {float(x87(r.x) + p.x), float(x87(p.y) + r.y), float(x87(p.z) + r.z), float(x87(p.w) + r.w)};
}
void multiply_back(Matrix* to, const Matrix* a, const Matrix* b) {
    const auto back = [&](x87 x, x87 y, x87 z) { return Vector{along_xzy(a->row[0], x, y, z), along_xzy(a->row[1], x, y, z), along_xzy(a->row[2], x, y, z), 0}; };
    for (uint32_t i = 0; i < 3; ++i) to->row[i] = back(b->row[i].x, b->row[i].y, b->row[i].z);
    const Vector &v = b->row[3], &p = a->row[3];
    to->row[3] = back(x87(v.x) - p.x, x87(v.y) - p.y, x87(v.z) - p.z);
}
void set_transposed(Matrix* to, const Matrix* m) {
    const Vector (&r)[4] = m->row;
    to->row[0] = {r[0].x, r[1].x, r[2].x, 0};
    to->row[1] = {r[0].y, r[1].y, r[2].y, 0};
    to->row[2] = {r[0].z, r[1].z, r[2].z, 0};
}
void transpose(Matrix* m) {
    std::swap(m->row[0].y, m->row[1].x);
    std::swap(m->row[0].z, m->row[2].x);
    std::swap(m->row[1].z, m->row[2].y);
}
void invert(Matrix* to, const Matrix* m) {
    set_transposed(to, m);
    const x87 x = -x87(m->row[3].x), y = -x87(m->row[3].y), z = -x87(m->row[3].z);
    to->row[3] = {float(column<&Vector::x>(to, x, y, z)), float(column<&Vector::y>(to, x, y, z)), float(column<&Vector::z>(to, x, y, z)), 0};
}
uint32_t invert_axes(Matrix* m, float nothing) {
    Vector (&r)[4] = m->row;
    const Vector a = r[0], b = r[1], c = r[2];
    const Vector x = cross(b, c), y = cross(c, a), z = cross(a, b);
    const x87 volume = x87(x.y) * a.y + x87(x.z) * a.z + x87(x.x) * a.x;
    if (x87(nothing) * nothing * nothing < zge::absolute(volume)) {
        const x87 k = kOne / volume;
        const float none = float(k * kZero);
        const auto scaled = [&](const Vector& v) { return Vector{float(v.x * k), float(v.y * k), float(v.z * k), none}; };
        r[0] = scaled(x);
        r[1] = scaled(y);
        r[2] = scaled(z);
        transpose(m);
        return 0;
    }
    return 1;
}
void set_scaled(Matrix* to, float k, const Matrix* m) {
    for (uint32_t i = 0; i < 3; ++i) {
        const Vector& v = m->row[i];
        to->row[i] = {float(x87(k) * v.x), float(x87(k) * v.y), float(x87(k) * v.z), float(x87(k) * v.w)};
    }
}
void add_axes(Matrix* to, const Matrix* m) {
    for (uint32_t i = 0; i < 3; ++i) {
        const Vector &v = m->row[i], &t = to->row[i];
        to->row[i] = {float(x87(v.x) + t.x), float(x87(v.y) + t.y), float(x87(v.z) + t.z), float(x87(v.w) + t.w)};
    }
}
bool* same_axes(const Matrix* a, bool* result, const Matrix* b, float most) {
    *result = nearly(a->row[0], b->row[0], most) && nearly(a->row[1], b->row[1], most) && nearly(a->row[2], b->row[2], most);
    return result;
}
bool* same(const Matrix* a, bool* result, const Matrix* b, float most) {
    bool axes;
    *result = *same_axes(a, &axes, b, most) && nearly(a->row[3], b->row[3], most);
    return result;
}
void copy_to(const Matrix* from, Matrix* to) { copy_from(to, from); }
void copy_from(Matrix* to, const Matrix* from) {
    for (uint32_t i = 0; i < 4; ++i) {
        put(&to->row[i], from->row[i]);
        to->row[i].w = i == 3 ? 1 : 0;
    }
}

// ---- place, turn and scale ---------------------------------------------------------------------------------------------------------------
void place(Vector* to, const BonePlace* b, const Vector* from) {
    const Quaternion& q = b->turn;
    const float x = float(x87(from->x) * b->scale.x), w = float(x87(from->w) * b->scale.w);
    const x87 y = x87(from->y) * b->scale.y, z = x87(from->z) * b->scale.z;
    const float straight = float(x87(q.w) * q.w + x87(q.w) * q.w - kOne);
    const x87 half = z * q.z + y * q.y + x87(x) * q.x;
    const float around = float(half + half), beside = float(x87(q.w) + q.w);
    const Vector side{float(z * q.y - y * q.z), float(x87(x) * q.z - z * q.x), float(y * q.x - x87(x) * q.y), 0};
    const float own_x = float(x87(straight) * x), own_y = float(x87(straight) * y);
    const x87 own_z = x87(straight) * z, own_w = x87(w) * straight;
    const Vector sum{float(x87(around) * q.x + own_x), float(x87(around) * q.y + own_y), float(x87(around) * q.z + own_z), float(x87(around) * q.w + own_w)};
    const x87 far_x = x87(side.x) * beside + sum.x, far_y = x87(side.y) * beside + sum.y;
    const float far_z = float(x87(side.z) * beside + sum.z), far_w = float(x87(beside) * kZero + sum.w);
    *to = {float(far_x + b->place.x), float(far_y + b->place.y), float(x87(far_z) + b->place.z), float(x87(far_w) + b->place.w)};
}
Turned turned(const Quaternion& q, const Vector& v) {
    const x87 straight = x87(q.w) * q.w + x87(q.w) * q.w - kOne, half = x87(q.y) * v.y + x87(v.z) * q.z + x87(v.x) * q.x, around = half + half;
    const float beside = float(x87(q.w) + q.w);
    const Vector side = cross(axis(q), v);
    const x87 x = straight * v.x, y = straight * v.y;
    const float z = float(straight * v.z), w = float(straight * v.w);
    const float sum_x = float(around * q.x + x), sum_y = float(around * q.y + y), sum_z = float(around * q.z + z);
    const x87 sum_w = around * q.w + w;
    return {x87(side.x) * beside + sum_x, float(x87(side.y) * beside + sum_y), float(x87(side.z) * beside + sum_z), float(x87(beside) * kZero + sum_w)};
}
void BonePlace::multiply(const BonePlace* a, const BonePlace* b) {
    const Turned t = turned(a->turn, b->place);
    const Vector& p = a->place;
    place = {float(t.x + p.x), float(x87(t.y) + p.y), float(x87(t.z) + p.z), float(x87(t.w) + p.w)};
    rotations::multiply(&turn, &a->turn, &b->turn);
    scale = {product(a->scale.x, b->scale.x), product(a->scale.y, b->scale.y), product(a->scale.z, b->scale.z), product(a->scale.w, b->scale.w)};
}
void BonePlace::multiply_back(const BonePlace* a, const BonePlace* b) {
    BonePlace back;
    back.invert(a);
    multiply(&back, b);
}
void BonePlace::invert(const BonePlace* from) {
    static const float kMinusTwo = -2, kMinusZero = -0.f;
    const Quaternion& q = from->turn;
    const Vector& p = from->place;
    const x87 straight = x87(q.w) * q.w + x87(q.w) * q.w - kOne, half = x87(q.y) * p.y + x87(p.z) * q.z + x87(q.x) * p.x, around = half + half;
    const float beside = float(x87(q.w) * kMinusTwo);
    const Vector side = cross(axis(q), p);
    const auto own = [&](float v) { return float(straight * v); };
    const Vector sum{float(around * q.x + own(p.x)), float(around * q.y + own(p.y)), float(around * q.z + own(p.z)), 0};
    const x87 sum_w = around * q.w + own(p.w);
    place = {float((x87(side.x) * beside + sum.x) * kMinus), float((x87(side.y) * beside + sum.y) * kMinus), float((x87(side.z) * beside + sum.z) * kMinus), float(x87(beside) * kMinusZero - sum_w * kOne)};
    turn = {-q.x, -q.y, -q.z, q.w};
    scale = {float(x87(kOne) / from->scale.x), float(x87(kOne) / from->scale.y), float(x87(kOne) / from->scale.z), 0};
}
void BonePlace::set(const Matrix* m) {
    turn_of(&turn, m);
    place = m->row[3];
    scale = {1, 1, 1, 1};
}
void BonePlace::get(Matrix* to) const {
    set_turn(to, &turn);
    to->row[3] = place;
}
bool* BonePlace::split(bool* result, const Matrix* m) {
    SplitMatrix s;
    rotations::split(m, &s);
    *this = s.place;
    *result = s.fits;
    return result;
}
void BonePlace::split_any(const Matrix* m) {
    Matrix clean;
    copy_to(m, &clean);
    bool fits;
    split(&fits, &clean);
}
bool* BonePlace::same(bool* result, const BonePlace* b, float most) const {
    *result = false;
    if (!nearly(place, b->place, most) || !nearly(scale, b->scale, most)) return result;
    Quaternion q = turn;
    const Quaternion& o = b->turn;
    if (x87(o.w) * q.w < 0) q = {q.x * kMinus, q.y * kMinus, q.z * kMinus, q.w * kMinus};
    *result = nearly({q.x, q.y, q.z, 0}, axis(o), most) && !(most < float(zge::absolute(x87(q.w) - o.w)));
    return result;
}
// Any three axes are a turn and a stretching. The mean of a matrix and its transposed inverse comes nearer to the turn with every round.
void split(const Matrix* from, SplitMatrix* to) {
    static const float kTiny = 1.1920929e-07f, kFits = 0.00100000005f;
    constexpr uint32_t kMostRounds = 30;
    Matrix whole;
    copy_from(&whole, from);
    Matrix now = whole;
    bool done = false;
    for (uint32_t round = 0; !done;) {
        const Matrix before = now;
        Matrix other = now;
        invert_axes(&other, kTiny);
        transpose(&other);
        Matrix sum = before;
        add_axes(&sum, &other);
        set_scaled(&now, kHalf, &sum);
        done = ++round >= kMostRounds;
        if (!done) same_axes(&now, &done, &before, kTiny);
    }
    to->place.place = whole.row[3];

    const auto inverse_length = [](const Vector& v) {
        const x87 square = dot_zyx(v, v);
        return square == 0 ? x87(0) : kOne / zge::square_root(square);
    };
    const float first = float(inverse_length(now.row[0]));
    x87 x = x87(first) * now.row[0].x, y = x87(now.row[0].y) * first;
    float z = float(x87(now.row[0].z) * first), w = float(x87(now.row[0].w) * first);
    Matrix turn;
    for (const uint32_t i : {1u, 2u}) {
        const Vector& v = now.row[i];
        const x87 k = inverse_length(v);
        turn.row[i] = {float(k * v.x), float(k * v.y), float(k * v.z), float(k * v.w)};
    }
    const Vector &b = turn.row[1], &c = turn.row[2];
    const x87 side_x = x87(c.z) * b.y - x87(c.y) * b.z, side_y = x87(b.z) * c.x - x87(c.z) * b.x, side_z = x87(c.y) * b.x - x87(b.y) * c.x;
    if (side_x * x + side_z * z + side_y * y < 0) { // mirrored: the first axis goes the other way
        x = x * kMinus;
        y = y * kMinus;
        z = float(x87(z) * kMinus);
        w = float(x87(w) * kMinus);
    }
    turn.row[0] = {float(x), float(y), z, w};
    turn_of(&to->place.turn, &turn);
    normalize(&to->place.turn);

    // What is left without the turn should be a scale.
    const Quaternion& q = to->place.turn;
    const Quaternion opposite{-q.x, -q.y, -q.z, q.w};
    Matrix back, rest;
    set_turn(&back, &opposite);
    multiply_axes(&rest, &back, &whole);
    to->place.scale = {rest.row[0].x, rest.row[1].y, rest.row[2].z, 0};
    rest.row[0].x = rest.row[1].y = rest.row[2].z = 1;
    constexpr Matrix kStraight{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    same_axes(&rest, &to->fits, &kStraight, kFits);
}

// ---- a body on its way -------------------------------------------------------------------------------------------------------------------
void set_time(float time, float per_second, Sweep* s) {
    s->centre[0].w = time;
    s->centre[1].w = per_second;
}
void move_centre(const Vector* own_centre, Sweep* s) {
    const Vector &from = s->own_centre, &c = *own_centre;
    const Vector way{float(x87(c.x) - from.x), float(x87(c.y) - from.y), float(x87(c.z) - from.z), float(x87(c.w) - from.w)};
    s->own_centre = c;
    Vector there;
    rotate(&there, &s->now, &way);
    for (Vector& v : s->centre) put(&v, {float(x87(there.x) + v.x), float(x87(there.y) + v.y), float(x87(there.z) + v.z), 0});
}
} // namespace xmn::zge::rotations
