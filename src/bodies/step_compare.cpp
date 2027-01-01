// XMN_STEP_COMPARE=FILE: Havok drives the game, and every step of it is made a second time by ours, from the same state. Before the step a mirror of
// Havok's world (our bodies with Havok's records copied into them, joints, sleep) takes over places and speeds; after it, places, speeds, contacts
// that begin and end and what entered an area are compared. A second mirror takes over only what the game changes, for kWindow steps: where
// falling things and ragdolls are then, and who sleeps. Havok's contacts are read where its world tells them (0x703230, 0x703350).
#include "bodies/body_compare.h"
#include "bodies/contacts.h"
#include "bodies/own_bindings.h"
#include "bodies/shape.h"
#include "core/log.h"
#include "havok/objects.h"
#include "havok/twin.h"
#include "port/port.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <format>
#include <fstream>
#include <map>
#include <unordered_set>

namespace xmn::bodies {
namespace {
using guest::ptr, guest::ref;
using physics::BodyId, physics::Vec3;

constexpr addr kHavokMotions[] = {0x7f2d64, 0x7f2de4, 0x7f3634, 0x7f36b4, 0x7f357c, 0x7f34f4}; // by MotionKind from Sphere on
constexpr addr kBoxPhantomTable = 0x7f2eac;
constexpr uint32_t kCheckpoint = 60, kWindow = 150;        // steps of the free run: places, then sleep
constexpr uint32_t kMotionBytes = 0x100;

enum Class : uint8_t { kRagdoll, kThing, kLedBody, kFixedBody };
constexpr const char* kClass[] = {"ragdoll", "thing", "led", "fixed"};

MotionKind kind_of_theirs(addr motion) {
    const addr table = ref<addr>(motion);
    const auto at = std::ranges::find(kHavokMotions, table);
    return at == std::end(kHavokMotions) ? MotionKind::Fixed : MotionKind(uint32_t(MotionKind::Sphere) + uint32_t(at - kHavokMotions));
}
Class class_of(addr body) {
    const MotionKind k = kind_of_theirs(havok::motion_of(body));
    if (k == MotionKind::Fixed) return kFixedBody;
    if (k == MotionKind::Keyframed) return kLedBody;
    return havok::ragdoll_of(body) ? kRagdoll : kThing;
}
float distance(Vec3 a, Vec3 b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
float angle(physics::Quat a, physics::Quat b) { return 2 * std::acos(std::min(1.f, std::abs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w))); }
Vec3 minus(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 plus(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 vec(const Vector& v) { return {v.x, v.y, v.z}; }
physics::Place place_of(addr motion) {
    const MotionSweep& s = guest::ptr<Motion>(motion)->sweep;
    return {vec(s.now.row[3]), {s.turn[1].x, s.turn[1].y, s.turn[1].z, s.turn[1].w}};
}
bool havok_sleeps(addr body) { return ref<uint8_t>(ref<addr>(body + 0x54) + 0x28) == 0; } // its island is not active

// ---- numbers --------------------------------------------------------------------------------------------------------------------------------
struct Values {
    std::vector<float> all;
    void add(float v) { all.push_back(v); }
    std::string text(float scale = 1) {
        if (all.empty()) return "n 0";
        std::ranges::sort(all);
        const auto at = [&](double part) { return all[std::min(all.size() - 1, size_t(part * double(all.size())))] * scale; };
        return std::format("n {} median {:.3f} p90 {:.3f} p99 {:.3f} max {:.3f}", all.size(), at(0.5), at(0.9), at(0.99), all.back() * scale);
    }
};
struct Moving { Values place, turn, speed, spin; };
struct Contacts {                                          // of one kind of pair
    uint64_t begins = 0, same = 0, already = 0, next = 0, never = 0;        // of Havok's
    uint64_t ours_begins = 0, ours_only = 0;
    uint64_t ends = 0, ends_matched = 0, ours_ends = 0;
    uint64_t points = 0, ours_points = 0;                  // told to listeners, of each side
    Values apart, normal, speed;                           // of the first points of matched pairs
};
struct Sleeping {
    uint64_t followed = 0, both = 0, only_havok = 0, only_ours = 0, neither = 0;
    Values havok_steps, ours_steps;
};
struct Numbers {
    uint64_t steps = 0;
    float often = 0, seldom = 0;                           // how often the original looks who lies still
    std::map<addr, uint64_t> deactivators;                 // tables of the bodies' watchers of rest
    std::map<std::string, uint64_t> orders;                // of Havok's points: which kind of body it names first
    std::map<std::string, Moving> one, many;               // by what the body is and does
    std::map<std::string, Contacts> contacts;              // by the pair
    std::map<std::string, Sleeping> sleep;
    uint64_t entered = 0, entered_both = 0, left = 0, left_both = 0, ours_entered = 0, ours_left = 0;
} numbers;

// ---- contacts of one step, by pair of bodies ----------------------------------------------------------------------------------------------------
struct First { Vec3 place, normal; float speed = 0; };     // the fastest point that began the pair
using Pair = std::pair<addr, addr>;
Pair pair_of(addr a, addr b) { return {std::min(a, b), std::max(a, b)}; }
struct Touching {
    std::map<Pair, int> count;                             // points that are
    std::map<Pair, First> begun, gone;                     // in this step
    std::map<Pair, uint32_t> added;                        // points added in this step
    void begin_step() { begun.clear(), gone.clear(), added.clear(); }
    void add(addr a, addr b, First f) {                    // the normal: from b to a
        const Pair p = pair_of(a, b);
        if (p.first != a) f.normal = {-f.normal.x, -f.normal.y, -f.normal.z};
        ++added[p];
        if (count[p]++ == 0) begun.try_emplace(p, f);
        else if (const auto at = begun.find(p); at != begun.end() && std::abs(f.speed) > std::abs(at->second.speed)) at->second = f;
    }
    void remove(addr a, addr b) {
        const Pair p = pair_of(a, b);
        const auto at = count.find(p);
        if (at == count.end()) return;
        if (--at->second == 0) count.erase(at), gone.try_emplace(p, First{});
    }
    bool was_touching(Pair p) const { return count.contains(p) ? !begun.contains(p) : gone.contains(p); }
    void forget(addr body) {
        std::erase_if(count, [body](const auto& e) { return e.first.first == body || e.first.second == body; });
    }
};

// ---- the mirror -------------------------------------------------------------------------------------------------------------------------------------
struct Twin {
    addr body = 0, motion = 0;                             // ours
    uint64_t mark = 0;
    uint32_t seen = 0;
    bool falls = false;
    // Havok's after its last step: what differs before the next one, the game has written.
    Vec3 place = {}, speed = {}, spin = {};
    bool stepped = false;
};
uint64_t mark_of(addr body) {                              // what makes a twin anew when it changes
    uint64_t h = 0xcbf29ce484222325;
    const auto mix = [&h](addr from, uint32_t bytes) {
        for (uint32_t i = 0; i + 4 <= bytes; i += 4) h = (h ^ ref<uint32_t>(from + i)) * 0x100000001b3;
    };
    const addr shape = ref<addr>(body + 0x14), motion = havok::motion_of(body);
    mix(body + 0x14, 4);
    mix(shape + 8, guest::ptr<Shape>(shape)->bytes > 8 ? guest::ptr<Shape>(shape)->bytes - 8u : 0);
    mix(body + 0x5c, 8);                                   // friction, bounce
    mix(motion, 4);
    mix(motion + 0xc0, 0x10);                              // mass and inertia, or the first of them
    if (guest::ptr<Motion>(motion)->bytes >= 0x100) mix(motion + 0xf0, falls(kind_of_theirs(motion)) ? 0x10 : 0);
    return h;
}
struct Mirror {
    addr theirs = 0, record = 0;
    std::unique_ptr<World> world;
    std::unordered_map<addr, Twin> twins;                  // by Havok's body
    std::vector<addr> order;                               // in which they came
    std::unordered_map<BodyId, addr> owners;               // Havok's body of each of Jolt's
    struct Bond { physics::JointId joint; BodyId first, second; uint32_t seen; };
    std::unordered_map<addr, Bond> joints;
    std::vector<own::Event> events;
    std::vector<addr> gone;                                // dropped since the last look: their touches ended unheard
    uint32_t round = 0;

    ~Mirror() {
        owners.clear();                                    // Havok's bodies may be gone: what ends now is not looked at
        world.reset();
        for (const auto& [theirs_body, t] : twins) guest::free(t.body), guest::free(t.motion);
        if (record) guest::free(record);
    }
    void start(addr their_world) {
        theirs = their_world;
        record = guest::alloc(sizeof(WorldRecord), false);
        std::memset(ptr(record), 0, sizeof(WorldRecord));
        WorldRecord& r = *ptr<WorldRecord>(record);
        const WorldRecord& t = *ptr<WorldRecord>(their_world);
        r.gravity = t.gravity, r.filter = t.filter, r.collision_input = t.collision_input, r.low = t.low, r.high = t.high;
        world = std::make_unique<World>(record, true);
        own::collect_touches(*world->jolt(), owners, events);
    }
    BodyId id_of(addr their_body) const {
        const auto at = twins.find(their_body);
        return at == twins.end() ? physics::kNoBody : world->jolt_id(ptr<Body>(at->second.body));
    }
    void drop(addr their_body) {
        const auto at = twins.find(their_body);
        Body* const b = ptr<Body>(at->second.body);
        owners.erase(world->jolt_id(b));                   // first: Havok's body may be gone, and its touches must not be looked at
        world->remove(b);
        gone.push_back(their_body);
        guest::free(at->second.body), guest::free(at->second.motion);
        twins.erase(at);
    }
    void make(addr their_body, uint64_t mark) {
        const addr body = guest::alloc(sizeof(Body), false), motion = guest::alloc(kMotionBytes, false);
        const addr their_motion = havok::motion_of(their_body);
        const MotionKind kind = kind_of_theirs(their_motion);
        std::memcpy(ptr(body), ptr(their_body), sizeof(Body));
        std::memset(ptr(motion), 0, kMotionBytes);
        std::memcpy(ptr(motion), ptr(their_motion), bytes_of(kind));
        ref<addr>(motion) = motion_table(kind);
        if (!falls(kind)) ref<addr>(motion + 0xf0) = 0;      // the motion it had before it was led or fixed
        Body& b = *ptr<Body>(body);
        b.bytes = 0, b.world = 0, b.motion = motion, b.transform = motion + 0x10, b.island = 0, b.deactivator = 0;
        b.agents = b.constraints = b.constraints_of_others = kEmptyArray;
        b.properties = b.collision_listeners = b.activation_listeners = b.entity_listeners = kEmptyArray;
        Twin& t = twins[their_body];
        t = {.body = body, .motion = motion, .mark = mark, .falls = falls(kind)};
        if (const addr watcher = ref<addr>(their_body + 0x64); t.falls) ++numbers.deactivators[watcher ? ref<addr>(watcher) : 0];
        world->add(&b, !havok_sleeps(their_body) || kind == MotionKind::Fixed);
        if (const BodyId id = world->jolt_id(&b); id != physics::kNoBody) owners[id] = their_body;
        order.push_back(their_body);
    }
    // Havok's state into the twin and into Jolt.
    void take(addr their_body, Twin& t, Vec3 place_more = {}, Vec3 speed_more = {}) {
        const addr their_motion = havok::motion_of(their_body);
        std::memcpy(ptr(t.motion + 0x10), ptr(their_motion + 0x10), 0xe0);
        const BodyId id = world->jolt_id(ptr<Body>(t.body));
        if (id == physics::kNoBody) return;
        physics::World& jolt = *world->jolt();
        physics::Place to = place_of(t.motion);
        to.position = plus(to.position, place_more);
        const physics::Place is = jolt.place(id);
        if (distance(is.position, to.position) > 1e-5f || angle(is.turn, to.turn) > 1e-3f) jolt.set_place(id, to);
        if (kind_of_theirs(their_motion) == MotionKind::Fixed) return;
        const Vec3 v = plus(vec(guest::ptr<Motion>(t.motion)->speed), speed_more), a = vec(guest::ptr<Motion>(t.motion)->spin);
        if (distance(v, jolt.velocity(id)) > 0 || distance(a, jolt.angular_velocity(id)) > 0) jolt.set_velocity(id, v, a);
    }
    // all: every body takes Havok's state; else only what Havok does not decide for ours: the new, the led and fixed ones, and the game's writes.
    void sync(bool all) {
        ++round;
        std::vector<addr> here;
        havok::each_thing(theirs, [&](addr thing) {
            if (!havok::is_body(thing)) return;
            const addr shape = ref<addr>(thing + 0x14);
            if (shape && kind_of(ptr<Shape>(shape)) != Kind::Trigger) here.push_back(thing);
        });
        for (const addr body : here)
            if (const auto at = twins.find(body); at != twins.end()) at->second.seen = round;
        std::vector<addr> left;
        for (const addr body : order)
            if (const auto at = twins.find(body); at != twins.end() && at->second.seen != round) left.push_back(body);
        for (const addr body : left) drop(body);
        if (!left.empty()) std::erase_if(order, [&](addr b) { return !twins.contains(b); });
        for (const addr body : here) {
            const uint64_t mark = mark_of(body);
            auto at = twins.find(body);
            if (at != twins.end() && at->second.mark != mark) drop(body), std::erase(order, body), at = twins.end();
            const bool fresh = at == twins.end();
            if (fresh) make(body, mark);
            Twin& t = twins.at(body);
            t.seen = round;
            if (const uint32_t filter = ref<uint32_t>(body + 0x30); ref<uint32_t>(t.body + 0x30) != filter)
                ref<uint32_t>(t.body + 0x30) = filter, world->refilter(ptr<Body>(t.body));
            const BodyId id = world->jolt_id(ptr<Body>(t.body));
            if (fresh || all || !t.falls) take(body, t);
            else if (t.stepped && id != physics::kNoBody) {  // the game's writes, onto ours
                const addr m = havok::motion_of(body);
                const Vec3 place = place_of(m).position, speed = havok::speed_of(body), spin = havok::spin_of(body);
                physics::World& jolt = *world->jolt();
                if (distance(place, t.place) > 1e-4f) take(body, t);
                else if (!havok_sleeps(body) && (distance(speed, t.speed) > 1e-4f || distance(spin, t.spin) > 1e-3f)) // Havok stops what it puts to sleep
                    jolt.set_velocity(id, plus(jolt.velocity(id), minus(speed, t.speed)), plus(jolt.angular_velocity(id), minus(spin, t.spin)));
            }
            if (all && id != physics::kNoBody && t.falls) {
                const bool sleeps = havok_sleeps(body);
                if (sleeps != world->jolt()->sleeping(id)) {
                    if (sleeps) world->jolt()->put_to_sleep(id);
                    else world->jolt()->wake(id);
                }
            }
        }
        sync_joints();                                     // `events` holds what ended because a body left Jolt
    }
    void sync_joints() {
        physics::World& jolt = *world->jolt();
        std::unordered_set<addr> done;
        for (const addr body : order) {
            const addr ragdoll = havok::ragdoll_of(body);
            if (!ragdoll || !done.insert(ragdoll).second) continue;
            const havok::List all = havok::joints_of(ragdoll);
            for (int32_t i = 0; i < all.count; ++i) {
                const addr joint = ref<addr>(all.items + 4 * uint32_t(i));
                if (!joint || !ref<addr>(joint + 8)) continue; // not in the world
                const BodyId a = id_of(ref<addr>(joint + 0x10)), b = id_of(ref<addr>(joint + 0x14));
                const auto at = joints.find(joint);
                if (at != joints.end() && at->second.first == a && at->second.second == b) { at->second.seen = round; continue; }
                if (at != joints.end()) jolt.part(at->second.joint), joints.erase(at);
                auto held = havok::joint_from(joint);
                if (!held || a == physics::kNoBody || b == physics::kNoBody) continue;
                held->joint.first.body = b, held->joint.second.body = a; // as World::join_in_jolt
                joints[joint] = {jolt.join(held->joint), a, b, round};
            }
        }
        std::vector<std::pair<physics::JointId, addr>> gone;
        for (const auto& [joint, bond] : joints)
            if (bond.seen != round) gone.emplace_back(bond.joint, joint);
        std::ranges::sort(gone);
        for (const auto& [id, joint] : gone) jolt.part(id), joints.erase(joint);
    }
    void remember(const std::unordered_set<addr>& alive) { // Havok's state after its step
        for (auto& [body, t] : twins) {
            if (!alive.contains(body)) continue;           // ended by a listener in the step
            const addr m = havok::motion_of(body);
            t.place = place_of(m).position, t.speed = havok::speed_of(body), t.spin = havok::spin_of(body), t.stepped = true;
        }
    }
};

// ---- areas -------------------------------------------------------------------------------------------------------------------------------------
bool overlap(const Box& a, const physics::Bounds& b) {
    return a.low.x <= b.most.x && a.high.x >= b.least.x && a.low.y <= b.most.y && a.high.y >= b.least.y && a.low.z <= b.most.z && a.high.z >= b.least.z;
}
std::vector<Box> areas_of(addr world) {
    std::vector<Box> areas;
    const float half = havok::contact_distance_of(world) / 2;
    const auto of_shape = [&](addr thing, addr transform) {
        const addr shape = ref<addr>(thing + 0x14);
        if (!shape || !transform) return;
        Box box;
        bounds(ptr<Shape>(shape), ptr<Matrix>(transform), half, &box);
        areas.push_back(box);
    };
    const havok::List phantoms = ref<havok::List>(world + 0xb0);
    for (int32_t i = 0; i < phantoms.count; ++i) {
        const addr p = ref<addr>(phantoms.items + 4 * uint32_t(i));
        if (ref<addr>(p) == kBoxPhantomTable) areas.push_back(*ptr<Box>(p + 0x70));
        else of_shape(p, ref<addr>(p + 0x1c));
    }
    havok::each_thing(world, [&](addr thing) {
        if (!havok::is_body(thing)) return;
        const addr shape = ref<addr>(thing + 0x14);
        if (shape && kind_of(ptr<Shape>(shape)) == Kind::Trigger) of_shape(thing, ref<addr>(thing + 0x1c));
    });
    return areas;
}

// ---- the step ------------------------------------------------------------------------------------------------------------------------------------
struct Watched { uint32_t havok = 0, ours = 0; bool ragdoll = false; }; // steps of the window at which each first slept; 0: not yet
struct Comparison {
    addr world = 0;
    std::unique_ptr<Mirror> one, many;
    Touching havok, ours;
    std::map<Pair, First> open_havok, open_ours;           // begun in the last step, not yet matched
    std::map<Pair, char> open_ends;
    uint32_t window = 0;
    std::map<addr, Watched> watched;
    bool stepping = false;
} state;

std::string pair_name(Pair p) {
    const auto name = [](addr body) { return class_of(body); };
    Class a = name(p.first), b = name(p.second);
    if (a > b) std::swap(a, b);
    return std::format("{}-{}", kClass[a], kClass[b]);
}
void take_events(Touching& t, std::vector<own::Event>& events) {
    for (const own::Event& e : events) {
        if (e.begins) t.add(e.first, e.second, {vec(e.place), vec(e.normal), e.speed});
        else t.remove(e.first, e.second);
    }
}
void compare_first(Contacts& c, const First& h, const First& o) {
    c.apart.add(distance(h.place, o.place));
    c.normal.add(std::acos(std::clamp(h.normal.x * o.normal.x + h.normal.y * o.normal.y + h.normal.z * o.normal.z, -1.f, 1.f)));
    c.speed.add(std::abs(std::abs(h.speed) - std::abs(o.speed)));
}
void compare_contacts(const std::unordered_set<addr>& here) {
    const auto alive = [&](Pair p) { return here.contains(p.first) && here.contains(p.second); };
    Touching &h = state.havok, &o = state.ours;
    // the last step's: matched now, or never
    for (const auto& [p, first] : state.open_havok) {
        if (!alive(p)) continue;
        Contacts& c = numbers.contacts[pair_name(p)];
        if (const auto at = o.begun.find(p); at != o.begun.end()) ++c.next, compare_first(c, first, at->second), o.begun.erase(at);
        else ++c.never;
    }
    for (const auto& [p, first] : state.open_ours) {
        if (!alive(p)) continue;
        Contacts& c = numbers.contacts[pair_name(p)];
        if (const auto at = h.begun.find(p); at != h.begun.end()) {
            ++c.begins, ++c.same, compare_first(c, at->second, first), h.begun.erase(at);
        } else ++c.ours_only;
    }
    state.open_havok.clear(), state.open_ours.clear();
    for (const auto& [p, n] : h.added)
        if (alive(p)) numbers.contacts[pair_name(p)].points += n;
    for (const auto& [p, n] : o.added)
        if (alive(p)) numbers.contacts[pair_name(p)].ours_points += n;
    for (const auto& [p, first] : h.begun) {
        if (!alive(p)) continue;
        Contacts& c = numbers.contacts[pair_name(p)];
        ++c.begins;
        if (const auto at = o.begun.find(p); at != o.begun.end()) ++c.same, compare_first(c, first, at->second), o.begun.erase(at);
        else if (o.was_touching(p)) ++c.already;
        else state.open_havok.emplace(p, first);
    }
    for (const auto& [p, first] : o.begun) {
        if (!alive(p)) continue;
        ++numbers.contacts[pair_name(p)].ours_begins;
        if (!h.was_touching(p)) state.open_ours.emplace(p, first);
    }
    // ends: matched in the same or the next step
    for (const auto& [p, unused] : h.gone)
        if (alive(p)) {
            Contacts& c = numbers.contacts[pair_name(p)];
            ++c.ends;
            if (!o.gone.contains(p) && o.count.contains(p)) state.open_ends[p] = 'h';
            else ++c.ends_matched;                         // ours does not touch any more
        }
    for (const auto& [p, unused] : o.gone)
        if (alive(p)) ++numbers.contacts[pair_name(p)].ours_ends;
    std::erase_if(state.open_ends, [&](const auto& e) {
        // NOLINTNEXTLINE(clang-analyzer-core.CallAndMessage): `alive` is a function of this function, set above
        if (!alive(e.first) || h.gone.contains(e.first)) return false; // this step's: see next step
        if (o.gone.contains(e.first)) ++numbers.contacts[pair_name(e.first)].ends_matched;
        return true;
    });
}

void measure(Moving& m, const Mirror& mirror, addr body, BodyId id) {
    const addr motion = havok::motion_of(body);
    const physics::Place ours = mirror.world->jolt()->place(id), theirs = place_of(motion);
    m.place.add(distance(ours.position, theirs.position));
    m.turn.add(angle(ours.turn, theirs.turn));
    m.speed.add(distance(mirror.world->jolt()->velocity(id), havok::speed_of(body)));
    m.spin.add(distance(mirror.world->jolt()->angular_velocity(id), havok::spin_of(body)));
}

void close_window() {
    if (!state.many) return;
    for (const auto& [body, w] : state.watched) {
        const auto twin = state.many->twins.find(body);
        if (twin == state.many->twins.end() || !twin->second.falls) continue; // gone, or the game leads it now
        Sleeping& s = numbers.sleep[w.ragdoll ? "ragdoll" : "thing"];
        ++s.followed;
        if (w.havok && w.ours) ++s.both, s.havok_steps.add(float(w.havok)), s.ours_steps.add(float(w.ours));
        else if (w.havok) ++s.only_havok;
        else if (w.ours) ++s.only_ours;
        else ++s.neither;
    }
    state.watched.clear();
    state.many.reset();
}

void step(guest::Call& c) {
    const addr world = c.r.ecx;
    const float seconds = std::bit_cast<float>(c.args[0]);
    if (!(seconds > 0)) return port::run_original(c);
    if (state.world != world) {
        state.watched.clear();
        state.many.reset();
        state.one = std::make_unique<Mirror>();
        state.one->start(world);
        state.havok = {}, state.ours = {}, state.open_havok.clear(), state.open_ours.clear(), state.open_ends.clear();
        state.world = world;
    }
    Mirror& one = *state.one;
    numbers.often = ref<float>(world + 0xa0), numbers.seldom = ref<float>(world + 0xa4);
    one.sync(true);
    const bool new_window = !state.many;
    if (new_window) state.many = std::make_unique<Mirror>(), state.many->start(world), state.window = 0;
    Mirror& many = *state.many;
    many.sync(new_window);
    if (new_window)
        for (const addr body : many.order)
            if (const Twin& t = many.twins.at(body); t.falls && !havok_sleeps(body) && many.id_of(body) != physics::kNoBody)
                state.watched[body] = {0, 0, class_of(body) == kRagdoll};
    // what may move and where it is, before
    struct Before { addr body; BodyId id; Vec3 place; physics::Bounds box; };
    std::vector<Before> moving;
    std::unordered_set<addr> here;
    for (const addr body : one.order) {
        here.insert(body);
        const Twin& t = one.twins.at(body);
        const BodyId id = one.id_of(body);
        if (id != physics::kNoBody && t.falls && !havok_sleeps(body)) moving.push_back({body, id, place_of(t.motion).position, one.world->jolt()->bounds(id)});
    }
    for (const addr body : one.gone) state.ours.forget(body);
    one.gone.clear(), one.events.clear(), many.gone.clear();
    state.havok.begin_step(), state.ours.begin_step();
    one.world->jolt()->step(seconds);
    take_events(state.ours, one.events);
    one.events.clear();
    many.world->jolt()->step(seconds);
    many.events.clear();
    state.stepping = true;
    port::run_original(c);
    state.stepping = false;
    ++numbers.steps;

    std::unordered_set<addr> alive;                        // a listener may have ended bodies
    havok::each_thing(world, [&](addr thing) {
        if (here.contains(thing) && havok::is_body(thing)) alive.insert(thing);
    });
    std::unordered_set<addr> touched;
    for (const Touching* t : {&state.havok, &state.ours}) {
        for (const auto& [p, n] : t->count) touched.insert(p.first), touched.insert(p.second);
        for (const auto& [p, f] : t->begun) touched.insert(p.first), touched.insert(p.second);
    }
    const std::vector<Box> areas = areas_of(world);
    for (const Before& b : moving) {
        if (!alive.contains(b.body)) continue;
        const std::string what = std::string(class_of(b.body) == kRagdoll ? "ragdoll part" : "thing") + (touched.contains(b.body) ? ", touching" : ", in the air");
        measure(numbers.one[what], one, b.body, b.id);
        // areas entered and left, by the boxes of the body
        physics::World& jolt = *one.world->jolt();
        const physics::Bounds after_ours = jolt.bounds(b.id);
        jolt.set_place(b.id, place_of(havok::motion_of(b.body)));
        const physics::Bounds after_havok = jolt.bounds(b.id);
        for (const Box& area : areas) {
            const bool was = overlap(area, b.box), havoks = overlap(area, after_havok), ours = overlap(area, after_ours);
            if (havoks && !was) ++numbers.entered, numbers.entered_both += ours;
            if (!havoks && was) ++numbers.left, numbers.left_both += !ours;
            if (ours && !was) ++numbers.ours_entered;
            if (!ours && was) ++numbers.ours_left;
        }
    }
    compare_contacts(alive);

    ++state.window;
    for (auto& [body, w] : state.watched) {
        const BodyId id = many.id_of(body);
        if (id == physics::kNoBody || !alive.contains(body) || !many.twins.at(body).falls) continue;
        if (!w.havok && havok_sleeps(body)) w.havok = state.window;
        if (!w.ours && many.world->jolt()->sleeping(id)) w.ours = state.window;
        if (state.window == kCheckpoint) measure(numbers.many[w.ragdoll ? "ragdoll part" : "thing"], many, body, id);
    }
    one.remember(alive);
    many.remember(alive);
    if (state.window >= kWindow) close_window();
}

addr body_of_collidable(addr c) {
    while (ref<addr>(c + 0xc)) c = ref<addr>(c + 0xc);
    return havok::owner_of(c);
}
void contact_added(guest::Call& c) {                       // (world, event)
    if (state.stepping && c.args[0] == state.world) {
        const addr e = c.args[1], point = ref<addr>(e + 0x10);
        const addr a = body_of_collidable(ref<addr>(e)), b = body_of_collidable(ref<addr>(e + 4));
        const Vec3 normal = havok::vec(point + 0x10);      // from the second to the first, as ours
        state.havok.add(a, b, {havok::vec(point), normal, ref<float>(e + 0x18)});
        ++numbers.orders[std::format("{}-{}", kClass[class_of(a)], kClass[class_of(b)])];
    }
    port::run_original(c);
}
void contact_removed(guest::Call& c) {                     // (world, event); also when a body leaves
    if (state.world && c.args[0] == state.world) state.havok.remove(ref<addr>(c.args[1] + 8), ref<addr>(c.args[1] + 0xc));
    port::run_original(c);
}

constexpr port::Binding kBindings[] = {
    {"xmen", 0x6f5e80, "step_compare::step", &step, port::Convention::Thiscall, port::Result::Dword, 1, port::At::Eax, false},
    {"xmen", 0x703230, "step_compare::contact_added", &contact_added, port::Convention::Cdecl, port::Result::None, 2, port::At::None, false},
    {"xmen", 0x703350, "step_compare::contact_removed", &contact_removed, port::Convention::Cdecl, port::Result::None, 2, port::At::None, false},
};

const char* report_path() {
    static const char* const path = std::getenv("XMN_STEP_COMPARE");
    return path && *path ? path : nullptr;
}
} // namespace

void install_step_compare() {
    if (!report_path()) return;
    if (comparing() || std::getenv("XMN_PHYSICS")) {
        log::error(log::Cat::App, "XMN_STEP_COMPARE needs Havok alone: without XMN_PHYSICS and XMN_BODY_COMPARE");
        return;
    }
    use_foreign_objects(true);
    port::install(kBindings, port::Mode::Native);
    log::info(log::Cat::App, "our step is compared beside Havok's: {}", report_path());
}
void report_step_compare() {
    if (!report_path() || !numbers.steps) return;
    close_window();
    std::ofstream o(report_path(), std::ios::app);
    o << std::format("steps {}\nrest looks every {} s and {} s; falling bodies by their watcher:", numbers.steps, numbers.often, numbers.seldom);
    for (const auto& [table, n] : numbers.deactivators) o << std::format(" {:x} {}", table, n);
    o << "\n";
    for (const auto& [order, n] : numbers.orders) o << std::format("named {}; {}\n", order, n);
    const auto moving = [&](const char* run, std::map<std::string, Moving>& all) {
        for (auto& [what, m] : all)
            o << std::format("{}; {}; place mm; {}\n{}; {}; turn deg; {}\n{}; {}; speed m/s; {}\n{}; {}; spin rad/s; {}\n", run, what, m.place.text(1000), run, what,
                             m.turn.text(57.2958f), run, what, m.speed.text(), run, what, m.spin.text());
    };
    moving("one step", numbers.one);
    moving("60 steps", numbers.many);
    for (auto& [pair, c] : numbers.contacts) {
        o << std::format("contacts {}; begins {} same {} already {} next {} never {}; ours begins {} only ours {}; ends {} matched {} ours ends {}; points {} ours {}\n", pair,
                         c.begins, c.same, c.already, c.next, c.never, c.ours_begins, c.ours_only, c.ends, c.ends_matched, c.ours_ends, c.points, c.ours_points);
        o << std::format("contacts {}; apart mm; {}\ncontacts {}; normal deg; {}\ncontacts {}; speed m/s; {}\n", pair, c.apart.text(1000), pair, c.normal.text(57.2958f), pair,
                         c.speed.text());
    }
    for (auto& [what, s] : numbers.sleep)
        o << std::format("sleep {}; followed {} both {} only havok {} only ours {} neither {}\nsleep {}; havok steps; {}\nsleep {}; ours steps; {}\n", what, s.followed, s.both,
                         s.only_havok, s.only_ours, s.neither, what, s.havok_steps.text(), what, s.ours_steps.text());
    o << std::format("areas; entered {} ours too {}; left {} ours too {}; ours entered {} ours left {}\n", numbers.entered, numbers.entered_both, numbers.left,
                     numbers.left_both, numbers.ours_entered, numbers.ours_left);
}
} // namespace xmn::bodies
