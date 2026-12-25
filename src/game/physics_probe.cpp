// Asks Havok and Jolt the same questions about the same level, to know how far the replacement deviates. Goes when Havok goes.
//   XMN_PHYSICS_PROBE=FILE         one line per probe, and the worst answers
//   XMN_PHYSICS_PROBE_EVERY=600    steps between two probes
// Its own questions go through the memory of the game, so a mission may take another course than its recording. docs/physics.md has results.
#include "game/internal.h"
#include "physics/physics.h"
#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdlib>
#include <format>
#include <fstream>
#include <map>
#include <random>

namespace xmn::game {
namespace {
namespace ph = physics;
using guest::addr;
ph::Vec3 vec(addr a) { return {global<float>(a), global<float>(a + 4), global<float>(a + 8)}; }
ph::Vec3 mirrored(ph::Vec3 v, bool mirror) { return mirror ? ph::Vec3{-v.x, v.y, v.z} : v; }

// hkTransform: three columns of the rotation, then the place, 16 bytes each. A mirrored one is M * T * M with M = (-1, 1, 1).
ph::Place place(addr t, bool mirror = false) {
    float m[3][3];                                         // [column][row]
    for (uint32_t c = 0; c < 3; ++c) for (uint32_t r = 0; r < 3; ++r) m[c][r] = global<float>(t + 16 * c + 4 * r) * (mirror && (c == 0) != (r == 0) ? -1 : 1);
    const float w = std::sqrt(std::max(0.f, 1 + m[0][0] + m[1][1] + m[2][2])) / 2, x = std::sqrt(std::max(0.f, 1 + m[0][0] - m[1][1] - m[2][2])) / 2,
                y = std::sqrt(std::max(0.f, 1 - m[0][0] + m[1][1] - m[2][2])) / 2, z = std::sqrt(std::max(0.f, 1 - m[0][0] - m[1][1] + m[2][2])) / 2;
    ph::Quat q;
    if (const float most = std::max({w, x, y, z}); most == w) q = {(m[1][2] - m[2][1]) / (4 * w), (m[2][0] - m[0][2]) / (4 * w), (m[0][1] - m[1][0]) / (4 * w), w};
    else if (most == x) q = {x, (m[0][1] + m[1][0]) / (4 * x), (m[2][0] + m[0][2]) / (4 * x), (m[1][2] - m[2][1]) / (4 * x)};
    else if (most == y) q = {(m[0][1] + m[1][0]) / (4 * y), y, (m[1][2] + m[2][1]) / (4 * y), (m[2][0] - m[0][2]) / (4 * y)};
    else q = {(m[2][0] + m[0][2]) / (4 * z), (m[1][2] + m[2][1]) / (4 * z), z, (m[0][1] - m[1][0]) / (4 * z)};
    return {mirrored(vec(t + 48), mirror), q};
}

// Builds shapes from Havok's objects. The classes of the game with "Mirrored" in their name hold the unchanged data of a part of the level
// that stands mirrored in x.
class Shapes {
    std::map<std::pair<addr, bool>, ph::ShapeRef> known_;
    ph::ShapeRef mesh(addr s, bool mirror) {
        std::vector<ph::Vec3> points;
        std::vector<ph::Triangle> faces;
        const ph::Vec3 scale = vec(s + 0x10);
        for (uint32_t i = 0; i < global<uint32_t>(s + 0x28); ++i) {
            const addr part = global<addr>(s + 0x24) + 0x30 * i, first = global<addr>(part), stride = global<uint32_t>(part + 4),
                       index = global<addr>(part + 0xc), step = global<uint32_t>(part + 0x14);
            const bool small = global<uint8_t>(part + 0x10) == 1;
            for (uint32_t t = 0; t < global<uint32_t>(part + 0x18); ++t) {
                for (uint32_t k = 0; k < 3; ++k) {
                    const uint32_t n = small ? global<uint16_t>(index + t * step + 2 * k) : global<uint32_t>(index + t * step + 4 * k);
                    const ph::Vec3 p = vec(first + n * stride);
                    points.push_back(mirrored({p.x * scale.x, p.y * scale.y, p.z * scale.z}, mirror));
                }
                const auto n = uint32_t(points.size());
                faces.push_back({n - 3, n - 2, n - 1, i});
            }
        }
        triangles += uint32_t(faces.size());
        return ph::mesh(points, faces);
    }
    ph::ShapeRef build(addr s, bool mirror) {
        const float radius = global<float>(s + 0xc);
        switch (const addr table = global<addr>(s); table) {
        case 0x7fe7b4: case 0x7f0fc4: return ph::sphere(radius);
        case 0x7fe77c: case 0x7f1194: { const ph::Vec3 h = vec(s + 0x10); return ph::box({h.x + radius, h.y + radius, h.z + radius}); }
        case 0x7fe744: mirror = true; [[fallthrough]];
        case 0x7f1230: return ph::capsule(mirrored(vec(s + 0x10), mirror), mirrored(vec(s + 0x20), mirror), radius);
        case 0x7fe70c: mirror = true; [[fallthrough]];
        case 0x7f13d8: {                                   // the outer surface is `radius` outside of the stored one, on the ends too
            ph::Vec3 a = vec(s + 0x20), b = vec(s + 0x30);
            const float length = std::hypot(b.x - a.x, b.y - a.y, b.z - a.z), f = length > 0 ? radius / length : 0;
            const ph::Vec3 d{(b.x - a.x) * f, (b.y - a.y) * f, (b.z - a.z) * f};
            a = {a.x - d.x, a.y - d.y, a.z - d.z}, b = {b.x + d.x, b.y + d.y, b.z + d.z};
            return ph::cylinder(mirrored(a, mirror), mirrored(b, mirror), global<float>(s + 0x10) + radius);
        }
        case 0x7fe6d4: mirror = true; [[fallthrough]];
        case 0x7f0ef8: {                                   // points in blocks of four: x x x x y y y y z z z z
            std::vector<ph::Vec3> points;
            for (uint32_t i = 0; i < global<uint32_t>(s + 0x3c); ++i) {
                const addr p = global<addr>(s + 0x30) + i / 4 * 0x30 + i % 4 * 4;
                points.push_back(mirrored({global<float>(p), global<float>(p + 16), global<float>(p + 32)}, mirror));
            }
            return ph::convex(points);
        }
        case 0x7fe69c: mirror = true; [[fallthrough]];
        case 0x7f130c: return ph::placed(get(global<addr>(s + 0x10), mirror), {mirrored(vec(s + 0x20), mirror), {}});
        case 0x7fe664: mirror = true; [[fallthrough]];
        case 0x7f129c: return ph::placed(get(global<addr>(s + 0x10), mirror), place(s + 0x20, mirror));
        case 0x7f1034: return ph::placed(get(global<addr>(s + 0xc), mirror), place(s + 0x20, mirror));
        case 0x800348: mirror = true; [[fallthrough]];
        case 0x7f1480: {
            std::vector<ph::ShapeRef> parts;
            for (uint32_t i = 0; i < global<uint32_t>(s + 0x14); ++i) parts.push_back(get(global<addr>(global<addr>(s + 0x10) + 8 * i), mirror));
            return ph::together(parts);
        }
        case 0x800310: mirror = true; [[fallthrough]];
        case 0x7f14dc: return mesh(s, mirror);
        case 0x80037c: mirror = true; [[fallthrough]];
        case 0x7f1594: return get(global<addr>(s + 0xc), mirror);
        default: ++unknown[table]; return nullptr;
        }
    }
public:
    uint32_t triangles = 0;
    std::map<addr, uint32_t> unknown;
    ph::ShapeRef get(addr s, bool mirror = false) {
        const auto [at, fresh] = known_.try_emplace({s, mirror});
        if (fresh) { auto made = build(s, mirror); known_[{s, mirror}] = made; return made; }
        return at->second;
    }
};

ph::Filter filter(uint32_t f) { return {uint8_t(f & 31), uint16_t(f >> 16), uint8_t(f >> 5 & 31), uint8_t(f >> 10 & 31)}; }
struct Answer { float fraction = 1; ph::Vec3 normal; addr body = 0; };
Answer ask_havok(addr world, ph::Vec3 from, ph::Vec3 to, uint32_t layer) {
    struct Ray { float from[4], to[4]; uint32_t shape_filter, filter, unused[2]; };
    static const addr ray = guest::alloc(sizeof(Ray)), hits = guest::alloc(0x1a0);
    global<Ray>(ray) = {{from.x, from.y, from.z, 0}, {to.x, to.y, to.z, 0}, 0, layer, {}};
    guest::thiscall(0x52c180, hits);                       // hkAllRayHitCollector, 0x30 for each hit
    guest::thiscall(0x6f5f20, world, {ray, hits});
    Answer best;
    for (uint32_t i = 0; i < global<uint32_t>(hits + 0x14); ++i)
        if (const addr h = global<addr>(hits + 0x10) + 0x30 * i; global<float>(h + 0x14) < best.fraction) best = {global<float>(h + 0x14), vec(h), global<addr>(h + 0x20)};
    guest::thiscall(0x52c1f0, hits);
    return best;
}

void probe(std::ostream& out) {
    const addr havok = global<addr>(0x4aaf3a0), camera = global<addr>(at::camera), player = guest::call(0x5cd600, {0});
    const addr feet = player ? guest::thiscall(global<addr>(global<addr>(player) + 0x34), player) : 0;
    if (!havok || !feet || !camera) return;
    const auto begin = std::chrono::steady_clock::now();

    // Everything the world holds: slot 10 of its broad phase finds all pairs of the box with what is in it.
    static const addr query = guest::alloc(0x30);
    constexpr float kFar = 1e5f;
    for (uint32_t i = 0; i < 4; ++i) global<float>(query + 4 * i) = -kFar, global<float>(query + 16 + 4 * i) = kFar;
    global<addr>(query + 0x20) = 0, global<uint32_t>(query + 0x24) = 0, global<uint32_t>(query + 0x28) = 0x80000000;
    const addr phase = global<addr>(havok + 0x64);
    guest::thiscall(global<addr>(global<addr>(phase) + 40), phase, {query, query + 0x20});
    const addr pairs = global<addr>(query + 0x20);
    const uint32_t count = global<uint32_t>(query + 0x24);

    ph::World world({});
    for (uint32_t a = 0; a < 32; ++a) for (uint32_t b = 0; b < 32; ++b)
        world.set_touching(uint8_t(a), uint8_t(b), global<uint32_t>(global<addr>(0x4aaf3a4) + 0x1c + 4 * a) >> b & 1);
    Shapes shapes;
    uint32_t bodies = 0, phantoms = 0, without = 0;
    std::map<ph::BodyId, addr> names;
    for (uint32_t i = 0; i < count; ++i) {
        const addr handle = global<addr>(pairs + 8 * i + 4), thing = handle - 0x14, kind = global<uint8_t>(handle + 4);
        if (kind != 1 && kind != 2) continue;
        ++(kind == 1 ? bodies : phantoms);
        const addr shape = global<addr>(thing);
        const ph::ShapeRef made = shape ? shapes.get(shape) : nullptr;
        if (!made) { ++without; continue; }
        // All of them Moved: a thing that never moves would not touch another one of its kind, and the rays shall see the layers only.
        const ph::BodyId id = world.add({.shape = made, .place = place(global<addr>(thing + 8)), .motion = ph::Motion::Moved, .filter = filter(global<uint32_t>(handle + 8)), .owner = thing});
        if (id != ph::kNoBody) names[id] = thing; else ++without;
    }
    if (!(global<uint32_t>(query + 0x28) & 0x80000000)) guest::thiscall(global<addr>(global<addr>(global<addr>(0x9b1660)) + 20), global<addr>(0x9b1660), {pairs, (global<uint32_t>(query + 0x28) & 0x3fffffff) * 8, 0x14});
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();

    std::mt19937 random{uint32_t(step())};
    const auto number = [&](float least, float most) { return least + (most - least) * float(random() >> 8) / float(1 << 24); };
    const ph::Vec3 centre = vec(feet);
    constexpr uint32_t kRays = 2000;
    uint32_t both = 0, neither = 0, only_havok = 0, only_jolt = 0, other_body = 0, turned = 0;
    std::vector<float> off;
    std::vector<std::pair<float, std::string>> worst;
    for (uint32_t i = 0; i < kRays; ++i) {
        const bool down = i % 4 == 0;
        const ph::Vec3 from{centre.x + number(-12, 12), centre.y + number(0.2f, down ? 6.f : 3.f), centre.z + number(-12, 12)};
        const ph::Vec3 to = down ? ph::Vec3{from.x, from.y - 30, from.z} : ph::Vec3{from.x + number(-30, 30), from.y + number(-10, 10), from.z + number(-30, 30)};
        const uint32_t layer = i % 3 == 0 ? 6 : i % 3 == 1 ? 0 : i / 3 % 32;
        const float length = std::hypot(to.x - from.x, to.y - from.y, to.z - from.z);
        const Answer h = ask_havok(havok, from, to, layer);
        const auto j = world.cast_ray(from, to, filter(layer));
        const auto note = [&](float metres, std::string_view what) {
            worst.emplace_back(metres, std::format("  {:10.4f} m {} layer {} from {:.3f} {:.3f} {:.3f} to {:.3f} {:.3f} {:.3f}: havok {:.5f} shape {:x}, jolt {:.5f} shape {:x}", metres, what,
                layer, from.x, from.y, from.z, to.x, to.y, to.z, h.fraction, h.body ? global<addr>(global<addr>(h.body)) : 0, j ? j->fraction : 1,
                j ? global<addr>(global<addr>(names[j->body])) : 0));
        };
        if (!h.body && !j) { ++neither; continue; }
        if (!h.body || !j) { ++(j ? only_jolt : only_havok); note(length, j ? "only jolt" : "only havok"); continue; }
        ++both;
        const float metres = std::abs(h.fraction - j->fraction) * length;
        off.push_back(metres);
        other_body += names[j->body] != h.body;
        turned += h.normal.x * j->normal.x + h.normal.y * j->normal.y + h.normal.z * j->normal.z < 0.999f;
        if (metres > 0.001f) note(metres, "place");
    }
    std::ranges::sort(off);
    const auto part = [&](double p) { return off.empty() ? 0.f : off[size_t(p * double(off.size() - 1))]; };
    out << std::format("step {} bodies {} phantoms {} without {} triangles {} build {:.0f} ms | rays {} both {} neither {} only_havok {} only_jolt {} other_body {} turned {} | off median {:.6f} p99 {:.6f} max {:.6f} m\n",
        step(), bodies, phantoms, without, shapes.triangles, ms, kRays, both, neither, only_havok, only_jolt, other_body, turned, part(0.5), part(0.99), part(1));
    for (const auto& [table, n] : shapes.unknown) out << std::format("  unknown shape {:x}: {}\n", table, n);
    std::ranges::sort(worst, std::greater{}, [](const auto& w) { return w.first; });
    for (size_t i = 0; i < std::min<size_t>(worst.size(), 6); ++i) out << worst[i].second << "\n";
    out.flush();
}
} // namespace

void physics_probe_step() {
    static const char* const path = std::getenv("XMN_PHYSICS_PROBE");
    if (!path) return;
    static std::ofstream out(path);
    static const uint64_t every = [] { const char* e = std::getenv("XMN_PHYSICS_PROBE_EVERY"); return std::max(1l, e ? std::strtol(e, nullptr, 10) : 600); }();
    if (global<uint32_t>(at::state) == 0 && sub_state() == 1 && step() % every == 0) probe(out);
}
} // namespace xmn::game
