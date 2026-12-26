#include "havok/shapes.h"
#include "havok/objects.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace xmn::havok {
using namespace physics;
namespace {
Vec3 mirrored(Vec3 v, bool mirror) { return mirror ? Vec3{-v.x, v.y, v.z} : v; }

} // namespace

// hkTransform: three columns of the rotation, then the place, 16 bytes each. A mirrored one is M * T * M with M = (-1, 1, 1).
Place place(addr t, bool mirror) {
    float m[3][3];                                         // [column][row]
    for (uint32_t c = 0; c < 3; ++c) for (uint32_t r = 0; r < 3; ++r) m[c][r] = ref<float>(t + 16 * c + 4 * r) * (mirror && (c == 0) != (r == 0) ? -1 : 1);
    const float w = std::sqrt(std::max(0.f, 1 + m[0][0] + m[1][1] + m[2][2])) / 2, x = std::sqrt(std::max(0.f, 1 + m[0][0] - m[1][1] - m[2][2])) / 2,
                y = std::sqrt(std::max(0.f, 1 - m[0][0] + m[1][1] - m[2][2])) / 2, z = std::sqrt(std::max(0.f, 1 - m[0][0] - m[1][1] + m[2][2])) / 2;
    Quat q;
    if (const float most = std::max({w, x, y, z}); most == w) q = {(m[1][2] - m[2][1]) / (4 * w), (m[2][0] - m[0][2]) / (4 * w), (m[0][1] - m[1][0]) / (4 * w), w};
    else if (most == x) q = {x, (m[0][1] + m[1][0]) / (4 * x), (m[2][0] + m[0][2]) / (4 * x), (m[1][2] - m[2][1]) / (4 * x)};
    else if (most == y) q = {(m[0][1] + m[1][0]) / (4 * y), y, (m[1][2] + m[2][1]) / (4 * y), (m[2][0] - m[0][2]) / (4 * y)};
    else q = {(m[2][0] + m[0][2]) / (4 * z), (m[1][2] + m[2][1]) / (4 * z), z, (m[0][1] - m[1][0]) / (4 * z)};
    return {mirrored(vec(t + 48), mirror), q};
}

// The number of a triangle is the one of Havok: the part of the mesh in the upper bits.
ShapeRef Shapes::mesh(addr s, bool mirror) {
    std::vector<Vec3> points;
    std::vector<Triangle> faces;
    const Vec3 scale = vec(s + 0x10);
    const uint32_t bits = ref<uint8_t>(s + 0x20);
    // The game uses the mesh that it draws. Its last triangles can be for the eye only: Havok's tree does not know them, and they have no entry
    // in the table of materials, one address for each solid triangle with the size in bytes in front (built by 0x450530).
    const addr materials = ref<addr>(s + 8);
    const uint32_t solid = materials && ref<uint32_t>(s + 0x28) == 1 ? ref<uint32_t>(materials - 4) / 4 - 1 : ~0u;
    for (uint32_t i = 0; i < ref<uint32_t>(s + 0x28); ++i) {
        const addr part = ref<addr>(s + 0x24) + 0x30 * i, first = ref<addr>(part), stride = ref<uint32_t>(part + 4),
                   index = ref<addr>(part + 0xc), step = ref<uint32_t>(part + 0x14);
        const bool small = ref<uint8_t>(part + 0x10) == 1;
        for (uint32_t t = 0; t < std::min(ref<uint32_t>(part + 0x18), solid); ++t) {
            for (uint32_t k = 0; k < 3; ++k) {
                const uint32_t n = small ? ref<uint16_t>(index + t * step + 2 * k) : ref<uint32_t>(index + t * step + 4 * k);
                const Vec3 p = vec(first + n * stride);
                points.push_back(mirrored({p.x * scale.x, p.y * scale.y, p.z * scale.z}, mirror));
            }
            const auto n = uint32_t(points.size());
            faces.push_back({n - 3, n - 2, n - 1, bits ? i << (32 - bits) | t : t});
        }
    }
    triangles += uint32_t(faces.size());
    return physics::mesh(points, faces);
}
ShapeRef Shapes::build(addr s, bool mirror) {
    const float radius = ref<float>(s + 0xc);
    switch (const addr table = ref<addr>(s); table) {
    case 0x7fe7b4: case 0x7f0fc4: return sphere(radius);
    case 0x7fe77c: case 0x7f1194: { const Vec3 h = vec(s + 0x10); return box({h.x + radius, h.y + radius, h.z + radius}); }
    case 0x7fe744: mirror = true; [[fallthrough]];
    case 0x7f1230: return capsule(mirrored(vec(s + 0x10), mirror), mirrored(vec(s + 0x20), mirror), radius);
    case 0x7fe70c: mirror = true; [[fallthrough]];
    case 0x7f13d8: {                                   // the outer surface is `radius` outside of the stored one, on the ends too
        Vec3 a = vec(s + 0x20), b = vec(s + 0x30);
        const float length = std::hypot(b.x - a.x, b.y - a.y, b.z - a.z), f = length > 0 ? radius / length : 0;
        const Vec3 d{(b.x - a.x) * f, (b.y - a.y) * f, (b.z - a.z) * f};
        a = {a.x - d.x, a.y - d.y, a.z - d.z}, b = {b.x + d.x, b.y + d.y, b.z + d.z};
        return cylinder(mirrored(a, mirror), mirrored(b, mirror), ref<float>(s + 0x10) + radius);
    }
    case 0x7fe6d4: mirror = true; [[fallthrough]];
    case 0x7f0ef8: {                                   // points in blocks of four: x x x x y y y y z z z z
        std::vector<Vec3> points;
        for (uint32_t i = 0; i < ref<uint32_t>(s + 0x3c); ++i) {
            const addr p = ref<addr>(s + 0x30) + i / 4 * 0x30 + i % 4 * 4;
            points.push_back(mirrored({ref<float>(p), ref<float>(p + 16), ref<float>(p + 32)}, mirror));
        }
        return convex(points);
    }
    case 0x7fe69c: mirror = true; [[fallthrough]];
    case 0x7f130c: return placed(get(ref<addr>(s + 0x10), mirror), {mirrored(vec(s + 0x20), mirror), {}});
    case 0x7fe664: mirror = true; [[fallthrough]];
    case 0x7f129c: return placed(get(ref<addr>(s + 0x10), mirror), place(s + 0x20, mirror));
    case 0x7f1034: return placed(get(ref<addr>(s + 0xc), mirror), place(s + 0x20, mirror));
    case 0x800348: mirror = true; [[fallthrough]];
    case 0x7f1480: {
        std::vector<ShapeRef> parts;
        for (uint32_t i = 0; i < ref<uint32_t>(s + 0x14); ++i) parts.push_back(get(ref<addr>(ref<addr>(s + 0x10) + 8 * i), mirror));
        return together(parts);
    }
    case 0x800310: mirror = true; [[fallthrough]];
    case 0x7f14dc: return mesh(s, mirror);
    case 0x80037c: mirror = true; [[fallthrough]];
    case 0x7f1594: return get(ref<addr>(s + 0xc), mirror);
    case 0x7b9c30: return nullptr;                         // a trigger in a box around it: tells who comes and goes, and nothing hits it
    default: ++unknown[table]; return nullptr;
    }
}
ShapeRef Shapes::get(addr s, bool mirror) {
    const auto [at, fresh] = known_.try_emplace({s, mirror});
    if (!fresh) if (auto made = at->second.lock()) return made;
    auto made = build(s, mirror);
    known_[{s, mirror}] = made;
    return made;
}

float Shapes::skin(addr s) {
    for (int depth = 0; s && depth < 8; ++depth) switch (ref<addr>(s)) {
    case 0x800310: case 0x7f14dc: return ref<float>(s + 0x30);
    case 0x7fe6d4: case 0x7f0ef8: return ref<float>(s + 0xc); // a ray hits the stored faces, a shape stops this far in front of them
    case 0x800348: case 0x7f1480: {                          // a list whose parts agree
        const uint32_t count = ref<uint32_t>(s + 0x14);
        const float first = count ? skin(ref<addr>(ref<addr>(s + 0x10))) : 0;
        for (uint32_t i = 1; i < count; ++i) if (skin(ref<addr>(ref<addr>(s + 0x10) + 8 * i)) != first) return 0;
        return first;
    }
    case 0x80037c: case 0x7f1594: case 0x7f1034: s = ref<addr>(s + 0xc); break;
    case 0x7fe69c: case 0x7f130c: case 0x7fe664: case 0x7f129c: s = ref<addr>(s + 0x10); break;
    default: return 0;
    }
    return 0;
}

uint64_t Shapes::mark(addr s) {
    uint64_t h = 0xcbf29ce484222325;
    const auto add = [&](const void* p, size_t bytes) {
        for (size_t i = 0; i + 8 <= bytes; i += 8) { uint64_t w; std::memcpy(&w, static_cast<const char*>(p) + i, 8); h = (h ^ w) * 0x100000001b3; h ^= h >> 29; }
    };
    for (int depth = 0; s && depth < 8; ++depth) {
        const addr table = ref<addr>(s);
        h = (h ^ table) * 0x100000001b3;
        switch (table) {
        case 0x7fe7b4: case 0x7f0fc4: add(guest::ptr(s + 8), 8); return h;
        case 0x7fe77c: case 0x7f1194: add(guest::ptr(s + 8), 0x18); return h;
        case 0x7fe69c: case 0x7f130c: add(guest::ptr(s + 0x10), 0x20); s = ref<addr>(s + 0x10); break;
        case 0x7fe664: case 0x7f129c: add(guest::ptr(s + 0x10), 0x50); s = ref<addr>(s + 0x10); break;
        case 0x7f1034: add(guest::ptr(s + 0x20), 0x40); s = ref<addr>(s + 0xc); break;
        case 0x80037c: case 0x7f1594: s = ref<addr>(s + 0xc); break;
        case 0x800348: case 0x7f1480: add(guest::ptr(s + 0x10), 8); return h;
        default: add(guest::ptr(s + 8), 0x38); return h; // capsule, cylinder, convex body and mesh: sizes and addresses
        }
    }
    return h;
}
} // namespace xmn::havok
