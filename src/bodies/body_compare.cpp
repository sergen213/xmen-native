#include "bodies/body_compare.h"
#include "bodies/body.h"
#include "bodies/world.h"
#include "runtime/guest.h"
#include <algorithm>
#include <bit>
#include <cstring>
#include <format>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace xmn::bodies::compare {
namespace {
using guest::ref;
constexpr addr kHavokFrom = 0x6c0000, kHavokTo = 0x780000; // where Havok's code lies in the program
// The tables of Havok's motions, by MotionKind from Sphere on.
constexpr addr kHavokMotions[] = {0x7f2d64, 0x7f2de4, 0x7f3634, 0x7f36b4, 0x7f357c, 0x7f34f4};

enum Call : uint32_t {
    kInfo, kMake, kDestroy, kMotionType, kSetProperty, kRemoveProperty, kTransform, kPosition, kPlaceAndTurn, kWake, kSleep, kAddEntityListener,
    kRemoveEntityListener, kAddCollisionListener, kRemoveCollisionListener, kSpeed, kSpin, kPush, kPushAt, kInertia, kMass, kMakeWorld, kEndWorld, kAdd,
    kRemove, kAddPhantom, kRemovePhantom, kFilter, kQueue, kStep, kCalls
};
constexpr const char* kNames[kCalls] = {"body info", "make body", "delete body", "motion type", "set property", "remove property", "set transform",
    "set position", "set place and turn", "wake", "sleep", "add entity listener", "remove entity listener", "add collision listener",
    "remove collision listener", "set velocity", "set spin", "impulse", "impulse at a place", "inertia in the world", "mass", "make world",
    "end world", "add body", "remove body", "add phantom", "remove phantom", "refilter", "run the queue", "step"};
struct Count {
    uint64_t calls = 0, differing = 0, drift = 0, unknown = 0; // drift: the state differed before the call already
    std::string first, first_drift;
};
struct State {
    std::recursive_mutex lock;
    Count counts[kCalls];
    std::unordered_map<addr, addr> bodies;                 // theirs -> ours
    std::unordered_map<addr, addr> motions;                // their motion -> their body
    std::unordered_map<addr, std::unique_ptr<World>> worlds;   // by their world
    uint64_t bodies_made = 0, fields = 0, lists = 0, lists_differing = 0, told = 0, in_jolt = 0, not_in_jolt = 0;
};
State& state() {
    static State s;
    return s;
}
thread_local int t_depth = 0;                              // inside a function of Havok that is watched here

// A call is the game's when its code is not Havok's, or when no watched function of Havok runs.
bool from_the_game(const guest::Call& c) {
    const addr back = c.args[-1];
    return t_depth == 0 || back < kHavokFrom || back >= kHavokTo;
}
void original(guest::Call& c) {
    ++t_depth;
    port::run_original(c);
    --t_depth;
}

std::string words(addr at, uint32_t bytes) {
    std::string s;
    for (uint32_t i = 0; i < bytes; i += 4) s += std::format("{:x} ", ref<uint32_t>(at + i));
    return s;
}

// ---- comparing two records --------------------------------------------------------------------------------------------------------------------
struct Difference {
    std::string text;
    void note(const std::string& t) {
        if (text.empty()) text = t;
    }
    void same(const char* what, addr theirs, addr ours, uint32_t at, uint32_t bytes) {
        state().fields += (bytes + 3) / 4;
        if (std::memcmp(guest::ptr(theirs + at), guest::ptr(ours + at), bytes) != 0)
            note(std::format("{} +{:x}: original {}ours {}", what, at, words(theirs + at, bytes), words(ours + at, bytes)));
    }
    void equal(const char* what, uint32_t theirs, uint32_t ours) {
        ++state().fields;
        if (theirs != ours) note(std::format("{}: original {:x}, ours {:x}", what, theirs, ours));
    }
    // count, capacity and items; words: which words of an item are compared
    void list(const char* what, addr theirs, addr ours, uint32_t item, uint32_t words_mask) {
        const Array &a = ref<Array>(theirs), &b = ref<Array>(ours);
        ++state().lists;
        bool differs = a.count != b.count || (a.room & Array::kRoom) != (b.room & Array::kRoom);
        for (int32_t i = 0; !differs && i < a.count; ++i)
            for (uint32_t w = 0; w < item / 4; ++w)
                differs |= (words_mask >> w & 1) && ref<uint32_t>(a.items + uint32_t(i) * item + 4 * w) != ref<uint32_t>(b.items + uint32_t(i) * item + 4 * w);
        if (!differs) return;
        ++state().lists_differing;
        note(std::format("{}: original {} of {} ({}), ours {} of {} ({})", what, a.count, a.room & Array::kRoom, words(a.items, uint32_t(std::max(a.count, 0)) * item),
            b.count, b.room & Array::kRoom, words(b.items, uint32_t(std::max(b.count, 0)) * item)));
    }
};
MotionKind kind_of_theirs(addr motion) {
    for (uint32_t i = 0; i < std::size(kHavokMotions); ++i)
        if (ref<addr>(motion) == kHavokMotions[i]) return MotionKind(i + uint32_t(MotionKind::Sphere));
    return MotionKind(0);
}
void compare_motion(Difference& d, addr theirs, addr ours) {
    const MotionKind k = kind_of_theirs(theirs);
    d.equal("motion kind", uint32_t(k), uint32_t(kind_of_motion(ref<addr>(ours))));
    if (uint32_t(k) == 0) return;
    d.same("motion", theirs, ours, 4, 8);                  // size, users, +08
    d.same("motion", theirs, ours, 0x10, 0xae);            // the sweep
    if (falls(k)) d.same("motion", theirs, ours, 0xbe, 2); // the calm counter; unmoving ones may never get one
    d.same("motion", theirs, ours, 0xc0, 0x30);            // mass, inertia, damping, speeds
    if (has_box_inertia(k)) d.same("motion", theirs, ours, 0xf0, 0x10);
    if (!falls(k)) {
        const addr kept = ref<addr>(theirs + 0xf0), our_kept = ref<addr>(ours + 0xf0);
        d.equal("has a kept motion", kept != 0, our_kept != 0);
        if (kept && our_kept) {
            d.same("motion", theirs, ours, 0xf4, 4);
            compare_motion(d, kept, our_kept);
        }
    }
}
bool their_sleep(addr theirs) {
    const addr island = ref<addr>(theirs + 0x54);
    return island && !ref<uint8_t>(island + 0x28);
}
void compare_body(Difference& d, addr theirs, addr ours) {
    d.same("body", theirs, ours, 4, 4);                    // size, users
    d.equal("in a world", ref<addr>(theirs + 8) != 0, ref<addr>(ours + 8) != 0);
    d.same("body", theirs, ours, 0x0c, 8);
    d.same("body", theirs, ours, 0x14, 8);                 // shape, key
    d.equal("transform of the motion", ref<addr>(theirs + 0x1c) == ref<addr>(theirs + 0x50) + 0x10, ref<addr>(ours + 0x1c) == ref<addr>(ours + 0x50) + 0x10);
    d.same("body", theirs, ours, 0x20, 8);                 // parent, the way to the body
    d.same("body", theirs, ours, 0x2c, 0x0c);              // handle kind, quality, filter, penetration
    d.same("body", theirs, ours, 0x58, 1);
    d.same("body", theirs, ours, 0x5c, 8);
    d.same("body", theirs, ours, 0x8e, 5);                 // +8e, +90 to +92
    d.list("properties", theirs + 0x44, ours + 0x44, sizeof(Property), 0b1101);
    d.list("collision listeners", theirs + 0x94, ours + 0x94, 4, 1);
    d.list("activation listeners", theirs + 0xa0, ours + 0xa0, 4, 1);
    d.list("entity listeners", theirs + 0xac, ours + 0xac, 4, 1);
    compare_motion(d, ref<addr>(theirs + 0x50), ref<addr>(ours + 0x50));
    Body* const b = guest::ptr<Body>(ours);
    if (b->world)
        if (const World* const w = World::of(b->world)) d.equal("sleeping", their_sleep(theirs), w->sleeping(b));
}

// ---- taking over ---------------------------------------------------------------------------------------------------------------------------------
void copy_list(addr theirs, addr ours, uint32_t item) {
    const Array& a = ref<Array>(theirs);
    Array& b = ref<Array>(ours);
    release(b, item);
    b = kEmptyArray;
    if (const uint32_t room = a.room & Array::kRoom) {
        b = {take_memory(room * item, kArrayMemory), a.count, room};
        std::memcpy(guest::ptr(b.items), guest::ptr(a.items), uint32_t(a.count) * item);
    }
}
addr copy_motion(addr theirs, addr ours) {                 // ours: 0x100 bytes, or 0
    if (!ours) ours = take_memory(0x100, kMotionMemory);
    const MotionKind k = kind_of_theirs(theirs);
    const addr kept = ref<addr>(ours + 0xf0);
    const bool had = !falls(kind_of_motion(ref<addr>(ours))) && ref<addr>(ours) && kept;
    std::memset(guest::ptr(ours), 0, 0x100);
    std::memcpy(guest::ptr(ours), guest::ptr(theirs), bytes_of(k));
    ref<addr>(ours) = motion_table(k);
    if (!falls(k) && ref<addr>(theirs + 0xf0)) ref<addr>(ours + 0xf0) = copy_motion(ref<addr>(theirs + 0xf0), had ? kept : 0);
    return ours;
}
void take_over(addr theirs, addr ours) {                   // every field: after a difference, so that it is told once
    const Body before = *guest::ptr<Body>(ours);
    std::memcpy(guest::ptr(ours), guest::ptr(theirs), sizeof(Body));
    Body& b = *guest::ptr<Body>(ours);
    b.table = before.table, b.world = before.world;
    b.motion = copy_motion(ref<addr>(theirs + 0x50), before.motion);
    b.transform = b.motion + 0x10;
    b.island = b.deactivator = 0;
    b.agents = before.agents, b.constraints = before.constraints, b.constraints_of_others = before.constraints_of_others, b.unknown_80 = before.unknown_80,
    b.unknown_b8 = before.unknown_b8;
    b.properties = before.properties, b.collision_listeners = before.collision_listeners, b.activation_listeners = before.activation_listeners,
    b.entity_listeners = before.entity_listeners;
    copy_list(theirs + 0x44, ours + 0x44, sizeof(Property));
    copy_list(theirs + 0x94, ours + 0x94, 4);
    copy_list(theirs + 0xa0, ours + 0xa0, 4);
    copy_list(theirs + 0xac, ours + 0xac, 4);
}
// What the game writes itself (docs/physics.md, "Written without a call of Havok"), and the counts that its own code keeps.
void take_writes(addr theirs, addr ours) {
    ref<uint16_t>(ours + 6) = ref<uint16_t>(theirs + 6);
    ref<uint32_t>(ours + 0x0c) = ref<uint32_t>(theirs + 0x0c);
    ref<uint32_t>(ours + 0x10) = ref<uint32_t>(theirs + 0x10);
    ref<uint32_t>(ours + 0x30) = ref<uint32_t>(theirs + 0x30);
    const addr m = ref<addr>(theirs + 0x50), n = ref<addr>(ours + 0x50);
    ref<uint32_t>(n + 0xb8) = ref<uint32_t>(m + 0xb8);
    ref<uint32_t>(n + 0xcc) = ref<uint32_t>(m + 0xcc);
}

// ---- the world ----------------------------------------------------------------------------------------------------------------------------------
World* world_of(addr theirs) {
    const auto at = state().worlds.find(theirs);
    return at == state().worlds.end() ? nullptr : at->second.get();
}
void take_world(addr theirs, World& w) {                   // the locks and times that Havok holds
    WorldRecord& r = w.record();
    r.locked = ref<int32_t>(theirs + 0x88), r.locked_for_areas = ref<int32_t>(theirs + 0x8c), r.held = ref<uint8_t>(theirs + 0x90);
    r.time = ref<float>(theirs + 0x0c), r.step_time = ref<float>(theirs + 0x150), r.wake_moved = ref<uint8_t>(theirs + 0x9e);
}
void compare_world(Difference& d, addr theirs, World& w) {
    const addr ours = guest::to_guest(&w.record());
    d.same("world", theirs, ours, 0x20, 0x10);
    d.same("world", theirs, ours, 0x78, 4);
    d.list("phantoms", theirs + 0xb0, ours + 0xb0, 4, 1);
    d.equal("waiting", ref<uint32_t>(theirs + 0x84), uint32_t(w.waiting()));
}

// ---- one call ------------------------------------------------------------------------------------------------------------------------------------
struct Watch {
    Count& n;
    Difference d;
    explicit Watch(Call k) : n(state().counts[k]) { ++n.calls; }
    ~Watch() {
        if (d.text.empty()) return;
        ++n.differing;
        if (n.first.empty()) n.first = d.text;
    }
};
// The twin of a body, with what the game wrote; 0: not one that we saw being made. A difference that is there before the call is counted and ended.
addr twin_of(addr theirs, Watch& w) {
    const auto at = state().bodies.find(theirs);
    if (at == state().bodies.end()) {
        ++w.n.unknown;
        return 0;
    }
    const addr ours = at->second;
    take_writes(theirs, ours);
    if (const Body& b = *guest::ptr<Body>(ours); b.world)
        if (World* const world = World::of(b.world)) {
            const addr their_world = ref<addr>(theirs + 8);
            if (their_world) take_world(their_world, *world);
        }
    Difference before;
    compare_body(before, theirs, ours);
    if (!before.text.empty()) {
        ++w.n.drift;
        if (w.n.first_drift.empty()) w.n.first_drift = before.text;
        take_over(theirs, ours);
    }
    return ours;
}
void note_motion(addr theirs) {
    state().motions[ref<addr>(theirs + 0x50)] = theirs;
    if (const addr kept = ref<addr>(theirs + 0x50) && !falls(kind_of_theirs(ref<addr>(theirs + 0x50))) ? ref<addr>(ref<addr>(theirs + 0x50) + 0xf0) : 0)
        state().motions[kept] = theirs;
}
void compare_after(Watch& w, addr theirs, addr ours) {
    note_motion(theirs);
    compare_body(w.d, theirs, ours);
    if (!w.d.text.empty()) take_over(theirs, ours);
}
// A change of one body that needs nothing from the world.
template <class F> void on_body(guest::Call& c, Call k, addr theirs, F&& mirror) {
    Watch w(k);
    const addr ours = twin_of(theirs, w);
    if (!ours) return original(c);
    mirror(guest::ptr<Body>(ours), w);
    original(c);
    compare_after(w, theirs, ours);
}
World* world_of_ours(const Body* b) { return b->world ? World::of(b->world) : nullptr; }

#define WATCHED(name) \
    void name(guest::Call& c) { \
        const std::lock_guard guard(state().lock); \
        if (!from_the_game(c)) return original(c);
#define END }

WATCHED(body_info)
    Watch w(kInfo);
    BodyInfo ours = *guest::ptr<BodyInfo>(c.r.ecx);
    start_body_info(&ours);
    const addr at = c.r.ecx;
    original(c);
    if (std::memcmp(guest::ptr(at), &ours, sizeof ours) != 0) w.d.note("original " + words(at, sizeof ours));
END
WATCHED(make)
    Watch w(kMake);
    const addr theirs = c.r.ecx, info = c.args[0];
    const addr ours = guest::alloc(sizeof(Body));
    guest::ptr<Body>(ours)->bytes = ref<uint16_t>(theirs + 4);
    if (const auto old = state().bodies.find(theirs); old != state().bodies.end()) state().bodies.erase(old);
    make_body(ours, guest::ptr<BodyInfo>(info));
    original(c);
    state().bodies[theirs] = ours;
    ++state().bodies_made;
    compare_after(w, theirs, ours);
END
WATCHED(delete_body)
    Watch w(kDestroy);
    const addr theirs = c.r.ecx;
    const auto at = state().bodies.find(theirs);
    if (at == state().bodies.end()) {
        ++w.n.unknown;
        return original(c);
    }
    destroy(guest::ptr<Body>(at->second), false);
    guest::free(at->second);
    std::erase_if(state().motions, [&](const auto& m) { return m.second == theirs; });
    state().bodies.erase(at);
    original(c);
END
WATCHED(motion_type)
    const uint32_t type = c.args[0], activation = c.args[1];
    on_body(c, kMotionType, c.r.ecx, [&](Body* b, Watch&) { set_motion_of(b, type, activation != 0); });
END
WATCHED(add_property)
    const uint32_t key = c.args[0], low = c.args[1], high = c.args[2];
    on_body(c, kSetProperty, c.r.ecx, [&](Body* b, Watch&) { set_property(b, key, low, high); });
END
WATCHED(drop_property)
    Watch w(kRemoveProperty);
    const addr theirs = c.r.ecx, to = c.args[0];
    const uint32_t key = c.args[1];
    const addr ours = twin_of(theirs, w);
    if (!ours) return original(c);
    uint32_t value[2];
    take_property(guest::ptr<Body>(ours), value, key);
    original(c);
    w.d.equal("value", ref<uint32_t>(to), value[0]);
    w.d.equal("value, second word", ref<uint32_t>(to + 4), value[1]);
    compare_after(w, theirs, ours);
END
void after_move(Body* b) {
    if (World* const world = world_of_ours(b)) world->moved(b);
}
WATCHED(transform)
    const addr to = c.args[0];
    on_body(c, kTransform, c.r.ecx, [&](Body* b, Watch&) { set_transform_of(b, guest::ptr<Matrix>(to)), after_move(b); });
END
WATCHED(position)
    const addr to = c.args[0];
    on_body(c, kPosition, c.r.ecx, [&](Body* b, Watch&) { set_place_of(b, guest::ptr<Vector>(to)), after_move(b); });
END
WATCHED(place_and_turn)
    const addr to = c.args[0], turn = c.args[1];
    on_body(c, kPlaceAndTurn, c.r.ecx, [&](Body* b, Watch&) {
        set_position_and_turn(motion_of(*b), guest::ptr<Vector>(to), guest::ptr<Quaternion>(turn));
        after_move(b);
    });
END
// Havok wakes and puts to sleep whole islands: the others are taken over.
void take_sleep(addr their_world) {
    World* const world = world_of(their_world);
    if (!world) return;
    for (const auto& [theirs, ours] : state().bodies)
        if (ref<addr>(theirs + 8) == their_world) world->note_sleep(guest::ptr<Body>(ours), their_sleep(theirs));
}
void rouse(guest::Call& c, Call k, bool up) {
    const addr theirs = c.r.ecx;
    Watch w(k);
    const addr ours = twin_of(theirs, w);
    if (!ours) return original(c);
    Body* const b = guest::ptr<Body>(ours);
    if (World* const world = world_of_ours(b)) up ? world->wake(b) : world->sleep(b);
    original(c);
    compare_after(w, theirs, ours);
    if (const addr their_world = ref<addr>(theirs + 8)) take_sleep(their_world);
}
WATCHED(wake_body)
    rouse(c, kWake, true);
END
WATCHED(sleep_body)
    rouse(c, kSleep, false);
END
void listener(guest::Call& c, Call k, Array Body::*list, bool add) {
    const addr who = c.args[0];
    on_body(c, k, c.r.ecx, [&](Body* b, Watch&) { add ? add_listener(b->*list, who) : remove_listener(b->*list, who); });
}
WATCHED(add_entity_listener)
    listener(c, kAddEntityListener, &Body::entity_listeners, true);
END
WATCHED(remove_entity_listener)
    listener(c, kRemoveEntityListener, &Body::entity_listeners, false);
END
WATCHED(add_collision_listener)
    listener(c, kAddCollisionListener, &Body::collision_listeners, true);
END
WATCHED(remove_collision_listener)
    listener(c, kRemoveCollisionListener, &Body::collision_listeners, false);
END
// A virtual function of a motion: the body that has it.
template <class F> void on_motion(guest::Call& c, Call k, F&& mirror) {
    const addr motion = c.r.ecx;
    const auto at = state().motions.find(motion);
    if (at == state().motions.end() || !state().bodies.contains(at->second) || ref<addr>(at->second + 0x50) != motion) {
        Watch w(k);
        ++w.n.unknown;
        return original(c);
    }
    on_body(c, k, at->second, [&](Body* b, Watch& w) { mirror(motion_of(*b), motion_kind(*b), b, w); });
}
void speeds(Body* b) {
    if (World* const world = world_of_ours(b)) world->speeds_changed(b->motion);
}
WATCHED(velocity)
    const addr v = c.args[0];
    on_motion(c, kSpeed, [&](Motion& m, MotionKind, Body* b, Watch&) { set_speed(m, guest::ptr<Vector>(v)), speeds(b); });
END
WATCHED(spin)
    const addr v = c.args[0];
    on_motion(c, kSpin, [&](Motion& m, MotionKind, Body* b, Watch&) { set_spin(m, guest::ptr<Vector>(v)), speeds(b); });
END
WATCHED(impulse)
    const addr v = c.args[0];
    on_motion(c, kPush, [&](Motion& m, MotionKind k, Body* b, Watch&) { push(m, k, guest::ptr<Vector>(v)), speeds(b); });
END
WATCHED(impulse_at)
    const addr v = c.args[0], at = c.args[1];
    on_motion(c, kPushAt, [&](Motion& m, MotionKind k, Body* b, Watch&) { push_at(m, k, guest::ptr<Vector>(v), guest::ptr<Vector>(at)), speeds(b); });
END
WATCHED(inertia)
    const addr to = c.args[0];
    Matrix ours{};
    bool have = false;
    Difference out;
    on_motion(c, kInertia, [&](Motion& m, MotionKind k, Body*, Watch&) { get_inertia_inverse_world(m, k, &ours), have = true; });
    if (have && std::memcmp(guest::ptr(to), &ours, 3 * sizeof(Vector)) != 0) {
        Count& n = state().counts[kInertia];
        ++n.differing;
        if (n.first.empty()) n.first = "inertia: original " + words(to, 3 * sizeof(Vector));
    }
END
WATCHED(mass)
    Watch w(kMass);
    const addr motion = c.r.ecx;
    const auto at = state().motions.find(motion);
    const addr ours = at == state().motions.end() || !state().bodies.contains(at->second) ? 0 : state().bodies.at(at->second);
    original(c);
    const long double theirs = port::detail::pop_x87();
    port::detail::push_x87(theirs);
    if (!ours) {
        ++w.n.unknown;
        return;
    }
    w.d.equal("mass", std::bit_cast<uint32_t>(float(theirs)), std::bit_cast<uint32_t>(mass_of(motion_of(*guest::ptr<Body>(ours)))));
END
WATCHED(make_world)
    Watch w(kMakeWorld);
    const addr theirs = c.r.ecx;
    original(c);
    const addr ours = guest::alloc(sizeof(WorldRecord));
    WorldRecord& r = *guest::ptr<WorldRecord>(ours);
    r.bytes = uint16_t(sizeof(WorldRecord)), r.users = 1;
    r.gravity = ref<Vector>(theirs + 0x20), r.filter = ref<addr>(theirs + 0x78);
    r.low = ref<Vector>(theirs + 0x270), r.high = ref<Vector>(theirs + 0x280);
    r.phantoms = r.listeners = kEmptyArray;
    auto& world = state().worlds[theirs];
    world = std::make_unique<World>(ours, true);
    take_world(theirs, *world);
    Difference before;
    compare_world(before, theirs, *world);                 // what Havok put there while it was made is taken over
    if (!before.text.empty()) copy_list(theirs + 0xb0, ours + 0xb0, 4);
END
WATCHED(end_world)
    Watch w(kEndWorld);
    const addr theirs = c.r.ecx;
    if (World* const world = world_of(theirs)) {
        for (const auto& [t, ours] : state().bodies)
            if (guest::ptr<Body>(ours)->world == guest::to_guest(&world->record())) guest::ptr<Body>(ours)->world = 0;
        state().worlds.erase(theirs);
    } else ++w.n.unknown;
    original(c);
END
// Add and remove of a body; when the world is locked both only wait.
void in_world(guest::Call& c, Call k, addr theirs, bool add, bool activate) {
    const addr their_world = c.r.ecx;
    Watch w(k);
    World* const world = world_of(their_world);
    const addr ours = world ? twin_of(theirs, w) : 0;
    if (!ours) {
        if (!world) ++w.n.unknown;
        return original(c);
    }
    take_world(their_world, *world);
    Body* const b = guest::ptr<Body>(ours);
    const addr result = add ? 0 : c.args[0];
    bool done = true;
    if (add) world->add(b, activate);
    else done = world->remove(b);
    original(c);
    if (!add) w.d.equal("result", ref<uint8_t>(result), done);
    if (add && b->world) {
        if (world->jolt_id(b) == physics::kNoBody) ++state().not_in_jolt;
        else ++state().in_jolt;
    }
    take_sleep(their_world);
    compare_after(w, theirs, ours);
    compare_world(w.d, their_world, *world);
}
WATCHED(add_body)
    in_world(c, kAdd, c.args[0], true, c.args[1] != 0);
END
WATCHED(remove_body)
    in_world(c, kRemove, c.args[1], false, false);
END
void phantom(guest::Call& c, Call k, bool add) {
    const addr their_world = c.r.ecx, who = c.args[0];
    Watch w(k);
    World* const world = world_of(their_world);
    if (!world) {
        ++w.n.unknown;
        return original(c);
    }
    take_world(their_world, *world);
    add ? world->add_phantom(who) : world->remove_phantom(who);
    original(c);
    compare_world(w.d, their_world, *world);
    if (!w.d.text.empty()) copy_list(their_world + 0xb0, guest::to_guest(&world->record()) + 0xb0, 4);
}
WATCHED(add_phantom)
    phantom(c, kAddPhantom, true);
END
WATCHED(remove_phantom)
    phantom(c, kRemovePhantom, false);
END
WATCHED(refilter)
    const addr their_world = c.r.ecx, theirs = c.args[0];
    Watch w(kFilter);
    World* const world = world_of(their_world);
    const addr ours = world ? twin_of(theirs, w) : 0;
    if (!ours) return original(c);
    world->refilter(guest::ptr<Body>(ours));
    original(c);
    compare_after(w, theirs, ours);
END
// Havok does what waited: so does ours, at the same moment. Not only for calls of the game.
void run_queue(guest::Call& c) {
    const std::lock_guard guard(state().lock);
    const addr their_world = c.r.ecx;
    World* const world = world_of(their_world);
    if (!world || !world->waiting()) return original(c);
    Watch w(kQueue);
    original(c);
    take_world(their_world, *world);
    world->run_waiting();
    compare_world(w.d, their_world, *world);
    for (const auto& [theirs, ours] : state().bodies)
        if (ref<addr>(theirs + 8) == their_world || guest::ptr<Body>(ours)->world == guest::to_guest(&world->record())) compare_after(w, theirs, ours);
}
// The step is Havok's: afterwards ours takes over places, speeds and sleep.
void step(guest::Call& c) {
    const std::lock_guard guard(state().lock);
    Watch w(kStep);
    const addr their_world = c.r.ecx;
    original(c);
    World* const world = world_of(their_world);
    if (!world) return;
    take_world(their_world, *world);
    for (const auto& [theirs, ours] : state().bodies) {
        if (ref<addr>(theirs + 8) != their_world) continue;
        Body* const b = guest::ptr<Body>(ours);
        const addr m = ref<addr>(theirs + 0x50);
        if (kind_of_theirs(m) != motion_kind(*b)) {
            w.d.note("motion kind changed in the step");
            take_over(theirs, ours);
        }
        std::memcpy(guest::ptr(b->motion + 0x10), guest::ptr(m + 0x10), 0xb0);
        std::memcpy(guest::ptr(b->motion + 0xd0), guest::ptr(m + 0xd0), 0x20);
        world->note_sleep(b, their_sleep(theirs));
        world->follow(b);
    }
}

constexpr port::Binding method(addr at, const char* name, guest::Handler run, uint8_t arguments, bool gives = true) {
    return {"xmen", at, name, run, port::Convention::Thiscall, gives ? port::Result::Dword : port::Result::None, arguments,
        gives ? port::At::Eax : port::At::None, false};
}
constexpr port::Binding kBindings[] = {
    method(0x6fbc30, "bodies::watch_body_info", &body_info, 0),
    method(0x6fae20, "bodies::watch_make_body", &make, 1),
    method(0x6fa8d0, "bodies::watch_delete_body", &delete_body, 1),
    method(0x6faa70, "bodies::watch_motion_type", &motion_type, 3, false),
    method(0x6fbab0, "bodies::watch_set_property", &add_property, 3, false),
    method(0x6fb9f0, "bodies::watch_remove_property", &drop_property, 2),
    method(0x6fae00, "bodies::watch_set_transform", &transform, 1, false),
    method(0x6fadb0, "bodies::watch_set_position", &position, 1, false),
    method(0x6fadd0, "bodies::watch_set_place_and_turn", &place_and_turn, 2, false),
    method(0x6f4ed0, "bodies::watch_wake", &wake_body, 0, false),
    method(0x6f4f00, "bodies::watch_sleep", &sleep_body, 0, false),
    method(0x6f5010, "bodies::watch_add_entity_listener", &add_entity_listener, 1, false),
    method(0x6f4e10, "bodies::watch_remove_entity_listener", &remove_entity_listener, 1, false),
    method(0x6f5080, "bodies::watch_add_collision_listener", &add_collision_listener, 1, false),
    method(0x6f4e60, "bodies::watch_remove_collision_listener", &remove_collision_listener, 1, false),
    method(0x6fbed0, "bodies::watch_velocity", &velocity, 1, false),
    method(0x6fbf00, "bodies::watch_spin", &spin, 1, false),
    method(0x6fbf30, "bodies::watch_impulse", &impulse, 1, false),
    method(0x706980, "bodies::watch_sphere_impulse_at", &impulse_at, 2, false),
    method(0x708b60, "bodies::watch_box_impulse_at", &impulse_at, 2, false),
    method(0x706930, "bodies::watch_sphere_inertia", &inertia, 1, false),
    method(0x7089c0, "bodies::watch_box_inertia", &inertia, 1, false),
    method(0x6fbd70, "bodies::watch_mass", &mass, 0, false),
    method(0x6f6df0, "bodies::watch_make_world", &make_world, 2),
    method(0x6f9900, "bodies::watch_end_world", &end_world, 1),
    method(0x6f6040, "bodies::watch_add_body", &add_body, 2),
    method(0x6f61e0, "bodies::watch_remove_body", &remove_body, 2),
    method(0x6f6870, "bodies::watch_add_phantom", &add_phantom, 1),
    method(0x6f6450, "bodies::watch_remove_phantom", &remove_phantom, 1, false),
    method(0x6f7ae0, "bodies::watch_refilter", &refilter, 3, false),
    method(0x6f5f60, "bodies::watch_run_queue", &run_queue, 0, false),
    method(0x6f5e80, "bodies::watch_step", &step, 1),
};
} // namespace

std::span<const port::Binding> bindings() { return kBindings; }
void start() {
    // Ours lie apart from the game's physics memory, so that its blocks stay where they would be.
    use_body_heap({[](uint32_t bytes, uint32_t) { return guest::alloc(bytes, false); }, [](addr block, uint32_t, uint32_t) { guest::free(block); }});
    use_foreign_objects(true);
    use_tell([](addr, uint32_t, addr) { ++state().told; }); // Havok tells the game's listeners
}
void write(const char* path) {
    const std::lock_guard guard(state().lock);
    std::ofstream o(path, std::ios::app);
    const State& s = state();
    o << std::format("Our bodies and world beside Havok's\nbodies made {}, words compared {}, lists compared {} differing {}, listeners that ours would tell {}, "
                     "added to Jolt {} without a counterpart {}\n",
        s.bodies_made, s.fields, s.lists, s.lists_differing, s.told, s.in_jolt, s.not_in_jolt);
    for (uint32_t i = 0; i < kCalls; ++i) {
        const Count& n = s.counts[i];
        o << std::format("{}: calls {}, differing {}, differed before {}, of unknown objects {}\n", kNames[i], n.calls, n.differing, n.drift, n.unknown);
        if (!n.first.empty()) o << "  first: " << n.first << "\n";
        if (!n.first_drift.empty()) o << "  first before: " << n.first_drift << "\n";
    }
}
} // namespace xmn::bodies::compare
