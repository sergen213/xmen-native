#include "effects/lines.h"
#include "effects/original.h"
#include "zge/library_math.h"
#include <cmath>
#include <cstring>

namespace xmn::effects {
namespace old = original;
namespace {
struct Point { float x, y, z; };
Point point(const Vector& v) { return {v.x, v.y, v.z}; }
Point operator-(const Point& a, const Point& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Point between(const Point& from, const Point& to) { return {(to.x - from.x) * 0.5f + from.x, (to.y - from.y) * 0.5f + from.y, (to.z - from.z) * 0.5f + from.z}; }
void put(Vector* to, const Point& p) { to->x = p.x; to->y = p.y; to->z = p.z; }
x87 square(float v) { return x87(v) * v; }
x87 length(const Point& p) { return std::sqrt(square(p.z) + square(p.y) + square(p.x)); }
float along(const Point& a, const Point& b) { return a.z * b.z + a.x * b.x + a.y * b.y; }
constexpr float kNearZero = 9.99999975e-06f;
constexpr float kFarthest = 3.40282347e+38f;
// A vector becomes one long; one without length becomes (1, 1, 1).
void make_unit(Vector* v) {
    const float l = float(std::sqrt(square(v->y) + square(v->z) + square(v->x)));
    if (!(0 >= l)) {
        const float k = 1 / l;
        v->x *= k;
        v->y *= k;
        v->z *= k;
        return;
    }
    const port::Temporary<Vector> ones;
    *ones = {1, 1, 1, 1};
    zge::normalize(v, &*ones);
}
}
x87 height_above(const Plane* p, const Vector* v) { return x87(p->z) * v->z + x87(p->y) * v->y + x87(p->x) * v->x + p->distance; }
void construct_plane(Plane* p, const Vector* on_it, const Vector* normal) {
    p->x = normal->x;
    p->y = normal->y;
    p->z = normal->z;
    p->distance = 0 - (on_it->y * normal->y + on_it->z * normal->z + on_it->x * normal->x);
}
x87 curve_length(const Vector* four, float precision) {
    const Point a = point(four[0]), b = point(four[1]), c = point(four[2]), d = point(four[3]);
    const auto far = [](const Point& p) { return std::sqrt(x87(p.z * p.z + p.y * p.y + p.x * p.x)); };
    const x87 last = std::sqrt((x87(d.y) - c.y) * (x87(d.y) - c.y) + (x87(d.z) - c.z) * (x87(d.z) - c.z) + (x87(d.x) - c.x) * (x87(d.x) - c.x));
    const x87 around = last + (far(b - a) + far(c - b));
    const x87 x = x87(d.x) - a.x, y = x87(d.y) - a.y, z = x87(d.z) - a.z;
    const x87 bend = around - std::sqrt(z * z + y * y + x * x);
    if (!(x87(precision) < bend * bend)) return around;
    const Point ab = between(a, b), bc = between(b, c), cd = between(c, d);
    const Point left = between(ab, bc), right = between(cd, bc), middle = between(left, right);
    struct Curve { Vector p[4]; };
    const port::Temporary<Curve> first, second;
    put(&first->p[0], a); put(&first->p[1], ab); put(&first->p[2], left); put(&first->p[3], middle);
    put(&second->p[0], middle); put(&second->p[1], right); put(&second->p[2], cd); put(&second->p[3], d);
    const float half = precision * 0.5f;
    const float one = float(curve_length(&first->p[0], half));
    return curve_length(&second->p[0], half) + one;
}
float nearest_on_curve(const Vector* f, uint32_t steps, const Vector* to, float* distance) {
    const float step = 1 / float(int32_t(steps));
    const Point goal = point(*to);
    Point from = point(f[0]);
    float at = 0, best_at = 0, best = kFarthest;
    for (uint32_t i = 0; i < steps; ++i) {
        Point end = point(f[3]);
        if (i < steps - 1) {
            const float t = at + step, rest = 1 - t, three = t * 3;
            const float c = rest * three * t, d = t * t * t, b = rest * rest * three, a = rest * rest * rest;
            end.x = f[1].x * b + f[2].x * c + f[0].x * a + f[3].x * d;
            end.y = f[1].y * b + f[2].y * c + f[3].y * d + f[0].y * a;
            end.z = f[1].z * b + f[2].z * c + f[3].z * d + f[0].z * a;
        }
        Point way = end - from;
        const float whole = float(length(way));
        if (whole > kNearZero) {
            const float k = 1 / whole;
            way = {way.x * k, way.y * k, way.z * k};
        }
        const auto on_way = [&](const Point& p) { return p.z * way.z + p.y * way.y + p.x * way.x; };
        Point gap = goal - end;
        float here;
        if (0 > on_way(gap)) {
            gap = goal - from;
            const float passed = on_way(gap);
            if (passed > 0) {
                gap = {(way.x * passed + from.x) - goal.x, (way.y * passed + from.y) - goal.y, (way.z * passed + from.z) - goal.z};
                here = passed / whole * step + at;
            } else here = at;
        } else here = at + step;
        const x87 far = length(gap);
        if (best > far) {
            best = float(far);
            best_at = here;
        }
        at += step;
        from = end;
    }
    if (distance) *distance = best;
    return best_at;
}
Matrix* look_at(Matrix* to, const Vector* from, const Vector* at, uint32_t) {
    Vector &right = to->row[0], &up = to->row[1], &front = to->row[2];
    put(&front, point(*at) - point(*from));
    const Point f{front.x, front.y, front.z};
    const x87 l = std::sqrt(square(f.x) + square(f.y) + square(f.z));
    if (!(0 >= float(l))) {
        const float k = 1 / float(l);
        front.x *= k;
        front.y *= k;
        front.z *= k;
    } else make_unit(&front);
    const Vector& above = old::world_up();
    right = {front.z * above.y - front.y * above.z, front.x * above.z - front.z * above.x, front.y * above.x - front.x * above.y, 0};
    const float w = float(std::sqrt(square(right.x) + square(right.y) + square(right.z)));
    if (!(0 >= w)) {
        const float k = 1 / w;
        right.x *= k;
        right.y *= k;
        right.z = k * right.z;
    } else make_unit(&right);
    up = {front.y * right.z - right.y * front.z, right.x * front.z - front.x * right.z, front.x * right.y - front.y * right.x, 0};
    std::memcpy(&to->row[3], from, 12);
    return to;
}
void closest_on_segment(Vector* to, const Vector* from, const Vector* until, const Vector* place) {
    const Point a = point(*from), b = point(*until), p = point(*place);
    const Point way = b - a;
    const float whole = float(length(way));
    const float k = 1 / whole;
    const Point d{k * way.x, k * way.y, k * way.z};
    const auto on_way = [&](const Point& v) { return v.z * d.z + v.x * d.x + v.y * d.y; };
    if (kNearZero > std::fabs(whole) || !(0 > on_way(a - p))) return put(to, a);
    const float left = on_way(b - p);
    put(to, left > 0 ? Point{b.x - d.x * left, b.y - d.y * left, b.z - d.z * left} : b);
}
void closest_between(const Vector* from, const Vector* until, const Vector* direction, const Vector* place, Vector* found) {
    const Point a = point(*from), b = point(*until), p = point(*place);
    Point d;
    if (direction) d = point(*direction);
    else {
        const Point way = b - a;
        const float whole = float(std::sqrt(square(way.z) + square(way.x) + square(way.y)));
        if (!(0 >= whole)) {
            const float k = 1 / whole;
            d = {k * way.x, k * way.y, way.z * k};
        } else {
            const port::Temporary<Vector> ones, unit;
            *ones = {1, 1, 1, 1};
            zge::normalize(&*unit, &*ones);
            d = point(*unit);
        }
    }
    if (!(0 > along(d, a - p))) return put(found, a);
    const float left = along(d, b - p);
    put(found, left > 0 ? Point{b.x - d.x * left, b.y - d.y * left, b.z - d.z * left} : b);
}
void set_path_precision(uint32_t v) { old::path_precision() = v; }
void reset_path_precision() { old::path_precision() = 0; }
void widen(Vector* box, const Vector* point) {
    const auto least = [](float a, float b) { return a < b ? a : b; };
    const auto most = [](float a, float b) { return a > b ? a : b; };
    for (float Vector::*c : {&Vector::x, &Vector::y, &Vector::z, &Vector::w}) box[0].*c = least(box[0].*c, point->*c);
    for (float Vector::*c : {&Vector::x, &Vector::y, &Vector::z, &Vector::w}) box[1].*c = most(box[1].*c, point->*c);
}
void box_around(Vector* box, const Vector* b) {
    put(&box[0], {b->x - b->w, b->y - b->w, b->z - b->w});
    put(&box[1], {b->x + b->w, b->y + b->w, b->z + b->w});
}
uint32_t project(const zge::Camera* camera, const Vector* seen, Vector* to) {
    if (camera->near > seen->z) {
        *to = {0, 0, 0, 0};
        return 0;
    }
    const port::Temporary<Vector> v;
    const_cast<Vector*>(seen)->w = 1;
    zge::library::transform(&*v, seen, old::projection(camera));
    const float k = 1 / v->w;
    *to = {0 - k * v->x, 0 - k * v->y, v->z, 0};
    return 1;
}
uint32_t put_on_screen(zge::Camera* camera, const Vector* place, Vector* to, int32_t unit) {
    camera->derived |= 1u << zge::Camera::View;
    const Matrix& m = camera->matrices[zge::Camera::View];
    const port::Temporary<Vector> seen;
    const float x = place->x, y = place->y, z = place->z;
    for (float Vector::*c : {&Vector::x, &Vector::y, &Vector::z, &Vector::w}) (*seen).*c = (m.row[0].*c * x + m.row[1].*c * y) + (m.row[2].*c * z + m.row[3].*c);
    const uint32_t result = project(camera, &*seen, to);
    if (unit == 1) {
        to->x = (to->x + 1) * 0.5f;
        to->y = (to->y + 1) * 0.5f;
    } else if (unit == 2) {
        const x87 half_wide = old::screen_width() >> 1, half_high = old::screen_height() >> 1;
        to->x = float((x87(to->x) + 1) * half_wide);
        to->y = float((x87(to->y) + 1) * half_high);
    }
    return result;
}
uint32_t read_place_of(void* object, Vector* to) {
    const auto* const p = port::virtual_call<const Vector*>(object, 13);
    if (!p) return 0;
    std::memcpy(to, p, 12);
    return 1;
}
} // namespace xmn::effects
