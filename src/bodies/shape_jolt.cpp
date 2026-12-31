// The Jolt counterpart of a shape of ours, and a ray against one shape alone.
#include "bodies/shape.h"
#include "zge/rotations.h"
#include <cmath>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace xmn::bodies {
namespace {
using physics::Place, physics::ShapeRef, physics::Vec3;
template <class T> const T& as(const Shape* s) { return *static_cast<const T*>(s); }
Vec3 point(const Vector& v, bool mirror) { return {mirror ? -v.x : v.x, v.y, v.z}; }
// A matrix of the physics: the rows are its axes, row 3 the place. Mirrored: M * T * M with M = (-1, 1, 1).
Place place_of(Matrix t, bool mirror) {
    if (mirror) {
        for (int column = 0; column < 4; ++column)
            for (int row = 0; row < 3; ++row)
                if ((column == 0) != (row == 0)) (&t.row[column].x)[row] *= -1.0f;
    }
    Quaternion q;
    zge::rotations::turn_of(&q, &t);
    return {point(t.row[3], false), {q.x, q.y, q.z, q.w}};
}
ShapeRef build(const Shape*, bool mirror, bool in_tree);
// in_tree: only the triangles that the original's tree finds.
ShapeRef mesh(const MeshShape& m, bool mirror, bool in_tree) {
    std::vector<Vec3> points;
    std::vector<physics::Triangle> faces;
    const uint32_t bits = m.material_bits;
    const uint32_t solid = in_tree ? solid_triangles(&m) : ~0u;
    for (uint32_t key = first_key(&m); key != kNoKey; key = next_key(&m, key)) {
        const uint32_t part = key >> ((32 - bits) & 31), triangle = 0xffffffffu >> (bits & 31) & key;
        if (triangle >= solid) continue;
        TriangleShape corners;
        child(&m, key, &corners);
        for (const Vector& c : corners.corners) points.push_back(point(c, mirror));
        const auto n = uint32_t(points.size());
        faces.push_back({n - 3, n - 2, n - 1, part << ((32 - bits) & 31) | triangle});
    }
    return physics::mesh(points, faces);
}
// mirror: the data is to be turned round in x. The classes of the game that turn round hold their own data turned already (a ray comes to them
// unturned); only the containers (mesh, list, tree) hold the data as it was, and their children are turned round with them.
ShapeRef build(const Shape* s, bool mirror, bool in_tree) {
    const Kind kind = kind_of(s);
    const bool turned = mirrored(s), container = kind == Kind::Mesh || kind == Kind::List || kind == Kind::Tree;
    const bool inner = turned || mirror;                   // of the children
    if (turned) mirror = container;
    switch (kind) {
    case Kind::Sphere: return physics::sphere(as<SphereShape>(s).radius);
    case Kind::Box: {
        const auto& b = as<BoxShape>(s);
        return physics::box({b.half.x + b.radius, b.half.y + b.radius, b.half.z + b.radius});
    }
    case Kind::Capsule: {
        const auto& c = as<CapsuleShape>(s);
        return physics::capsule(point(c.from, mirror), point(c.to, mirror), c.radius);
    }
    case Kind::Cylinder: {                                 // the outer surface is `radius` outside of the stored one, on the ends too
        const auto& c = as<CylinderShape>(s);
        Vec3 a = point(c.from, mirror), b = point(c.to, mirror);
        const float length = std::hypot(b.x - a.x, b.y - a.y, b.z - a.z), by = length > 0 ? c.radius / length : 0;
        const Vec3 d{(b.x - a.x) * by, (b.y - a.y) * by, (b.z - a.z) * by};
        return physics::cylinder({a.x - d.x, a.y - d.y, a.z - d.z}, {b.x + d.x, b.y + d.y, b.z + d.z}, c.width + c.radius);
    }
    case Kind::Points: {
        const auto& p = as<PointsShape>(s);
        std::vector<Vec3> points(p.count);
        for (uint32_t i = 0; i < p.count; ++i) {
            const PointBlock& b = p.blocks[int32_t(i / 4)];
            points[i] = point({b.x[i % 4], b.y[i % 4], b.z[i % 4], 0}, mirror);
        }
        return physics::convex(points);
    }
    case Kind::Shifted: return physics::placed(build(as<ShiftedShape>(s).inner.get(), inner, in_tree), {point(as<ShiftedShape>(s).by, mirror), {}});
    case Kind::Placed: return physics::placed(build(as<PlacedShape>(s).inner.get(), inner, in_tree), place_of(as<PlacedShape>(s).place, mirror));
    case Kind::Transform: return physics::placed(build(as<TransformShape>(s).inner.get(), inner, in_tree), place_of(as<TransformShape>(s).place, mirror));
    case Kind::List: {
        std::vector<ShapeRef> parts;
        for (const ListItem& item : as<ListShape>(s).items) parts.push_back(build(item.shape.get(), inner, in_tree));
        return physics::together(parts);
    }
    case Kind::Mesh: return mesh(as<MeshShape>(s), inner, in_tree);
    case Kind::Tree: return build(as<TreeShape>(s).inner.get(), inner, true);
    case Kind::Triangle: {
        const auto& t = as<TriangleShape>(s);
        const Vec3 points[3] = {point(t.corners[0], mirror), point(t.corners[1], mirror), point(t.corners[2], mirror)};
        const physics::Triangle face{0, 1, 2, 0};
        return physics::mesh(points, {&face, 1});
    }
    case Kind::Trigger:                                    // tells who comes and goes, and nothing hits it
    case Kind::Unknown: return nullptr;
    }
    return nullptr;
}
// Meshes, lists, trees and convex points are dear to build. What they are built from: the object itself, but not the count of its users.
uint64_t mark(const Shape* s) {
    uint64_t h = 0xcbf29ce484222325;
    const auto add = [&](const Shape* one) {
        const char* const bytes = reinterpret_cast<const char*>(one);
        for (size_t i = 8; i + 4 <= one->bytes; i += 4) {
            uint32_t word;
            std::memcpy(&word, bytes + i, 4);
            h = (h ^ word) * 0x100000001b3;
        }
        h = (h ^ one->table) * 0x100000001b3;
    };
    add(s);
    if (kind_of(s) == Kind::Tree) add(as<TreeShape>(s).inner.get());
    return h;
}
struct Made { uint64_t mark; ShapeRef shape; };
std::unordered_map<addr, Made> g_made;
std::mutex g_lock;
} // namespace

ShapeRef counterpart(const Shape* s) {
    const Kind kind = kind_of(s);
    const bool dear = s->bytes && (kind == Kind::Mesh || kind == Kind::List || kind == Kind::Tree || kind == Kind::Points);
    if (!dear) return build(s, false, false);
    const uint64_t now = mark(s);
    const std::lock_guard guard(g_lock);
    Made& made = g_made[guest::to_guest(s)];
    if (!made.shape || made.mark != now) made = {now, build(s, false, false)};
    return made.shape;
}
void forget_counterpart(const Shape* s) {
    const std::lock_guard guard(g_lock);
    g_made.erase(guest::to_guest(s));
}
namespace {
// A ray against a triangle, by the original's arithmetic (0x6d9f60): it takes a place a ten thousandth of the triangle's area outside an edge, where
// Jolt would not. The normal looks to where the ray comes from.
std::optional<RayHit> triangle_ray(const TriangleShape& t, const Vector& from, const Vector& to) {
    const Vector &a = t.corners[0], &b = t.corners[1], &c = t.corners[2];
    const Vector u{b.x - a.x, b.y - a.y, b.z - a.z, 0}, v{c.x - a.x, c.y - a.y, c.z - a.z, 0};
    const float x = v.z * u.y - v.y * u.z, y = u.z * v.x - v.z * u.x, z = v.y * u.x - u.y * v.x;
    const float plane = y * a.y + x * a.x + z * a.z;
    const float before = (y * from.y + z * from.z + x * from.x) - plane, after = (x * to.x + y * to.y + z * to.z) - plane;
    if (!(after * before < 0 || (before == 0 && after != 0))) return std::nullopt;
    const float fraction = before / (before - after), rest = 1.0f - fraction;
    const float least = (z * z + x * x + y * y) * -9.999999747378752e-05f;
    const float px = rest * from.x + fraction * to.x, py = rest * from.y + fraction * to.y, pz = rest * from.z + fraction * to.z;
    const float ax = a.x - px, ay = a.y - py, az = a.z - pz, bx = b.x - px, by = b.y - py, bz = b.z - pz, cx = c.x - px, cy = c.y - py, cz = c.z - pz;
    if (!(least <= (by * ax - ay * bx) * z + (bz * ay - by * az) * x + (az * bx - bz * ax) * y)) return std::nullopt;
    if (!(least <= (cy * bx - by * cx) * z + (cz * by - cy * bz) * x + (bz * cx - cz * bx) * y)) return std::nullopt;
    if (!(least <= (ay * cx - cy * ax) * z + (cy * az - cz * ay) * x + (cz * ax - az * cx) * y)) return std::nullopt;
    const float side = before <= 0 ? -1.0f : 1.0f, nx = side * x, ny = side * y, nz = side * z;
    const float square = nz * nz + ny * ny + nx * nx, scale = square == 0 ? 0 : 1.0f / std::sqrt(square);
    return RayHit{fraction, {scale * nx, scale * ny, scale * nz, 0}, physics::kNoPart};
}
} // namespace

std::optional<RayHit> cast_ray(const Shape* s, const Vector& from, const Vector& to) {
    if (kind_of(s) == Kind::Triangle) return triangle_ray(as<TriangleShape>(s), from, to);
    const auto hit = physics::cast_ray(counterpart(s), {from.x, from.y, from.z}, {to.x, to.y, to.z});
    if (!hit) return std::nullopt;
    return RayHit{hit->fraction, {hit->normal.x, hit->normal.y, hit->normal.z, 0}, hit->part};
}
float margin(const Shape* s) {
    switch (kind_of(s)) {
    case Kind::Mesh: return as<MeshShape>(s).radius;
    case Kind::Points: return as<PointsShape>(s).radius;
    case Kind::Tree: return margin(as<TreeShape>(s).inner.get());
    case Kind::Shifted: return margin(as<ShiftedShape>(s).inner.get());
    case Kind::Placed: return margin(as<PlacedShape>(s).inner.get());
    case Kind::Transform: return margin(as<TransformShape>(s).inner.get());
    case Kind::List: {                                     // a list whose parts agree
        const auto& items = as<ListShape>(s).items;
        const float first = items.count ? margin(items[0].shape.get()) : 0;
        for (const ListItem& item : items)
            if (margin(item.shape.get()) != first) return 0;
        return first;
    }
    default: return 0;
    }
}
} // namespace xmn::bodies
