#include "havok/compare.h"
#include "core/log.h"
#include "havok/objects.h"
#include "havok/twin.h"
#include "port/port.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <format>
#include <fstream>
#include <map>
#include <optional>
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
    std::vector<float> off = {}, place = {};               // off: how far away; place: the point of contact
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
        std::ranges::sort(place);
        const auto apart = [&](double p) { return place[size_t(p * double(place.size() - 1))]; };
        if (!place.empty()) out << std::format("  point of contact off median {:.6f} p90 {:.6f} p99 {:.6f} max {:.6f} m\n", apart(0.5), apart(0.9), apart(0.99), apart(1));
        std::ranges::sort(worst, std::greater{}, [](const auto& w) { return w.first; });
        for (size_t i = 0; i < std::min<size_t>(worst.size(), 12); ++i) out << "  " << worst[i].second << "\n";
        std::vector<std::pair<uint32_t, std::string>> often;
        for (const auto& [name, o] : bodies) often.emplace_back(o.count, name + "\n    " + o.example);
        std::ranges::sort(often, std::greater{});
        for (size_t i = 0; i < std::min<size_t>(often.size(), 10); ++i) out << std::format("  often {} {}\n", often[i].first, often[i].second);
        for (const std::string& p : parts) out << "  part " << p << "\n";
    }
};
Tally g_rays{.name = "rays"}, g_casts{.name = "casts"}, g_starts{.name = "start points"}, g_supports{.name = "points near a character"}, g_contacts{.name = "points near a shape"},
    g_touched{.name = "things a shape touches"};

struct First { float fraction = 1; Vec3 normal; addr body = 0; uint32_t part = kNoPart; std::optional<Vec3> at = {}; };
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
    if (h.at && j.at && h.body == j.body && h.part == j.part) t.place.push_back(distance(*h.at, *j.at));
    if (metres > 0.002f) t.note(metres, text("place"));
}

// hkAllCdPointCollector and hkAllRayHitCollector: both a list of 0x30 bytes each at +0x10, with room behind. The game makes them with room for 8.
// More here: a list that grows takes memory of Havok, so everything made later gets another address, and the course of the game changes.
constexpr uint32_t kRoom = 1024;
class Collector {
    addr at_;
public:
    explicit Collector(addr table) : at_(guest::alloc(0x20 + kRoom * 0x30)) {
        ref<addr>(at_) = table, ref<float>(at_ + 4) = 3.40282347e38f, ref<addr>(at_ + 0x10) = at_ + 0x20, ref<uint32_t>(at_ + 0x18) = 0x80000000 | kRoom;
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

// Every point of Havok needs one of Jolt with the same direction, and the other way round. The unit of these is metres.
static void compare_points(Tally& tally, addr asker, const Collector& near, const std::vector<Near>* start, const auto& describe) {
    std::vector<First> theirs;
    near.each([&](addr p) { theirs.push_back({ref<float>(p + 0x1c), vec(p + 0x10), ref<addr>(p + 0x28), ref<uint32_t>(p + 0x2c), vec(p)}); });
    std::vector<bool> used(start->size());
    for (const First& t : theirs) {
        size_t best = start->size();
        for (size_t i = 0; i < start->size(); ++i) {
            const Near& n = (*start)[i];
            if (used[i] || dot(n.normal, t.normal) < 0.98f || twin().collidable(n.body) != t.body) continue;
            if (best == start->size() || std::abs(n.distance - t.fraction) < std::abs((*start)[best].distance - t.fraction)) best = i;
        }
        if (best == start->size()) {
            count(tally, t, {}, 1, [&] {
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
        count(tally, t, {n.distance, n.normal, twin().collidable(n.body), n.part, n.place}, 1, describe);
    }
    for (size_t i = 0; i < start->size(); ++i) if (!used[i]) count(tally, {}, {(*start)[i].distance, (*start)[i].normal, twin().collidable((*start)[i].body)}, 1, describe);
}

static std::string describe_place(addr asker, float within) {
    const Vec3 at = vec(transform_of(asker) + 0x30);
    return std::format("filter {:x} shape {:x} at {:.3f} {:.3f} {:.3f} within {:.3f}", filter_of(asker), ref<addr>(shape_of(asker)), at.x, at.y, at.z, within);
}
static void compare_where_it_is(Tally& tally, const AskHavok& ask, addr asker, float within, const std::vector<Near>& jolt) {
    const Collector near(0x7ab534);
    ask(0, near);
    compare_points(tally, asker, near, &jolt, [&] { return describe_place(asker, within); });
}
void compare_support(const AskHavok& ask, addr asker, float within, const std::vector<Near>& jolt) { compare_where_it_is(g_supports, ask, asker, within, jolt); }
void compare_contacts(const AskHavok& ask, addr asker, float within, const std::vector<Near>& jolt) { compare_where_it_is(g_contacts, ask, asker, within, jolt); }

void compare_touched(const std::function<void(addr)>& ask, addr asker, const std::vector<Near>& jolt) {
    // hkAllCdBodyPairCollector as the game makes it (0x4de950, 0x4de980): pairs of 16 bytes, the other one at +8
    const addr pairs = guest::alloc(0x14 + kRoom * 16);
    guest::thiscall(0x4de950, pairs, {});
    ref<uint32_t>(pairs + 0x10) = 0x80000000 | kRoom;
    ask(pairs);
    std::set<addr> theirs, ours;
    for (uint32_t i = 0; i < ref<uint32_t>(pairs + 0xc); ++i) theirs.insert(ref<addr>(ref<addr>(pairs + 8) + 16 * i + 8));
    guest::thiscall(0x4de980, pairs, {});
    guest::free(pairs);
    for (const Near& n : jolt) ours.insert(twin().collidable(n.body));
    std::set<addr> all = theirs;
    all.insert(ours.begin(), ours.end());
    if (all.empty()) ++g_touched.neither;
    for (const addr other : all) {
        const auto seen = [&](const std::set<addr>& by) { First f; if (by.contains(other)) f = {.fraction = 0, .normal = {0, 1, 0}, .body = other}; return f; };
        count(g_touched, seen(theirs), seen(ours), 1, [&] {
            for (const Near& n : jolt) if (twin().collidable(n.body) == other) return describe_place(asker, 0) + std::format(" deep {:.5f}", -n.distance);
            return describe_place(asker, 0);
        });
    }
}

void compare_cast(const AskHavok& ask, addr asker, addr cast, Vec3 from, Vec3 to, const std::vector<Hit>& jolt, const std::vector<Near>* start) {
    const Collector hits(0x7ab534), near(0x7ab534);
    ask(hits, start ? addr(near) : 0);
    First h, j;
    hits.each([&](addr p) { if (const float f = ref<float>(p + 0x1c); !h.body || f < h.fraction) h = {f, vec(p + 0x10), ref<addr>(p + 0x28), ref<uint32_t>(p + 0x2c), vec(p)}; });
    for (const Hit& n : jolt) if (!j.body || n.fraction < j.fraction) j = {n.fraction, n.normal, twin().collidable(n.body), n.part, n.place};
    const auto describe = [&] { return std::format("filter {:x} shape {:x} from {:.3f} {:.3f} {:.3f} by {:.4f} {:.4f} {:.4f}, start {} depth {:g}", filter_of(asker), ref<addr>(shape_of(asker)),
        from.x, from.y, from.z, to.x - from.x, to.y - from.y, to.z - from.z, ref<float>(cast + 0x14), ref<float>(cast + 0x10)); };
    count(g_casts, h, j, distance(from, to), describe);
    if (start) compare_points(g_starts, asker, near, start, describe);
}

namespace {
struct Falling { addr body; BodyId id; bool free; Vec3 at; };
std::vector<Falling> g_falling;
float g_gravity = 0, g_seconds = 0, g_contact_distance = 0;
Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Vec3 turned(addr body, Vec3 v) {                           // from the body to the world
    const Vec3 x = vec(motion_of(body) + 0x10), y = vec(motion_of(body) + 0x20), z = vec(motion_of(body) + 0x30);
    return {x.x * v.x + y.x * v.y + z.x * v.z, x.y * v.x + y.y * v.y + z.y * v.z, x.z * v.x + y.z * v.y + z.z * v.z};
}
float angle_round(Vec3 axis, Vec3 from, Vec3 to) { return std::atan2(dot(cross(from, to), axis), dot(from, to)); }
float beyond(Range r, float v) { return std::max({0.f, r.from - v, v - r.to}); }
// Do the joints of Havok keep their limits as joint_from() reads them? Each angle is also tried with the other sign.
struct JointTally { uint64_t joints = 0; double apart = 0, cone = 0, tilt = 0, tilt_other = 0, turn = 0, turn_other = 0; } g_ragdoll_joints, g_hinges;
void look_at_joint(addr joint) {
    const std::optional<Held> held = joint_from(joint);
    if (!held || !ref<addr>(joint + 8)) return;
    const Joint* const j = &held->joint;
    const addr a = held->first, b = held->second;
    JointTally& t = j->hinge ? g_hinges : g_ragdoll_joints;
    ++t.joints;
    const auto world = [](addr body, Vec3 at) { const Vec3 v = turned(body, at), p = vec(motion_of(body) + 0x40); return Vec3{v.x + p.x, v.y + p.y, v.z + p.z}; };
    t.apart += distance(world(a, j->first.at), world(b, j->second.at));
    const Vec3 axis = turned(a, j->first.axis), side = turned(a, j->first.side), other = turned(b, j->second.axis);
    Vec3 there = turned(b, j->second.side);
    const float between = std::acos(std::clamp(dot(axis, other), -1.f, 1.f));
    t.cone += j->hinge ? between : std::max(0.f, between - j->cone);
    const float tilt = std::asin(std::clamp(dot(side, other), -1.f, 1.f));
    t.tilt += beyond(j->tilt, tilt), t.tilt_other += beyond(j->tilt, -tilt);
    // The axis of the second is laid on that of the first by the shortest way, and its side with it.
    const Vec3 n = cross(other, axis);
    const float c = dot(other, axis), k = c > -0.999f ? 1 / (1 + c) : 0, d = dot(n, there);
    const Vec3 m = cross(n, there);
    there = {c * there.x + m.x + n.x * d * k, c * there.y + m.y + n.y * d * k, c * there.z + m.z + n.z * d * k};
    const float turn = angle_round(axis, side, there);
    t.turn += beyond(j->turn, turn), t.turn_other += beyond(j->turn, -turn);
}
void put(addr body, const Place& p, Vec3 speed, Vec3 spin) { // wakes nobody: whether a body sleeps is still up to Havok
    struct Columns { float x[4], y[4], z[4], at[4]; };
    const port::Temporary<Columns> to;
    const Quat q = p.turn;
    *to = {{1 - 2 * (q.y * q.y + q.z * q.z), 2 * (q.x * q.y + q.z * q.w), 2 * (q.x * q.z - q.y * q.w), 0},
           {2 * (q.x * q.y - q.z * q.w), 1 - 2 * (q.x * q.x + q.z * q.z), 2 * (q.y * q.z + q.x * q.w), 0},
           {2 * (q.x * q.z + q.y * q.w), 2 * (q.y * q.z - q.x * q.w), 1 - 2 * (q.x * q.x + q.y * q.y), 0},
           {p.position.x, p.position.y, p.position.z, 1}};
    guest::thiscall(0x6fae00, body, {guest::to_guest(&*to)});
    struct Vector { float x, y, z, w; };
    const port::Temporary<Vector> v;
    const auto set = [&](uint32_t slot, Vec3 value) {
        *v = {value.x, value.y, value.z, 0};
        port::virtual_call<void>(guest::ptr(motion_of(body)), slot, &*v);
    };
    set(21, speed), set(22, spin);
}
struct StepTally { uint64_t bodies = 0; Vec3 drift; std::vector<float> place, turn, speed, spin; std::vector<std::pair<float, std::string>> worst; } g_flying, g_touching, g_jointed;
} // namespace
void take_step(addr world) {
    g_falling.clear();
    World& w = twin().world(world);
    twin().take_joints(world);
    twin().each_joint(look_at_joint);
    each_thing(world, [&](addr thing) {
        if (!is_body(thing) || (!is_free(thing) && !is_led(thing))) return;
        const BodyId id = twin().body(collidable_of(thing));
        if (id == kNoBody || (is_free(thing) && ref<uint8_t>(ref<addr>(thing + 0x54) + 0x28) == 0)) return; // its island sleeps
        g_falling.push_back({thing, id, is_free(thing), vec(motion_of(thing) + 0x40)});
        if (is_free(thing)) w.set_motion(id, Motion::Free);
        w.set_velocity(id, speed_of(thing), spin_of(thing));
    });
}
void finish_step(addr world, float seconds, bool keep) {
    if (g_falling.empty()) return;
    World& w = twin().as_it_is();
    std::set<BodyId> touched;
    g_gravity = ref<float>(world + 0x24), g_seconds = seconds, g_contact_distance = contact_distance_of(world);
    w.on_contact([&](const Contact& c) { touched.insert(c.first), touched.insert(c.second); });
    w.step(seconds);
    w.on_contact({});
    std::set<addr> still;
    each_thing(world, [&](addr thing) { still.insert(thing); });
    for (const Falling& f : g_falling) {
        if (f.free && still.contains(f.body)) {
            const Place p = w.place(f.id), h = place(motion_of(f.body) + 0x10);
            const Vec3 v = w.velocity(f.id), s = w.angular_velocity(f.id);
            StepTally& t = ragdoll_of(f.body) ? g_jointed : touched.contains(f.id) ? g_touching : g_flying;
            const float off = distance(p.position, h.position);
            ++t.bodies;
            t.place.push_back(off);
            t.turn.push_back(2 * std::acos(std::min(1.f, std::abs(p.turn.x * h.turn.x + p.turn.y * h.turn.y + p.turn.z * h.turn.z + p.turn.w * h.turn.w))));
            t.speed.push_back(distance(v, speed_of(f.body)));
            t.drift.x += v.x - speed_of(f.body).x, t.drift.y += v.y - speed_of(f.body).y, t.drift.z += v.z - speed_of(f.body).z;
            t.spin.push_back(distance(s, spin_of(f.body)));
            if (off > 0.005f && t.worst.size() < 4000) t.worst.emplace_back(off, std::format("off {:.4f} m, moved {:.4f}: shape {:x} mass {:.2f} at {:.3f} {:.3f} {:.3f}, speed havok {:.3f} {:.3f} {:.3f} jolt {:.3f} {:.3f} {:.3f}", off,
                distance(f.at, h.position), ref<addr>(shape_of(collidable_of(f.body))), 1 / ref<float>(motion_of(f.body) + 0xc0), h.position.x, h.position.y, h.position.z,
                speed_of(f.body).x, speed_of(f.body).y, speed_of(f.body).z, v.x, v.y, v.z));
            if (keep) put(f.body, p, v, s);
        }
        w.set_velocity(f.id, {}, {});
        if (f.free) w.set_motion(f.id, Motion::Moved);
    }
    twin().forget_places();
}

void report_comparison() {
    const char* const path = std::getenv("XMN_PHYSICS_REPORT");
    std::ofstream file(path ? path : "/dev/null");
    std::ostringstream text;
    for (Tally* t : {&g_rays, &g_casts, &g_starts, &g_supports, &g_contacts, &g_touched}) t->print(text);
    for (const auto& [name, t] : {std::pair{"one step in the air", &g_flying}, std::pair{"one step with contact", &g_touching}, std::pair{"one step with joints", &g_jointed}}) {
        text << std::format("{}: {} bodies", name, t->bodies);
        const auto show = [&](const char* what, std::vector<float>& v) {
            std::ranges::sort(v);
            const auto part = [&](double p) { return v.empty() ? 0.f : v[size_t(p * double(v.size() - 1))]; };
            text << std::format(" | {} median {:.6f} p90 {:.6f} p99 {:.6f} max {:.6f}", what, part(0.5), part(0.9), part(0.99), part(1));
        };
        show("place m", t->place), show("turn rad", t->turn), show("speed m/s", t->speed), show("spin rad/s", t->spin);
        const float n = float(std::max<uint64_t>(t->bodies, 1));
        text << std::format(" | mean of speed jolt - havok {:.4f} {:.4f} {:.4f}, gravity {:.3f}, step {:.5f}, contacts from {:.4f} m on\n", t->drift.x / n, t->drift.y / n, t->drift.z / n, g_gravity, g_seconds, g_contact_distance);
        std::ranges::sort(t->worst, std::greater{}, [](const auto& e) { return e.first; });
        for (size_t i = 0; i < std::min<size_t>(t->worst.size(), 10); ++i) text << "  " << t->worst[i].second << "\n";
    }
    for (const auto& [name, t] : {std::pair{"joints of ragdolls", &g_ragdoll_joints}, std::pair{"hinges", &g_hinges}}) {
        const double n = double(std::max<uint64_t>(t->joints, 1));
        text << std::format("{}: {} | ends apart {:.5f} m | beyond the limits, rad: axes {:.4f}, tilt {:.4f} (other sign {:.4f}), turn {:.4f} (other sign {:.4f})\n", name, t->joints,
            t->apart / n, t->cone / n, t->tilt / n, t->tilt_other / n, t->turn / n, t->turn_other / n);
    }
    file << text.str();
    if (!path) log::info(log::Cat::App, "Jolt against Havok\n{}", text.str());
}
} // namespace xmn::havok
