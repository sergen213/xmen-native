#include "havok/compare.h"
#include "core/log.h"
#include "havok/objects.h"
#include "havok/twin.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <format>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace xmn::havok {
using namespace physics;
namespace {
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float distance(Vec3 a, Vec3 b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }

struct Tally {
    const char* name;
    uint64_t both = 0, neither = 0, only_havok = 0, only_jolt = 0, other_body = 0, other_part = 0, turned = 0;
    std::vector<float> off = {};
    std::vector<std::pair<float, std::string>> worst = {};
    struct Often { uint32_t count = 0; std::string example; };
    std::map<std::string, Often> bodies = {};              // which one engine alone hits
    std::set<std::string> parts = {};                      // other numbers for the same place
    void note(float size, std::string text) {
        worst.emplace_back(size, std::move(text));
        if (worst.size() > 400) { std::ranges::partial_sort(worst, worst.begin() + 40, std::greater{}, [](const auto& w) { return w.first; }); worst.resize(40); }
    }
    void print(std::ostream& out) {
        std::ranges::sort(off);
        const auto part = [&](double p) { return off.empty() ? 0.f : off[size_t(p * double(off.size() - 1))]; };
        out << std::format("{}: both {} neither {} only_havok {} only_jolt {} other_body {} other_part {} turned {} | off median {:.6f} p90 {:.6f} p99 {:.6f} p999 {:.6f} max {:.6f} m\n",
            name, both, neither, only_havok, only_jolt, other_body, other_part, turned, part(0.5), part(0.9), part(0.99), part(0.999), part(1));
        std::ranges::sort(worst, std::greater{}, [](const auto& w) { return w.first; });
        for (size_t i = 0; i < std::min<size_t>(worst.size(), 12); ++i) out << "  " << worst[i].second << "\n";
        std::vector<std::pair<uint32_t, std::string>> often;
        for (const auto& [name, o] : bodies) often.emplace_back(o.count, name + "\n    " + o.example);
        std::ranges::sort(often, std::greater{});
        for (size_t i = 0; i < std::min<size_t>(often.size(), 10); ++i) out << std::format("  often {} {}\n", often[i].first, often[i].second);
        for (const std::string& p : parts) out << "  part " << p << "\n";
    }
};
Tally g_rays{.name = "rays"}, g_casts{.name = "casts"}, g_starts{.name = "start points"};

struct First { float fraction = 1; Vec3 normal; addr body = 0; uint32_t part = kNoPart; };
void count(Tally& t, const First& h, const First& j, float length, const auto& describe) {
    if (!h.body && !j.body) { ++t.neither; return; }
    const auto thing = [](addr c) {
        if (!c) return std::string("nothing");
        const addr s = shape_of(c), m = transform_of(c);
        std::string t = std::format("{:x} kind {} filter {:x} shape {:x} at {:.3f} {:.3f} {:.3f}", c, ref<uint8_t>(c + 0x18), filter_of(c), ref<addr>(s), ref<float>(m + 48), ref<float>(m + 52), ref<float>(m + 56));
        for (uint32_t i = 3; i < 8; ++i) t += std::format(" {:.3f}", ref<float>(s + 4 * i));
        return t;
    };
    const auto text = [&](std::string_view what) { return std::format("{} {}: havok {:.5f} normal {:.3f} {:.3f} {:.3f} {}, jolt {:.5f} normal {:.3f} {:.3f} {:.3f} {}", what, describe(),
        h.fraction, h.normal.x, h.normal.y, h.normal.z, thing(h.body), j.fraction, j.normal.x, j.normal.y, j.normal.z, thing(j.body)); };
    if (!h.body || !j.body) { ++(h.body ? t.only_havok : t.only_jolt); t.note(length * (1 - std::min(h.fraction, j.fraction)), text(h.body ? "only havok" : "only jolt"));
        Tally::Often& o = t.bodies[(h.body ? "only havok " : "only jolt ") + thing(h.body ? h.body : j.body)];
        if (++o.count == 1) o.example = text("such as");
        return; }
    ++t.both;
    const float metres = std::abs(h.fraction - j.fraction) * length;
    t.off.push_back(metres);
    t.other_body += h.body != j.body;
    if (h.body == j.body && h.part != j.part) {
        ++t.other_part;
        if (metres <= 0.002f && t.parts.size() < 400) t.parts.insert(std::format("{:x} instead of {:x} in {:x}, turned {}", j.part, h.part, shape_of(h.body), dot(h.normal, j.normal) < 0.999f));
    }
    t.turned += dot(h.normal, j.normal) < 0.999f;
    if (metres > 0.002f) t.note(metres, text("place"));
}

// hkAllCdPointCollector and hkAllRayHitCollector: both a list of 0x30 bytes each at +0x10, with room for 8 behind.
class Collector {
    addr at_;
public:
    explicit Collector(addr table) : at_(guest::alloc(0x1a0)) {
        ref<addr>(at_) = table, ref<float>(at_ + 4) = 3.40282347e38f, ref<addr>(at_ + 0x10) = at_ + 0x20, ref<uint32_t>(at_ + 0x18) = 0x80000008;
    }
    ~Collector() {
        if (!(ref<uint32_t>(at_ + 0x18) & 0x80000000)) {
            const addr memory = ref<addr>(0x9b1660);
            guest::thiscall(ref<addr>(ref<addr>(memory) + 0x14), memory, {ref<addr>(at_ + 0x10), (ref<uint32_t>(at_ + 0x18) & 0x3fffffff) * 0x30, 0x14});
        }
        guest::free(at_);
    }
    Collector(const Collector&) = delete;
    Collector& operator=(const Collector&) = delete;
    operator addr() const { return at_; }
    template <class F> void each(F&& f) const { for (uint32_t i = 0; i < ref<uint32_t>(at_ + 0x14); ++i) f(ref<addr>(at_ + 0x10) + 0x30 * i); }
};
} // namespace

void compare_ray(addr world, addr ray, Vec3 from, Vec3 to, const std::vector<Hit>& jolt) {
    const Collector hits(0x7bba50);
    ref<float>(hits + 4) = 1;
    guest::thiscall(0x6f5f20, world, {ray, hits});
    First h, j;
    hits.each([&](addr p) { if (const float f = ref<float>(p + 0x14); !h.body || f < h.fraction) h = {f, vec(p), ref<addr>(p + 0x20), ref<uint32_t>(p + 0x10)}; });
    if (!jolt.empty()) j = {jolt[0].fraction, jolt[0].normal, twin().collidable(jolt[0].body), jolt[0].part};
    count(g_rays, h, j, distance(from, to), [&] { return std::format("filter {:x} from {:.3f} {:.3f} {:.3f} to {:.3f} {:.3f} {:.3f}", ref<uint32_t>(ray + 0x24), from.x, from.y, from.z, to.x, to.y, to.z); });
}

void compare_cast(addr world, addr asker, addr cast, Vec3 from, Vec3 to, const std::vector<Hit>& jolt, const std::vector<Near>* start) {
    const Collector hits(0x7ab534), near(0x7ab534);
    guest::thiscall(0x6f6620, world, {asker, cast, hits, start ? addr(near) : 0});
    First h, j;
    hits.each([&](addr p) { if (const float f = ref<float>(p + 0x1c); !h.body || f < h.fraction) h = {f, vec(p + 0x10), ref<addr>(p + 0x28), ref<uint32_t>(p + 0x2c)}; });
    if (!jolt.empty()) j = {jolt[0].fraction, jolt[0].normal, twin().collidable(jolt[0].body), jolt[0].part};
    const auto describe = [&] { return std::format("filter {:x} shape {:x} from {:.3f} {:.3f} {:.3f} by {:.4f} {:.4f} {:.4f}, start {} depth {:g}", filter_of(asker), ref<addr>(shape_of(asker)),
        from.x, from.y, from.z, to.x - from.x, to.y - from.y, to.z - from.z, ref<float>(cast + 0x14), ref<float>(cast + 0x10)); };
    count(g_casts, h, j, distance(from, to), describe);
    if (!start) return;
    // Every start point of Havok needs one of Jolt with the same direction, and the other way round. The unit of these is metres.
    std::vector<First> theirs;
    near.each([&](addr p) { theirs.push_back({ref<float>(p + 0x1c), vec(p + 0x10), ref<addr>(p + 0x28), ref<uint32_t>(p + 0x2c)}); });
    std::vector<bool> used(start->size());
    for (const First& t : theirs) {
        size_t best = start->size();
        for (size_t i = 0; i < start->size(); ++i) {
            const Near& n = (*start)[i];
            if (used[i] || dot(n.normal, t.normal) < 0.98f || twin().collidable(n.body) != t.body) continue;
            if (best == start->size() || std::abs(n.distance - t.fraction) < std::abs((*start)[best].distance - t.fraction)) best = i;
        }
        if (best == start->size()) {
            count(g_starts, t, {}, 1, [&] {
                std::string bits = describe() + std::format(" ({} of Havok, {} of Jolt;", theirs.size(), start->size());
                for (const First& o : theirs) if (o.body == t.body) bits += std::format(" H {:.4f} {:.2f} {:.2f} {:.2f}", o.fraction, o.normal.x, o.normal.y, o.normal.z);
                for (const Near& n : *start) if (twin().collidable(n.body) == t.body) bits += std::format(" J {:.4f} {:.2f} {:.2f} {:.2f}", n.distance, n.normal.x, n.normal.y, n.normal.z);
                bits += ")";
                for (const addr c : {asker, t.body}) {
                    bits += " |";
                    for (uint32_t i = 0; i < 12; ++i) bits += std::format(" {:08x}", ref<uint32_t>(shape_of(c) + 4 * i));
                    for (uint32_t i = 0; i < 16; ++i) bits += std::format(" {:08x}", ref<uint32_t>(transform_of(c) + 4 * i));
                }
                return bits;
            });
            continue;
        }
        used[best] = true;
        const Near& n = (*start)[best];
        count(g_starts, t, {n.distance, n.normal, twin().collidable(n.body), n.part}, 1, describe);
    }
    for (size_t i = 0; i < start->size(); ++i) if (!used[i]) count(g_starts, {}, {(*start)[i].distance, (*start)[i].normal, twin().collidable((*start)[i].body)}, 1, describe);
}

void report_comparison() {
    const char* const path = std::getenv("XMN_PHYSICS_REPORT");
    std::ofstream file(path ? path : "/dev/null");
    std::ostringstream text;
    for (Tally* t : {&g_rays, &g_casts, &g_starts}) t->print(text);
    file << text.str();
    if (!path) log::info(log::Cat::App, "Jolt against Havok\n{}", text.str());
}
} // namespace xmn::havok
