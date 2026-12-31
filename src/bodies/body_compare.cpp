#include "bodies/body_compare.h"
#include "bodies/body.h"
#include "bodies/shape.h"
#include "bodies/world.h"
#include "runtime/guest.h"
#include <algorithm>
#include <bit>
#include <cstring>
#include <format>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace xmn::bodies::beside {
void property(addr theirs, uint32_t key, bool removal, const uint32_t* value, bool after);
namespace {
using guest::ref;
constexpr addr kHavokFrom = 0x6c0000, kHavokTo = 0x780000; // where Havok's code lies in the program
constexpr addr kCodeFrom = 0x401000, kCodeTo = 0x7ab000;   // all of the program's code
// The tables of Havok's motions, by MotionKind from Sphere on.
constexpr addr kHavokBody = 0x7f2e60, kHavokEntity = 0x7f2738; // its table, and the one it has while it ends
constexpr addr kHavokMotions[] = {0x7f2d64, 0x7f2de4, 0x7f3634, 0x7f36b4, 0x7f357c, 0x7f34f4};

enum Call : uint32_t {
    kInfo, kMake, kDestroy, kMotionType, kSetProperty, kRemoveProperty, kTransform, kPosition, kPlaceAndTurn, kWake, kSleep, kAddEntityListener,
    kRemoveEntityListener, kAddCollisionListener, kRemoveCollisionListener, kSpeed, kSpin, kPush, kPushAt, kInertia, kMass, kMakeWorld, kEndWorld, kAdd,
    kRemove, kAddPhantom, kRemovePhantom, kFilter, kQueue, kStep, kSetMass, kSetMassInverse, kSetInertia, kSetCentre, kAddMany, kRemoveMany, kSetShape, kBodyCentre,
    kJoined, kCalls
};
constexpr const char* kNames[kCalls] = {"body info", "make body", "delete body", "motion type", "set property", "remove property", "set transform",
    "set position", "set place and turn", "wake", "sleep", "add entity listener", "remove entity listener", "add collision listener",
    "remove collision listener", "set velocity", "set spin", "impulse", "impulse at a place", "inertia in the world", "mass", "make world",
    "end world", "add body", "remove body", "add phantom", "remove phantom", "refilter", "run the queue", "step", "set mass", "set inverse mass",
    "set inertia", "set centre of mass", "add bodies", "remove bodies", "set shape", "body's centre of mass", "body under a call of joints"};
struct Count {
    uint64_t calls = 0, differing = 0, drift = 0, unknown = 0; // drift: the state differed before the call already
    std::string first, first_drift;
};
void example(std::string& kept, const std::string& text) {  // the first few, one to a line
    if (std::ranges::count(kept, '\n') < 4 && kept.find(text) == std::string::npos) kept += "  " + text + "\n";
}
struct State {
    std::recursive_mutex lock;
    Count counts[kCalls];
    std::unordered_map<addr, addr> bodies;                 // theirs -> ours
    std::unordered_map<addr, addr> motions;                // their motion -> their body
    std::unordered_map<addr, int32_t> pairs;               // their body -> its pairs when ours last took its users
    std::vector<addr> busy;                                // bodies that a watched call is working on
    std::unordered_map<addr, std::unique_ptr<World>> worlds;   // by their world
    uint64_t reshaped = 0;                                 // shapes that Havok's ragdoll code wrote into bodies itself
    uint64_t bodies_made = 0, fields = 0, lists = 0, lists_differing = 0, told = 0, in_jolt = 0, not_in_jolt = 0;
    std::map<std::string, uint64_t> without_jolt;          // why: shape and motion
    std::vector<addr> deaths;                              // while covered
};
State& state() {
    static State s;
    return s;
}
thread_local int t_depth = 0;                              // inside a function of Havok that is watched here
thread_local int t_replay = 0;                             // Havok does what ours does by itself: a queue, a world made or ended
thread_local bool t_stepping = false;
thread_local int t_covered = 0;                            // the comparison of joints does on ours what Havok does now
thread_local addr t_dying = 0;                             // a body that is being deleted: Havok has let go of parts of it already

// A call that sets a value is the game's when its code is not Havok's, or when no watched function of Havok runs. In a step Havok's own code
// calls many of them: there only the game's code counts, and what the step has done by then is taken over first.
// Called by code of the game's program that is not Havok's.
bool game_code(addr back) { return back >= kCodeFrom && back < kCodeTo && (back < kHavokFrom || back >= kHavokTo); }
bool from_the_game(const guest::Call& c) {
    const addr back = c.args[-1];
    if (t_replay || t_depth || t_covered) return game_code(back); // else a jump on within a watched original, from a place outside of the code
    return !t_stepping || back < kHavokFrom || back >= kHavokTo; // outside of a step every caller counts, ours too
}
void original(guest::Call& c) {
    ++t_depth;
    port::run_original(c);
    --t_depth;
}
void replayed(guest::Call& c) {
    ++t_replay;
    original(c);
    --t_replay;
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
        if (std::memcmp(guest::ptr(theirs + at), guest::ptr(ours + at), bytes) == 0) return;
        for (uint32_t i = 0; i < bytes; ++i)
            if (ref<uint8_t>(theirs + at + i) != ref<uint8_t>(ours + at + i)) {
                const uint32_t word = (at + i) & ~3u;
                return note(std::format("{} +{:x}: original {:x} ours {:x}", what, word, ref<uint32_t>(theirs + word), ref<uint32_t>(ours + word)));
            }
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
    d.same("motion", theirs, ours, 4, 4);                  // size, users (+08 is the step's)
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
World* world_of(addr theirs);
// The changes that wait in a world keep a reference to their bodies, and Havok has some of its own that wait (pairs to look at again). So of a body's
// users, those of the queues are told apart: this is what ours must have more than theirs.
int32_t queue_refs(addr theirs, addr ours) {
    int32_t n = 0;
    for (const auto& [their_world, world] : state().worlds) {
        const addr queue = ref<addr>(their_world + 0x80);
        for (int32_t i = 0; i < ref<int32_t>(queue + 4); ++i) {
            const addr op = ref<addr>(queue) + 16 * uint32_t(i);
            n -= (ref<addr>(op + 4) == theirs) + (ref<addr>(op + 8) == theirs);
        }
        n += world->holds(ours);
    }
    return n;
}
bool their_sleep(addr theirs) {
    const addr island = ref<addr>(theirs + 0x54);
    return island && !ref<uint8_t>(island + 0x28);
}
void compare_body(Difference& d, addr theirs, addr ours) {
    d.same("body", theirs, ours, 4, 2);                    // size
    d.equal("users", uint16_t(ref<uint16_t>(theirs + 6) + queue_refs(theirs, ours)), ref<uint16_t>(ours + 6));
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
void take_membership(addr theirs, addr ours) {             // ours comes into its world or leaves it, as Havok's did
    Body* const b = guest::ptr<Body>(ours);
    const addr their_world = ref<addr>(theirs + 8);
    if ((their_world != 0) == (b->world != 0)) return;
    World* const w = their_world ? world_of(their_world) : World::of(b->world);
    if (!w) return;
    const int32_t locked = std::exchange(w->record().locked, 0);
    if (their_world) w->add(b, !ref<uint32_t>(theirs + 0x54) || ref<uint8_t>(ref<addr>(theirs + 0x54) + 0x28));
    else w->remove(b);
    w->record().locked = locked;
}
void take_over(addr theirs, addr ours) {                   // every field: after a difference, so that it is told once
    take_membership(theirs, ours);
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
    ref<uint16_t>(ours + 6) = uint16_t(ref<uint16_t>(theirs + 6) + queue_refs(theirs, ours));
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
// The changes that wait in Havok's queue, of the kinds that ours has: add, remove, motion type, shape, a ragdoll's two, joints' two, the phantoms'
// two, moved. The others are Havok's own business (pairs, filters).
uint32_t waiting_of(addr their_world) {
    const addr queue = ref<addr>(their_world + 0x80);
    uint32_t n = 0;
    for (int32_t i = 0; i < ref<int32_t>(queue + 4); ++i) {
        const uint8_t op = ref<uint8_t>(ref<addr>(queue) + 16 * uint32_t(i));
        n += op == 1 || op == 2 || op == 4 || op == 5 || op == 6 || op == 7 || op == 8 || op == 9 || op == 0xd || op == 0xe || op == 0x15;
    }
    return n;
}
void compare_world(Difference& d, addr theirs, World& w) {
    const addr ours = guest::to_guest(&w.record());
    d.same("world", theirs, ours, 0x20, 0x10);
    d.same("world", theirs, ours, 0x78, 4);
    d.list("phantoms", theirs + 0xb0, ours + 0xb0, 4, 1);
    d.equal("waiting", waiting_of(theirs), uint32_t(w.waiting()));
}

// ---- one call ------------------------------------------------------------------------------------------------------------------------------------
struct Watch {
    Count& n;
    Difference d;
    bool nested = false;                                   // made inside another call on the same body: the outer one compares
    explicit Watch(Call k) : n(state().counts[k]) { ++n.calls; }
    ~Watch() {
        if (d.text.empty()) return;
        ++n.differing;
        example(n.first, d.text);
    }
};
// What the step decides: places, speeds and sleep.
void catch_up(addr theirs, addr ours) {
    Body* const b = guest::ptr<Body>(ours);
    const addr m = ref<addr>(theirs + 0x50);
    if (kind_of_theirs(m) != motion_kind(*b)) return;
    std::memcpy(guest::ptr(b->motion + 0x10), guest::ptr(m + 0x10), 0xb0);
    std::memcpy(guest::ptr(b->motion + 0xd0), guest::ptr(m + 0xd0), 0x20);
    if (World* const w = b->world ? World::of(b->world) : nullptr) w->note_sleep(b, their_sleep(theirs)), w->follow(b);
}
// The pairs that Havok's broad phase found (+38) count among a body's users. Only Havok has them so far.
int32_t pairs_of(addr theirs) { return ref<int32_t>(theirs + 0x3c); }
void forget(addr theirs) {                                 // the body is gone, and ours goes with it
    const auto at = state().bodies.find(theirs);
    if (at == state().bodies.end()) return;
    const addr ours = at->second;
    Body* const b = guest::ptr<Body>(ours);
    if (World* const w = b->world ? World::of(b->world) : nullptr) {
        const int32_t locked = std::exchange(w->record().locked, 0);
        w->remove(b);
        w->record().locked = locked;
    }
    destroy(b, false);
    guest::free(ours);
    std::erase_if(state().motions, [&](const auto& m) { return m.second == theirs; });
    state().bodies.erase(theirs);
    state().pairs.erase(theirs);
}
// The twin of a body, with what the game wrote; 0: not one that we saw being made. A difference that is there before the call is counted and ended.
addr twin_of(addr theirs, Watch& w) {
    const auto at = state().bodies.find(theirs);
    if (at == state().bodies.end()) {
        ++w.n.unknown;
        example(w.n.first_drift, std::format("no twin of {:x}, table {:x}", theirs, ref<addr>(theirs)));
        return 0;
    }
    const addr ours = at->second;
    if ((ref<addr>(theirs) != kHavokBody && ref<addr>(theirs) != kHavokEntity) || uint32_t(kind_of_theirs(ref<addr>(theirs + 0x50))) == 0) {
        ++w.n.unknown;                                     // it ended where we could not see it
        forget(theirs);
        return 0;
    }
    // Inside another call the record is half made: Havok counts the body once more while it works on it.
    if (std::ranges::count(state().busy, theirs)) {
        w.nested = true;
        return ours;
    }
    state().pairs[theirs] = pairs_of(theirs);
    take_writes(theirs, ours);
    if (ref<addr>(theirs + 0x14) != ref<addr>(ours + 0x14)) {   // 0x717bf0, which gives a ragdoll's body a shifted shape
        ref<addr>(ours + 0x14) = ref<addr>(theirs + 0x14);
        ++state().reshaped;
    }
    if (const Body& b = *guest::ptr<Body>(ours); b.world)
        if (World* const world = World::of(b.world)) {
            const addr their_world = ref<addr>(theirs + 8);
            if (their_world) take_world(their_world, *world);
        }
    if (t_stepping) catch_up(theirs, ours);
    if (const Body* const b = guest::ptr<Body>(ours); b->world)    // Havok's islands fall asleep and wake as the step and it decide
        if (World* const world = World::of(b->world)) world->note_sleep(b, their_sleep(theirs));
    Difference before;
    compare_body(before, theirs, ours);
    if (!before.text.empty()) {
        ++w.n.drift;
        example(w.n.first_drift, before.text);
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
    if (w.nested) return;
    int32_t& seen = state().pairs[theirs];                 // a call inside this one has taken the users over by now
    ref<uint16_t>(ours + 6) = uint16_t(ref<uint16_t>(ours + 6) + pairs_of(theirs) - seen);
    seen = pairs_of(theirs);
    compare_body(w.d, theirs, ours);
    if (!w.d.text.empty()) take_over(theirs, ours);
}
// While it lives, a watched call is at work on this body.
struct Busy {
    explicit Busy(addr theirs) { state().busy.push_back(theirs); }
    ~Busy() { state().busy.pop_back(); }
    Busy(const Busy&) = delete;
    Busy& operator=(const Busy&) = delete;
};
// Havok's islands belong to its step: when a call puts a body into another one, its sleep and the times of its sweep follow the island.
void take_island(addr theirs, addr ours) {
    Body* const b = guest::ptr<Body>(ours);
    World* const w = b->world ? World::of(b->world) : nullptr;
    if (!w || !ref<addr>(theirs + 8)) return;
    w->note_sleep(b, their_sleep(theirs));
    const addr m = ref<addr>(theirs + 0x50);
    ref<uint32_t>(b->motion + 0x5c) = ref<uint32_t>(m + 0x5c);
    ref<uint32_t>(b->motion + 0x6c) = ref<uint32_t>(m + 0x6c);
}
// A change of one body that needs nothing from the world.
template <class F> void on_body(guest::Call& c, Call k, addr theirs, F&& mirror, bool moves_islands = false) {
    Watch w(k);
    if (theirs == t_dying)                                 // only the lists are left to compare
        if (const auto at = state().bodies.find(theirs); at != state().bodies.end()) {
            mirror(guest::ptr<Body>(at->second), w);
            original(c);
            w.d.list("collision listeners", theirs + 0x94, at->second + 0x94, 4, 1);
            w.d.list("entity listeners", theirs + 0xac, at->second + 0xac, 4, 1);
            return;
        }
    const addr ours = twin_of(theirs, w);
    if (!ours) return original(c);
    mirror(guest::ptr<Body>(ours), w);
    {
        const Busy busy(theirs);
        original(c);
    }
    if (moves_islands) take_island(theirs, ours);
    compare_after(w, theirs, ours);
}
World* world_of_ours(const Body* b) { return b->world ? World::of(b->world) : nullptr; }

// WATCHED: calls that set a value. MADE: calls that make, end and move about objects; those count whoever makes them.
#define WATCHED(name) \
    void name(guest::Call& c) { \
        const std::lock_guard guard(state().lock); \
        if (!from_the_game(c)) return original(c);
#define MADE(name) \
    void name(guest::Call& c) { \
        const std::lock_guard guard(state().lock); \
        if ((t_replay || t_covered) && !game_code(c.args[-1])) return original(c);
#define END }

WATCHED(body_info)
    Watch w(kInfo);
    BodyInfo ours = *guest::ptr<BodyInfo>(c.r.ecx);
    start_body_info(&ours);
    const addr at = c.r.ecx;
    original(c);
    if (std::memcmp(guest::ptr(at), &ours, sizeof ours) != 0) w.d.note("original " + words(at, sizeof ours));
END
MADE(make)
    Watch w(kMake);
    const addr theirs = c.r.ecx, info = c.args[0];
    const addr ours = guest::alloc(sizeof(Body));
    guest::ptr<Body>(ours)->bytes = ref<uint16_t>(theirs + 4);
    forget(theirs);                                        // one that ended unseen lay there
    make_body(ours, guest::ptr<BodyInfo>(info));
    original(c);
    state().bodies[theirs] = ours;
    ++state().bodies_made;
    compare_after(w, theirs, ours);
END
void delete_body(guest::Call& c) {
    const std::lock_guard guard(state().lock);
    const addr theirs = c.r.ecx;
    if (t_covered) state().deaths.push_back(theirs);
    if ((t_replay || t_covered) && !game_code(c.args[-1])) return original(c);
    Watch w(kDestroy);
    const auto at = state().bodies.find(theirs);
    if (at == state().bodies.end()) {
        ++w.n.unknown;
        return original(c);
    }
    const addr before = std::exchange(t_dying, theirs);
    original(c);                                           // tells the listeners, which may take themselves off
    t_dying = before;
    forget(theirs);
END
MADE(motion_type)
    const uint32_t type = c.args[0], activation = c.args[1];
    on_body(c, kMotionType, c.r.ecx, [&](Body* b, Watch&) { set_motion_of(b, type, activation != 0); }, true);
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
MADE(add_entity_listener)
    listener(c, kAddEntityListener, &Body::entity_listeners, true);
END
MADE(remove_entity_listener)
    listener(c, kRemoveEntityListener, &Body::entity_listeners, false);
END
MADE(add_collision_listener)
    listener(c, kAddCollisionListener, &Body::collision_listeners, true);
END
MADE(remove_collision_listener)
    listener(c, kRemoveCollisionListener, &Body::collision_listeners, false);
END
// A virtual function of a motion: the body that has it.
template <class F> void on_motion(guest::Call& c, Call k, F&& mirror) {
    const addr motion = c.r.ecx;
    const auto at = state().motions.find(motion);
    if (at == state().motions.end() || !state().bodies.contains(at->second) || ref<addr>(at->second + 0x50) != motion) {
        if (uint32_t(kind_of_theirs(motion)) == 0) return original(c); // another class with the same function
        Watch w(k);
        ++w.n.unknown;
        example(w.n.first_drift, std::format("no body for motion {:x}, table {:x}, called from {:x}", motion, ref<addr>(motion), c.args[-1]));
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
WATCHED(set_the_mass)
    const float v = std::bit_cast<float>(c.args[0]);
    on_motion(c, kSetMass, [&](Motion& m, MotionKind k, Body*, Watch&) { set_mass(m, k, v); });
END
WATCHED(set_the_mass_inverse)
    const float v = std::bit_cast<float>(c.args[0]);
    on_motion(c, kSetMassInverse, [&](Motion& m, MotionKind k, Body*, Watch&) { set_mass_inverse(m, k, v); });
END
WATCHED(set_the_inertia)
    const addr columns = c.args[0];
    on_motion(c, kSetInertia, [&](Motion& m, MotionKind k, Body*, Watch&) { set_inertia_local(m, k, guest::ptr<Vector>(columns)); });
END
WATCHED(set_the_inertia_inverse)
    const addr columns = c.args[0];
    on_motion(c, kSetInertia, [&](Motion& m, MotionKind k, Body*, Watch&) { set_inertia_inverse(m, k, guest::ptr<Vector>(columns)); });
END
WATCHED(set_centre)
    const addr own = c.args[0];
    on_motion(c, kSetCentre, [&](Motion& m, MotionKind, Body*, Watch&) { set_centre_of_mass(m, guest::ptr<Vector>(own)); });
END
WATCHED(motion_position)
    const addr to = c.args[0];
    on_motion(c, kPosition, [&](Motion& m, MotionKind, Body*, Watch&) { set_position(m, guest::ptr<Vector>(to)); });
END
WATCHED(motion_turn)
    const addr to = c.args[0];
    on_motion(c, kPlaceAndTurn, [&](Motion& m, MotionKind, Body*, Watch&) { set_turn(m, guest::ptr<Quaternion>(to)); });
END
WATCHED(motion_place_and_turn)
    const addr to = c.args[0], turn = c.args[1];
    on_motion(c, kPlaceAndTurn, [&](Motion& m, MotionKind, Body*, Watch&) { set_position_and_turn(m, guest::ptr<Vector>(to), guest::ptr<Quaternion>(turn)); });
END
WATCHED(motion_transform)
    const addr to = c.args[0];
    on_motion(c, kTransform, [&](Motion& m, MotionKind, Body*, Watch&) { set_transform(m, guest::ptr<Matrix>(to)); });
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
        example(n.first, "inertia: original " + words(to, 3 * sizeof(Vector)));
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
    replayed(c);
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
    replayed(c);
END
// Whether a body that came into the world is in Jolt too, and if not, what kept it out.
void note_jolt(World& world, const Body* b) {
    if (world.jolt_id(b) != physics::kNoBody) {
        ++state().in_jolt;
        return;
    }
    ++state().not_in_jolt;
    ++state().without_jolt[std::format("shape of kind {}, motion {}", b->shape ? int(kind_of(guest::ptr<Shape>(b->shape))) : -1, int(motion_kind(*b)))];
}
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
    {
        const Busy busy(theirs);
        original(c);
    }
    if (!add) w.d.equal("result", ref<uint8_t>(result), done);
    if (add && b->world) note_jolt(*world, b);
    take_sleep(their_world);
    compare_after(w, theirs, ours);
    compare_world(w.d, their_world, *world);
}
// Havok adds and removes the bodies of a ragdoll together.
void many(guest::Call& c, Call k, bool add, bool activate) {
    const addr their_world = c.r.ecx, list = c.args[0];
    const uint32_t count = c.args[1];
    Watch w(k);
    World* const world = world_of(their_world);
    if (!world) {
        ++w.n.unknown;
        return original(c);
    }
    std::vector<addr> ours, theirs;
    for (uint32_t i = 0; i < count; ++i) {
        const addr t = ref<addr>(list + 4 * i);
        if (const addr o = twin_of(t, w)) theirs.push_back(t), ours.push_back(o);
    }
    take_world(their_world, *world);
    if (add) world->add(ours, activate);
    else world->remove(ours);
    if (add)
        for (const addr o : ours)
            if (const Body* const b = guest::ptr<Body>(o); b->world) note_jolt(*world, b);
    state().busy.insert(state().busy.end(), theirs.begin(), theirs.end());
    original(c);
    state().busy.resize(state().busy.size() - theirs.size());
    take_sleep(their_world);
    for (size_t i = 0; i < ours.size(); ++i) compare_after(w, theirs[i], ours[i]);
    compare_world(w.d, their_world, *world);
}
MADE(add_bodies)
    many(c, kAddMany, true, c.args[2] != 0);
END
MADE(remove_bodies)
    many(c, kRemoveMany, false, false);
END
MADE(body_centre)
    const addr own = c.args[0];
    on_body(c, kBodyCentre, c.r.ecx, [&](Body* b, Watch&) { set_centre(b, guest::ptr<Vector>(own)); });
END
MADE(shape_change)
    const addr shape = c.args[0];
    on_body(c, kSetShape, c.r.ecx, [&](Body* b, Watch&) {
        if (World* const world = world_of_ours(b)) world->set_shape(b, shape);
        else set_shape(b, shape);
    });
END
MADE(add_body)
    in_world(c, kAdd, c.args[0], true, c.args[1] != 0);
END
MADE(remove_body)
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
MADE(add_phantom)
    phantom(c, kAddPhantom, true);
END
MADE(remove_phantom)
    phantom(c, kRemovePhantom, false);
END
WATCHED(refilter)                                          // inside another call Havok's own, while it counts the body once more
    const addr their_world = c.r.ecx, theirs = c.args[0];
    Watch w(kFilter);
    World* const world = world_of(their_world);
    const addr ours = world ? twin_of(theirs, w) : 0;
    if (!ours) return original(c);
    world->refilter(guest::ptr<Body>(ours));
    original(c);
    compare_after(w, theirs, ours);
END
// Havok does what waited: so does ours, at the same moment. This is not a call of the game, and the calls that Havok makes for it are not watched.
void run_queue(guest::Call& c) {
    const std::lock_guard guard(state().lock);
    const addr queue = c.r.ecx;
    addr their_world = 0;
    for (const auto& [theirs, world] : state().worlds)
        if (ref<addr>(theirs + 0x80) == queue) their_world = theirs;
    World* const world = world_of(their_world);
    if (!world) return replayed(c);
    Watch w(kQueue);
    w.d.equal("waiting", waiting_of(their_world), uint32_t(world->waiting()));
    std::vector<addr> here;
    for (const auto& [theirs, ours] : state().bodies)
        if ((ref<addr>(theirs + 8) == their_world || guest::ptr<Body>(ours)->world) && !std::ranges::count(state().busy, theirs))
            here.push_back(theirs), state().pairs[theirs] = pairs_of(theirs), take_writes(theirs, ours);
    if (t_stepping)
        for (const addr theirs : here) catch_up(theirs, state().bodies.at(theirs));
    state().busy.insert(state().busy.end(), here.begin(), here.end()); // their queue holds references until its end
    replayed(c);
    state().busy.resize(state().busy.size() - here.size());
    take_world(their_world, *world);
    world->record().locked = 0;
    world->run_waiting();
    compare_world(w.d, their_world, *world);
    for (const addr theirs : here)
        if (const auto at = state().bodies.find(theirs); at != state().bodies.end()) take_island(theirs, at->second), compare_after(w, theirs, at->second);
}
// The step is Havok's: afterwards ours takes over places, speeds and sleep.
void step(guest::Call& c) {
    const std::lock_guard guard(state().lock);
    Watch w(kStep);
    const addr their_world = c.r.ecx;
    t_stepping = true;
    port::run_original(c);
    t_stepping = false;
    World* const world = world_of(their_world);
    if (!world) return;
    take_world(their_world, *world);
    for (const auto& [theirs, ours] : state().bodies) {
        if (ref<addr>(theirs + 8) != their_world) continue;
        if (kind_of_theirs(ref<addr>(theirs + 0x50)) != motion_kind(*guest::ptr<Body>(ours))) {
            w.d.note("motion kind changed in the step");
            take_over(theirs, ours);
        }
        catch_up(theirs, ours);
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
    method(0x6fbd30, "bodies::watch_set_mass", &set_the_mass, 1, false),
    method(0x7087d0, "bodies::watch_set_box_mass", &set_the_mass, 1, false),
    method(0x6fbda0, "bodies::watch_set_mass_inverse", &set_the_mass_inverse, 1, false),
    method(0x708af0, "bodies::watch_set_box_mass_inverse", &set_the_mass_inverse, 1, false),
    method(0x706870, "bodies::watch_set_sphere_inertia", &set_the_inertia, 1, false),
    method(0x7088e0, "bodies::watch_set_box_inertia", &set_the_inertia, 1, false),
    method(0x7068e0, "bodies::watch_set_sphere_inertia_inverse", &set_the_inertia_inverse, 1, false),
    method(0x708990, "bodies::watch_set_box_inertia_inverse", &set_the_inertia_inverse, 1, false),
    method(0x6fbdb0, "bodies::watch_set_centre", &set_centre, 1, false),
    method(0x6fbdd0, "bodies::watch_motion_position", &motion_position, 1, false),
    method(0x6fbdf0, "bodies::watch_motion_turn", &motion_turn, 1, false),
    method(0x6fbe10, "bodies::watch_motion_place_and_turn", &motion_place_and_turn, 2, false),
    method(0x6fbe30, "bodies::watch_motion_transform", &motion_transform, 1, false),
    method(0x6f7ef0, "bodies::watch_add_bodies", &add_bodies, 3, false),
    method(0x6f8400, "bodies::watch_remove_bodies", &remove_bodies, 2, false),
    method(0x6faae0, "bodies::watch_set_shape", &shape_change, 1),
    method(0x6fac20, "bodies::watch_body_centre", &body_centre, 1, false),
    method(0x6f6df0, "bodies::watch_make_world", &make_world, 2),
    method(0x6f9900, "bodies::watch_end_world", &end_world, 1),
    method(0x6f6040, "bodies::watch_add_body", &add_body, 2),
    method(0x6f61e0, "bodies::watch_remove_body", &remove_body, 2),
    method(0x6f6870, "bodies::watch_add_phantom", &add_phantom, 1),
    method(0x6f6450, "bodies::watch_remove_phantom", &remove_phantom, 1, false),
    method(0x6f7ae0, "bodies::watch_refilter", &refilter, 3, false),
    method(0x702640, "bodies::watch_run_queue", &run_queue, 0, false),
    method(0x6f5e80, "bodies::watch_step", &step, 1),
};
} // namespace

void property(addr theirs, uint32_t key, bool removal, const uint32_t* value, bool after) {
    static std::optional<Watch> w;                         // of the change that is under way
    static addr ours;
    static uint32_t found[2];
    const std::lock_guard guard(state().lock);
    if (t_replay) return;
    if (!after) {
        w.reset();
        if (!state().bodies.contains(theirs)) return;      // a phantom
        w.emplace(removal ? kRemoveProperty : kSetProperty);
        ours = twin_of(theirs, *w);
        Body* const b = guest::ptr<Body>(ours);
        if (removal) take_property(b, found, key);
        else set_property(b, key, value[0], value[1]);
        return;
    }
    if (!w) return;
    if (removal) w->d.equal("value", value[0], found[0]), w->d.equal("value, second word", value[1], found[1]);
    compare_after(*w, theirs, ours);
    w.reset();
}

std::recursive_mutex& lock() { return state().lock; }
addr twin_body(addr theirs) {
    const auto at = state().bodies.find(theirs);
    return at == state().bodies.end() ? 0 : at->second;
}
World* twin_world(addr theirs) { return world_of(theirs); }
bool replaying() { return t_replay != 0; }
Covered::Covered() { ++t_covered; }
Covered::~Covered() { --t_covered; }
std::vector<addr> take_deaths() { return std::exchange(state().deaths, {}); }
void forget_body(addr theirs) { forget(theirs); }
bool before_body(addr theirs) {
    Watch w(kJoined);
    return twin_of(theirs, w) != 0;
}
std::string after_body(addr theirs) {
    const addr ours = twin_body(theirs);
    Watch w(kJoined);
    compare_after(w, theirs, ours);
    return w.d.text;
}
std::string check_world(addr theirs) {
    World* const world = world_of(theirs);
    Difference d;
    compare_world(d, theirs, *world);
    if (!d.text.empty()) copy_list(theirs + 0xb0, guest::to_guest(&world->record()) + 0xb0, 4);
    return d.text;
}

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
                     "added to Jolt {} without a counterpart {}, shapes written by Havok's ragdoll code {}\n",
        s.bodies_made, s.fields, s.lists, s.lists_differing, s.told, s.in_jolt, s.not_in_jolt, s.reshaped);
    for (const auto& [why, n] : s.without_jolt) o << std::format("without a counterpart: {} ({})\n", why, n);
    for (uint32_t i = 0; i < kCalls; ++i) {
        const Count& n = s.counts[i];
        o << std::format("{}: calls {}, differing {}, differed before {}, of unknown objects {}\n", kNames[i], n.calls, n.differing, n.drift, n.unknown);
        if (!n.first.empty()) o << " after the call:\n" << n.first;
        if (!n.first_drift.empty()) o << " before the call:\n" << n.first_drift;
    }
}
} // namespace xmn::bodies::beside

namespace xmn::bodies {
void watch_property(uint32_t world_object, uint32_t key, bool removal, const uint32_t* value, bool after) {
    beside::property(world_object, key, removal, value, after);
}
} // namespace xmn::bodies
