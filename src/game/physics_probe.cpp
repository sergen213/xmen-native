// Asks Havok and Jolt the same questions about the same level, to know how far the replacement deviates. Goes when Havok goes.
//   XMN_PHYSICS_PROBE=FILE         one line per probe, and the worst answers
//   XMN_PHYSICS_PROBE_EVERY=600    steps between two probes
// Its own questions go through the memory of the game, so a mission may take another course than its recording. docs/physics.md has results.
#include "game/internal.h"
#include "havok/objects.h"
#include "havok/shapes.h"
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
using guest::addr, havok::vec, havok::place, havok::filter;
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
    havok::Shapes shapes;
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
