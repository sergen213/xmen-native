#include "bodies/counts.h"
#include "bodies/own.h"
#include "bodies/shape.h"
#include "havok/objects.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <format>
#include <fstream>
#include <unordered_set>
#include <vector>

namespace xmn::bodies {
namespace {
using guest::ref, guest::ptr;

constexpr const char* kNames[] = {"contacts told of bodies", "contacts told of ragdolls", "damage by contacts", "things broken", "sounds of impact",
    "triggers entered", "ragdolls made"};
static_assert(std::size(kNames) == size_t(Told::Count));

struct Counts {
    std::array<uint64_t, size_t(Told::Count)> told{};
    uint32_t in_contact = 0;
    uint64_t steps = 0;
    float lowest = -1e30f;                                 // of the level's fixed bodies; y points down
    std::unordered_set<addr> fixed_seen, below;
    std::vector<float> speeds;                             // of every ragdoll part in every step
} counts;

const char* path() {
    static const char* const p = std::getenv("XMN_PHYSICS_COUNTS");
    return p && *p ? p : nullptr;
}
} // namespace

void count(Told what) {
    if (path()) ++counts.told[size_t(what)];
}
InContact::InContact() { ++counts.in_contact; }
InContact::~InContact() { --counts.in_contact; }
void count_damage() {
    if (counts.in_contact) count(Told::Damage);
}

void look_at_bodies() {
    if (!path()) return;
    const addr world = ref<addr>(havok::kWorld);
    if (!world) return;
    ++counts.steps;
    std::vector<std::pair<addr, float>> falling;           // and how far down
    const auto look = [&](addr thing) {
        if (!havok::is_body(thing)) return;
        const addr motion = havok::motion_of(thing);
        if (!(ref<float>(motion + 0xc0) > 0)) {            // fixed or led
            const addr shape = ref<addr>(thing + 0x14), transform = ref<addr>(thing + 0x1c);
            if (shape && transform && counts.fixed_seen.insert(thing).second) {
                Box box;
                bounds(ptr<Shape>(shape), ptr<Matrix>(transform), 0, &box);
                counts.lowest = std::max(counts.lowest, box.high.y);
            }
            return;
        }
        falling.emplace_back(thing, ref<float>(motion + 0x44));
        if (havok::ragdoll_of(thing)) {
            const physics::Vec3 v = havok::speed_of(thing);
            counts.speeds.push_back(std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z));
        }
    };
    // Our world lists only the bodies that are not fixed where Havok lists them (own.h), so ask it for all.
    if (const own::State* const s = own::state()) {
        for (const addr body : s->world->bodies()) look(body);
    } else
        havok::each_thing(world, look);
    for (const auto& [body, down] : falling)
        if (down > counts.lowest + 2) counts.below.insert(body);
}

void report_counts() {
    if (!path() || !counts.steps) return;
    std::ofstream o(path(), std::ios::app);
    o << std::format("steps: {}\n", counts.steps);
    for (size_t i = 0; i < counts.told.size(); ++i) o << std::format("{}: {}\n", kNames[i], counts.told[i]);
    o << std::format("bodies below the level: {}\n", counts.below.size());
    std::vector<float>& v = counts.speeds;
    std::ranges::sort(v);
    const auto at = [&](double part) { return v.empty() ? 0.f : v[std::min(v.size() - 1, size_t(part * double(v.size())))]; };
    o << std::format("ragdoll part speed p99: {:.2f}\nragdoll part speed p999: {:.2f}\nlargest ragdoll part speed: {:.2f}\nragdoll part steps over 20 m/s: {}\n", at(0.99),
                     at(0.999), v.empty() ? 0.f : v.back(), v.end() - std::ranges::upper_bound(v, 20.f));
}
} // namespace xmn::bodies
