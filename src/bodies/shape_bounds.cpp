// The box around a shape at a place (slot 3 of each class). Every sum in the order of the original: with the 24 bits of the game's thread it decides
// about the last digits.
#include "bodies/shape.h"
#include "port/port.h"
#include "zge/rotations.h"
#include "zge/shape_file.h"
#include <cfloat>

namespace xmn::bodies {
using guest::ref;
using zge::x87;
namespace {
template <class T> const T& as(const Shape* s) { return *static_cast<const T*>(s); }
const float* f(const Vector& v) { return &v.x; }
float* f(Vector& v) { return &v.x; }
// Number k of a point taken through `t`, without its place: (z c2 + y c1) + x c0.
x87 turned(const Matrix& t, const Vector& v, int k) { return x87(v.z) * f(t.row[2])[k] + x87(v.y) * f(t.row[1])[k] + x87(v.x) * f(t.row[0])[k]; }
Vector placed(const Matrix& t, const Vector& v) {
    Vector p{};
    for (int k = 0; k < 3; ++k) f(p)[k] = float(turned(t, v, k) + f(t.row[3])[k]);
    return p;
}
// The two ends of a capsule or a cylinder. The original adds the parts of x in another order.
Vector end_of(const Matrix& t, const Vector& v) {
    Vector p = placed(t, v);
    p.x = float(x87(v.x) * t.row[0].x + x87(v.z) * t.row[2].x + x87(v.y) * t.row[1].x + t.row[3].x);
    return p;
}
// Lower and upper corner of two points, then moved out by `room`.
void around(const Vector& a, const Vector& b, const x87 (&room)[4], Box* to) {
    for (int k = 0; k < 4; ++k) {
        const float p = f(a)[k], q = f(b)[k];
        f(to->low)[k] = float((p < q ? p : q) - room[k]);
        f(to->high)[k] = float(room[k] + (p <= q ? q : p));
    }
}
// The box around a box of half sizes `half` turned by `t`, moved out by `room` (0x6d7040, 0x6d5920 before the place is added).
void turned_box(const Matrix& t, const Vector& half, float room, Box* to) {
    for (int k = 0; k < 4; ++k) {
        const float a = float(x87(half.x) * f(t.row[0])[k]), b = float(x87(half.y) * f(t.row[1])[k]), c = float(x87(half.z) * f(t.row[2])[k]);
        const x87 spread = zge::absolute(c) + room;
        f(to->high)[k] = float(spread + zge::absolute(b) + zge::absolute(a));
    }
    for (int k = 0; k < 4; ++k) f(to->low)[k] = -f(to->high)[k];
}
void box_bounds(const BoxShape& s, const Matrix& t, float tolerance, Box* to) {
    turned_box(t, s.half, float(x87(tolerance) + s.radius), to);
    for (int k = 0; k < 4; ++k) f(to->high)[k] = float(x87(f(to->high)[k]) + f(t.row[3])[k]);
    for (int k = 0; k < 4; ++k) f(to->low)[k] = float(x87(f(to->low)[k]) + f(t.row[3])[k]);
}
void points_bounds(const PointsShape& s, const Matrix& t, float tolerance, Box* to) {
    turned_box(t, s.half, float(x87(tolerance) + s.radius), to);
    for (int k = 0; k < 3; ++k) {
        const x87 middle = turned(t, s.centre, k) + f(t.row[3])[k];
        f(to->high)[k] = float(middle + f(to->high)[k]);
        f(to->low)[k] = float(middle + f(to->low)[k]);
    }
}
void cylinder_bounds(const CylinderShape& s, const Matrix& t, float tolerance, Box* to) {
    const Vector a = end_of(t, s.from), b = end_of(t, s.to);
    const float dx = float(x87(b.x) - a.x), dz = float(x87(b.z) - a.z), dw = float(x87(b.w) - a.w);
    const x87 dy = x87(b.y) - a.y;
    const x87 square = x87(dz) * dz + dy * dy + x87(dx) * dx;
    const x87 by = square != 0 ? 1.0f / zge::square_root(square) : x87(0.0f);
    const x87 nx = x87(dx) * by;
    const float ny = float(dy * by), nz = float(x87(dz) * by), nw = float(x87(dw) * by);
    constexpr float kOne = 1.01f;                          // so: a cylinder along an axis keeps a tenth of its width there
    const x87 sx = zge::square_root(kOne - nx * nx), sy = zge::square_root(kOne - x87(ny) * ny);
    const float sz = float(zge::square_root(kOne - x87(nz) * nz));
    const float width = s.width;
    const float wx = float(width * sx);
    const x87 wy = sy * width, wz = x87(sz) * width;
    const float ww = float(x87(nw) * width);
    const x87 round = x87(tolerance) + s.radius;
    const float stored = float(round);
    const float ex = float(round + wx), ey = float(wy + stored);
    const x87 room[4] = {ex, ey, wz + stored, x87(ww) + stored};
    around(a, b, room, to);
}
void mesh_bounds(const MeshShape& m, const Matrix& t, float tolerance, Box* to) {
    to->low = {FLT_MAX, FLT_MAX, FLT_MAX, 0};
    to->high = {-FLT_MAX, -FLT_MAX, -FLT_MAX, 0};
    for (int32_t i = 0; i < m.parts.count; ++i) {
        const MeshPart& part = m.parts[i];
        for (uint32_t n = 0; n < part.triangle_count; ++n) {
            const addr at = part.triangles + n * part.triangle_bytes;
            for (uint32_t k = 0; k < 3; ++k) {
                const uint32_t number = part.index_kind == 1 ? ref<uint16_t>(at + 2 * k) : ref<uint32_t>(at + 4 * k);
                const float* const v = guest::ptr<float>(part.points + number * part.point_bytes);
                const Vector scaled{float(x87(v[0]) * m.scale.x), float(x87(v[1]) * m.scale.y), float(x87(v[2]) * m.scale.z), 0};
                Vector p;
                zge::rotations::place(&p, &t, &scaled);
                for (int c = 0; c < 4; ++c) {
                    f(to->low)[c] = f(to->low)[c] < f(p)[c] ? f(to->low)[c] : f(p)[c];
                    f(to->high)[c] = f(to->high)[c] <= f(p)[c] ? f(p)[c] : f(to->high)[c];
                }
            }
        }
    }
    const x87 room = x87(tolerance) + m.radius;
    for (int c = 0; c < 4; ++c) f(to->low)[c] = float(f(to->low)[c] - room);
    for (int c = 0; c < 4; ++c) f(to->high)[c] = float(room + f(to->high)[c]);
}
void triangle_bounds(const TriangleShape& s, const Matrix& t, float tolerance, Box* to) {
    const float room = float(x87(tolerance) + s.radius);
    Vector p[3];
    for (int i = 0; i < 3; ++i) zge::rotations::place(&p[i], &t, &s.corners[i]);
    for (int k = 0; k < 4; ++k) {
        const float a = f(p[0])[k], b = f(p[1])[k], c = f(p[2])[k];
        const float low = b <= a ? b : a, high = a <= b ? b : a;
        const float least = c <= low ? c : low, most = c < high ? high : c;
        f(to->low)[k] = float(x87(least) - room);
        f(to->high)[k] = float(x87(room) + most);
    }
}
void list_bounds(const ListShape& s, const Matrix* place, float tolerance, Box* to) {
    bounds(s.items[0].shape.get(), place, tolerance, to);
    for (int32_t i = 1; i < s.items.count; ++i) {
        Box one;
        bounds(s.items[i].shape.get(), place, tolerance, &one);
        for (int k = 0; k < 4; ++k) {
            f(to->low)[k] = f(one.low)[k] <= f(to->low)[k] ? f(one.low)[k] : f(to->low)[k];
            f(to->high)[k] = f(to->high)[k] <= f(one.high)[k] ? f(one.high)[k] : f(to->high)[k];
        }
    }
}
void shifted_bounds(const ShiftedShape& s, const Matrix* place, float tolerance, Box* to) {
    bounds(s.inner.get(), place, tolerance, to);
    for (int k = 0; k < 3; ++k) {
        const x87 by = turned(*place, s.by, k);
        f(to->low)[k] = float(by + f(to->low)[k]);
        f(to->high)[k] = float(by + f(to->high)[k]);
    }
}
void inside_bounds(const Shape* inner, const Matrix* place, const Matrix& own, float tolerance, Box* to) {
    Matrix both;
    zge::rotations::multiply(&both, place, &own);
    bounds(inner, &both, tolerance, to);
}
// Questions that go to code of the program: place and box lie where it can address them.
template <class Ask> void in_program(const Matrix* place, Box* to, Ask ask) {
    struct Room { Matrix place; Box box; };
    const zge::AlignedTemporary<Room> room;
    room->place = *place;
    ask(&room->place, &room->box);
    *to = room->box;
}
} // namespace

void bounds(const Shape* s, const Matrix* place, float tolerance, Box* to) {
    const Kind kind = kind_of(s);
    switch (kind) {
    case Kind::Sphere: {
        const x87 room = x87(tolerance) + as<SphereShape>(s).radius;
        for (int k = 0; k < 4; ++k) f(to->low)[k] = float(f(place->row[3])[k] - room);
        for (int k = 0; k < 4; ++k) f(to->high)[k] = float(room + f(place->row[3])[k]);
        return;
    }
    case Kind::Box: return box_bounds(as<BoxShape>(s), *place, tolerance, to);
    case Kind::Capsule: {
        const auto& c = as<CapsuleShape>(s);
        const x87 r = x87(tolerance) + c.radius;
        const x87 room[4] = {r, r, r, r};
        return around(end_of(*place, c.from), end_of(*place, c.to), room, to);
    }
    case Kind::Cylinder: return cylinder_bounds(as<CylinderShape>(s), *place, tolerance, to);
    case Kind::Points: return points_bounds(as<PointsShape>(s), *place, tolerance, to);
    case Kind::Shifted: return shifted_bounds(as<ShiftedShape>(s), place, tolerance, to);
    case Kind::Placed: return inside_bounds(as<PlacedShape>(s).inner.get(), place, as<PlacedShape>(s).place, tolerance, to);
    case Kind::Transform: return inside_bounds(as<TransformShape>(s).inner.get(), place, as<TransformShape>(s).place, tolerance, to);
    case Kind::Triangle: return triangle_bounds(as<TriangleShape>(s), *place, tolerance, to);
    case Kind::Tree: return bounds(as<TreeShape>(s).inner.get(), place, tolerance, to);
    case Kind::Trigger: return bounds(as<TriggerShape>(s).inner.get(), place, tolerance, to);
    case Kind::List:
    case Kind::Mesh:
        // A mirrored one hands out mirrored children (0x4c1970, the game's).
        if (mirrored(s))
            return in_program(place, to, [&](const Matrix* at, Box* box) {
                zge::box_of_children(reinterpret_cast<const zge::Shape*>(s), at, tolerance, reinterpret_cast<zge::PhysicsBox*>(box));
            });
        if (kind == Kind::List) return list_bounds(as<ListShape>(s), place, tolerance, to);
        return mesh_bounds(as<MeshShape>(s), *place, tolerance, to);
    case Kind::Unknown:
        return in_program(place, to, [&](const Matrix* at, Box* box) { port::virtual_call<void>(const_cast<Shape*>(s), 3, at, tolerance, box); });
    }
}
} // namespace xmn::bodies
