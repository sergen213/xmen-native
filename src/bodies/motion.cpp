#include "bodies/motion.h"
#include "zge/rotations.h"
#include <cstring>

namespace xmn::bodies {
namespace {
using zge::x87;
constexpr float kOne = 1, kHalf = 0.5f, kThreeQuarters = 0.75f, kEighth = 0.125f, kThreeHalves = 1.5f;
constexpr float kNearlySphere = 0.1f;                      // the diagonal differs by less than this share of its sum
constexpr uint16_t kCalmSteps = 0x14;

// R times v as the original sums it: x and y are rounded, z stays on the x87 unit.
struct Turned { float x, y; x87 z; };
Turned turned(const Matrix& r, const Vector& v) {
    const x87 x = v.x, y = v.y, z = v.z;
    return {float(z * r.row[2].x + y * r.row[1].x + x * r.row[0].x), float(z * r.row[2].y + y * r.row[1].y + x * r.row[0].y),
        z * r.row[2].z + y * r.row[1].z + x * r.row[0].z};
}
// The centre of mass follows the place and the turn (the end of 0x70e750, 0x70e520 and 0x70e640); the time stays.
void centre_at_place(MotionSweep& s) {
    const Turned r = turned(s.now, s.own_centre);
    const Vector& at = s.now.row[3];
    const float time = s.centre[0].w;
    s.centre[0] = {float(x87(r.x) + at.x), float(x87(r.y) + at.y), float(r.z + at.z), time};
    s.centre[1] = {s.centre[0].x, s.centre[0].y, s.centre[0].z, 0};
}
void no_turn_since(MotionSweep& s) { s.delta_turn = {0, 0, 0, 0}; }
void clear(Matrix* to) { std::memset(to, 0, 3 * sizeof(Vector)); } // the fourth column is not the function's
float* diagonal(Matrix* m, uint32_t i) { return &m->row[i].x + i; }
void add_scaled(Vector& to, x87 by, const Vector& v) {
    to.x = float(by * v.x + to.x), to.y = float(by * v.y + to.y), to.z = float(by * v.z + to.z), to.w = float(by * v.w + to.w);
}
// (where - the centre of mass) x impulse: x and y rounded, z on the x87 unit.
Turned torque(const Motion& m, const Vector& impulse, const Vector& where) {
    const Vector& c = m.sweep.centre[1];
    const x87 x = x87(where.x) - c.x, y = x87(where.y) - c.y, z = x87(where.z) - c.z;
    return {float(y * impulse.z - z * impulse.y), float(z * impulse.x - x * impulse.z), x * impulse.y - y * impulse.x};
}
} // namespace

MotionKind kind_for(uint32_t type, const Vector* inertia) {
    switch (type) {
    case kDynamic: {
        const float a = inertia[0].x, b = inertia[1].y, c = inertia[2].z;
        const x87 apart = zge::absolute(x87(b) - c) + zge::absolute(x87(a) - c) + zge::absolute(x87(a) - b);
        return (x87(c) + b + a) * kNearlySphere > apart ? MotionKind::Sphere : MotionKind::Box;
    }
    case kSphereInertia: return MotionKind::Sphere;
    case kStableSphereInertia: return MotionKind::StableSphere;
    case kBoxInertia: return MotionKind::Box;
    case kStableBoxInertia: return MotionKind::StableBox;
    case kLed: return MotionKind::Keyframed;
    default: return MotionKind::Fixed;
    }
}
void start_motion(Motion& m, MotionKind kind, addr table, const Vector* place, const Quaternion* turn) {
    const Vector at = *place;                              // may lie in the motion that this one replaces
    const Quaternion q = *turn;
    m.table = table, m.users = 1, m.unknown_08 = 0;
    m.speed = m.spin = {0, 0, 0, 0};
    MotionSweep& s = m.sweep;
    s.centre[0] = s.centre[1] = {at.x, at.y, at.z, 0};
    s.turn[0] = s.turn[1] = q;
    s.own_centre = {0, 0, 0, 0};
    zge::rotations::set_turn(&s.now, &q);
    s.now.row[3] = at;
    no_turn_since(s);
    s.radius = 1;
    m.damping = m.spin_damping = 0;
    if (falls(kind)) {
        if (has_box_inertia(kind)) m.box_inverse = {1, 1, 1, 1}, m.inertia_inverse = -1;
    } else m.held.saved = 0, m.inertia_inverse = 0, m.mass_inverse = 0;
}
void set_up_motion(Motion& m, MotionKind kind, const MotionInfo& info) {
    if (kind != MotionKind::Keyframed) {
        set_inertia_local(m, kind, info.inertia);
        set_centre_of_mass(m, info.centre);
        set_mass(m, kind, info.mass);
    }
    m.sweep.calm_counter = kCalmSteps;
    m.sweep.most_speed = info.most_speed, m.sweep.most_spin = info.most_spin;
}

void set_mass(Motion& m, MotionKind kind, float mass) {
    if (has_box_inertia(kind)) set_mass_inverse(m, kind, float(x87(kOne) / mass));
    else if (falls(kind)) set_mass_inverse(m, kind, mass == 0 ? 0 : float(x87(kOne) / mass));
}
void set_mass_inverse(Motion& m, MotionKind kind, float inverse) {
    if (!falls(kind)) return;
    m.mass_inverse = inverse;
    if (has_box_inertia(kind)) m.box_inverse.w = inverse;
}
void get_inertia_local(const Motion& m, MotionKind kind, Matrix* to) {
    float d[3] = {0, 0, 0};
    if (has_box_inertia(kind)) {
        d[0] = float(x87(kOne) / m.box_inverse.x), d[1] = float(x87(kOne) / m.box_inverse.y), d[2] = float(x87(kOne) / m.box_inverse.z);
    } else if (falls(kind)) d[0] = d[1] = d[2] = float(x87(kOne) / m.inertia_inverse);
    clear(to);
    for (uint32_t i = 0; i < 3; ++i) *diagonal(to, i) = d[i];
}
void set_inertia_local(Motion& m, MotionKind kind, const Vector* columns) {
    const float a = columns[0].x, b = columns[1].y, c = columns[2].z;
    if (has_box_inertia(kind)) {
        m.box_inverse.x = float(x87(kOne) / a), m.box_inverse.y = float(x87(kOne) / b), m.box_inverse.z = float(x87(kOne) / c);
    } else if (falls(kind)) {
        float most = a > b ? a : b;
        if (!(most > c)) most = c;
        m.inertia_inverse = most > 0 ? float(x87(kOne) / most) : 0;
    }
}
void set_inertia_inverse(Motion& m, MotionKind kind, const Vector* columns) {
    const float a = columns[0].x, b = columns[1].y, c = columns[2].z;
    if (has_box_inertia(kind)) m.box_inverse.x = a, m.box_inverse.y = b, m.box_inverse.z = c;
    else if (falls(kind)) {
        float least = a < b ? a : b;
        if (!(least < c)) least = c;
        m.inertia_inverse = least;
    }
}
void get_inertia_inverse_world(const Motion& m, MotionKind kind, Matrix* to) {
    if (!has_box_inertia(kind)) {
        const float d = falls(kind) ? m.inertia_inverse : 0;
        clear(to);
        for (uint32_t i = 0; i < 3; ++i) *diagonal(to, i) = d;
        return;
    }
    const Matrix& r = m.sweep.now;                          // the result is R diag R^T
    const float f[3] = {m.box_inverse.x, m.box_inverse.y, m.box_inverse.z};
    Vector scaled[3];
    for (uint32_t i = 0; i < 3; ++i)
        scaled[i] = {float(x87(f[i]) * r.row[i].x), float(x87(f[i]) * r.row[i].y), float(x87(f[i]) * r.row[i].z), float(x87(f[i]) * r.row[i].w)};
    const float rows[3][3] = {{r.row[0].x, r.row[1].x, r.row[2].x}, {r.row[0].y, r.row[1].y, r.row[2].y}, {r.row[0].z, r.row[1].z, r.row[2].z}};
    for (uint32_t i = 0; i < 3; ++i) {
        const x87 x = rows[i][0], y = rows[i][1], z = rows[i][2];
        to->row[i] = {float(x * scaled[0].x + z * scaled[2].x + y * scaled[1].x), float(z * scaled[2].y + y * scaled[1].y + x * scaled[0].y),
            float(z * scaled[2].z + y * scaled[1].z + x * scaled[0].z), 0};
    }
}
void set_centre_of_mass(Motion& m, const Vector* own) {
    zge::rotations::move_centre(own, reinterpret_cast<zge::rotations::Sweep*>(&m.sweep));
}
void set_position(Motion& m, const Vector* place) {
    MotionSweep& s = m.sweep;
    no_turn_since(s);
    s.now.row[3] = *place;
    s.turn[0] = s.turn[1];
    centre_at_place(s);
}
void set_position_and_turn(Motion& m, const Vector* place, const Quaternion* turn) {
    const Vector at = *place;
    const Quaternion q = *turn;
    MotionSweep& s = m.sweep;
    no_turn_since(s);
    s.turn[0] = s.turn[1] = q;
    zge::rotations::set_turn(&s.now, &q);
    s.now.row[3] = at;
    centre_at_place(s);
}
void set_turn(Motion& m, const Quaternion* turn) { set_position_and_turn(m, &m.sweep.now.row[3], turn); }
void set_transform(Motion& m, const Matrix* transform) {
    MotionSweep& s = m.sweep;
    no_turn_since(s);
    Quaternion q;
    zge::rotations::turn_of(&q, transform);
    s.now = *transform;
    s.turn[0] = s.turn[1] = q;
    centre_at_place(s);
}
void set_speed(Motion& m, const Vector* speed) { m.speed = *speed; }
void set_spin(Motion& m, const Vector* spin) { m.spin = *spin; }
void push(Motion& m, MotionKind kind, const Vector* impulse) {
    if (falls(kind)) add_scaled(m.speed, m.mass_inverse, *impulse);
}
void push_at(Motion& m, MotionKind kind, const Vector* impulse, const Vector* where) {
    if (!falls(kind)) return;
    const Vector p = *impulse, at = *where;
    add_scaled(m.speed, m.mass_inverse, p);
    const Turned t = torque(m, p, at);
    Vector& spin = m.spin;
    if (!has_box_inertia(kind)) {
        const x87 k = m.inertia_inverse;
        spin.x = float(x87(t.x) * k + spin.x), spin.y = float(x87(t.y) * k + spin.y), spin.z = float(t.z * k + spin.z);
        spin.w = float(k * x87(0.0f) + spin.w);
        return;
    }
    // Into the body's axes, scaled by the inverse inertia, and back.
    const Matrix& r = m.sweep.now;
    const x87 tx = t.x, ty = t.y, tz = t.z;
    const x87 a = tz * r.row[0].z + ty * r.row[0].y + tx * r.row[0].x;
    const float b = float(tz * r.row[1].z + ty * r.row[1].y + tx * r.row[1].x);
    const float c = float(tz * r.row[2].z + ty * r.row[2].y + tx * r.row[2].x);
    const x87 u = a * m.box_inverse.x, v = x87(b) * m.box_inverse.y, w = x87(c) * m.box_inverse.z;
    const float x = float(w * r.row[2].x + v * r.row[1].x + u * r.row[0].x), y = float(w * r.row[2].y + v * r.row[1].y + u * r.row[0].y);
    const x87 z = w * r.row[2].z + v * r.row[1].z + u * r.row[0].z;
    spin.x = float(x87(x) + spin.x), spin.y = float(x87(y) + spin.y), spin.z = float(z + spin.z);
}
float mass_of(const Motion& m) { return m.mass_inverse == 0 ? 0 : float(x87(kOne) / m.mass_inverse); }

void copy_sweep(Motion& to, const Motion& from) { to.sweep = from.sweep; }
void copy_state(Motion& from, Motion& to) {
    copy_sweep(to, from);
    to.speed = from.speed, to.spin = from.spin;
}
void step_to(Motion& m, float time) {
    MotionSweep& s = m.sweep;
    const float start = s.centre[0].w;
    if (!(time > start)) time = start;
    const Quaternion q0 = s.turn[0], q1 = s.turn[1];
    const x87 part = (x87(time) - start) * s.centre[1].w;  // of the way from the start to the end
    // The turn half way, normalised roughly, then the turn at `part` between it and the nearer end.
    const x87 sx = x87(q1.x) + q0.x, sy = x87(q1.y) + q0.y, sw = x87(q1.w) + q0.w;
    const float sz = float(x87(q1.z) + q0.z), swf = float(sw);
    const x87 length = sw * swf + x87(sz) * sz + sy * sy + sx * sx;
    const x87 r = kThreeQuarters - length * kEighth;
    const float k = float((kThreeHalves - r * r * length * kHalf) * r);
    const Quaternion mid{float(sx * k), float(sy * k), float(x87(sz) * k), float(x87(swf) * k)};
    Quaternion q;
    if (part < x87(kHalf)) {
        const x87 a = part + part, b = kOne - a;
        q = {float(a * mid.x + b * q0.x), float(b * q0.y + a * mid.y), float(a * mid.z + b * q0.z), float(a * mid.w + b * q0.w)};
    } else {
        const x87 a = part + part - kOne, b = kOne - a;
        q = {float(b * mid.x + a * q1.x), float(a * q1.y + b * mid.y), float(b * mid.z + a * q1.z), float(b * mid.w + a * q1.w)};
    }
    const x87 size = x87(q.x) * q.x + x87(q.y) * q.y + x87(q.z) * q.z + x87(q.w) * q.w;
    const x87 n = size == 0 ? x87(0) : x87(kOne) / zge::square_root(size);
    q = {float(n * q.x), float(n * q.y), float(n * q.z), float(n * q.w)};
    s.turn[0] = s.turn[1] = q;
    const x87 rest = kOne - part;
    Vector& end = s.centre[1];
    const Vector& begin = s.centre[0];
    end = {float(rest * begin.x + part * end.x), float(part * end.y + rest * begin.y), float(part * end.z + rest * begin.z), float(part * end.w + rest * begin.w)};
    s.centre[0] = {end.x, end.y, end.z, time};
    end.w = 0;
    zge::rotations::set_turn(&s.now, &q);
    const Turned own = turned(s.now, s.own_centre);
    s.now.row[3] = {float(x87(end.x) - own.x), float(x87(end.y) - own.y), float(x87(end.z) - own.z), end.w};
}
} // namespace xmn::bodies
