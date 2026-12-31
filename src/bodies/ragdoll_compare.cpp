#include "bodies/ragdoll_compare.h"
#include "bodies/body_compare.h"
#include "bodies/ragdoll_objects.h"
#include "bodies/shape.h"
#include "runtime/guest.h"
#include <algorithm>
#include <cstring>
#include <format>
#include <fstream>
#include <map>
#include <mutex>
#include <optional>
#include <random>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace xmn::bodies::ragdolls {
namespace {
using guest::addr, guest::ref;

enum Call : uint32_t {
    kRagdollData, kLimitedData, kHingeData, kPlaceHinge, kEndData, kMakeJoint, kEndJoint, kMakeRagdoll, kEndRagdoll, kPut, kTake, kAddJoint,
    kRemoveJoint, kFrame, kCalls
};
constexpr const char* kNames[kCalls] = {"ragdoll joint data", "limited hinge data", "hinge data", "place hinge", "delete joint data", "make joint",
    "delete joint", "make ragdoll", "delete ragdoll", "put ragdoll", "take ragdoll", "add joint", "remove joint", "move a body's frame"};
constexpr addr kHavokRagdollData = 0x7f090c, kHavokLimitedData = 0x7f2ff0, kHavokHingeData = 0x7f30f0;
constexpr addr kStartHinge = 0x6fe270, kPlaceHingeAt = 0x6fe2c0;
constexpr uint32_t kRagdollDataBytes = 0x90, kLimitedDataBytes = 0x90, kHingeDataBytes = 0x60, kMadeUpHinges = 512;
addr take_apart(uint32_t bytes) {                          // our shapes lie apart from the game's physics memory
    const addr memory = guest::alloc(bytes);
    ref<uint16_t>(memory + 4) = uint16_t(bytes);
    return memory;
}

struct Count {
    uint64_t calls = 0, differing = 0, drift = 0, unknown = 0; // drift: a body differed before the call already
    std::string first;
};
struct State {
    Count counts[kCalls];
    std::unordered_map<addr, addr> data, joints, ragdolls; // theirs -> ours
    std::unordered_set<addr> died;                         // data and joints that Havok ended while `noting`
    bool noting = false;                                   // Havok does by itself what the caller has done or will do on ours
    std::optional<beside::Covered> framing;                // while Havok moves a frame
    addr unmoved = 0;                                      // the shape of our body before the move
    uint64_t words = 0, waiting = 0, made_up = 0;
    std::map<Kind, uint64_t> shapes;                       // of the moved bodies, after the move
};
State& state() {
    static State s;
    return s;
}

// ---- comparing ----------------------------------------------------------------------------------------------------------------------------------
struct Watch {
    Count& n;
    std::string first;
    explicit Watch(Call k) : n(state().counts[k]) { ++n.calls; }
    ~Watch() {
        if (first.empty()) return;
        ++n.differing;
        if (std::ranges::count(n.first, '\n') < 4 && n.first.find(first) == std::string::npos) n.first += "  " + first + "\n";
    }
    void note(const std::string& text) {
        if (first.empty()) first = text;
    }
    void same(const char* what, addr theirs, addr ours, uint32_t at, uint32_t bytes) {
        state().words += (bytes + 3) / 4;
        if (std::memcmp(guest::ptr(theirs + at), guest::ptr(ours + at), bytes) == 0) return;
        for (uint32_t i = 0; i < bytes; ++i)
            if (ref<uint8_t>(theirs + at + i) != ref<uint8_t>(ours + at + i)) {
                const uint32_t word = (at + i) & ~3u;
                return note(std::format("{} +{:x}: original {:x} ours {:x}", what, word, ref<uint32_t>(theirs + word), ref<uint32_t>(ours + word)));
            }
    }
    void equal(const char* what, uint32_t theirs, uint32_t ours) {
        ++state().words;
        if (theirs != ours) note(std::format("{}: original {:x}, ours {:x}", what, theirs, ours));
    }
};
addr twin(const std::unordered_map<addr, addr>& of, addr theirs) {
    const auto at = of.find(theirs);
    return at == of.end() ? 0 : at->second;
}
struct Range { uint32_t at, bytes; };
std::span<const Range> written_of(addr their_data) {       // what the constructors and the game write; the rest is what the memory held
    static constexpr Range kRagdoll[] = {{0x0c, 1}, {0x10, 0x78}}, kLimited[] = {{0x0c, 0x0c}, {0x20, 0x70}}, kHinge[] = {{0x10, 0x50}};
    const addr table = ref<addr>(their_data);
    if (table == kHavokRagdollData) return kRagdoll;
    return table == kHavokLimitedData ? std::span<const Range>(kLimited) : std::span<const Range>(kHinge);
}
void compare_data(Watch& w, addr theirs, addr ours) {
    w.same("joint data", theirs, ours, 4, 4);              // size, users
    for (const Range& r : written_of(theirs)) w.same("joint data", theirs, ours, r.at, r.bytes);
}
void sync_data(addr theirs, addr ours) {                   // the game copies and sets the data of a joint itself, and counts users
    ref<uint16_t>(ours + 6) = ref<uint16_t>(theirs + 6);
    for (const Range& r : written_of(theirs)) std::memcpy(guest::ptr(ours + r.at), guest::ptr(theirs + r.at), r.bytes);
}
void sync_joint(addr theirs, addr ours) {
    ref<uint16_t>(ours + 6) = ref<uint16_t>(theirs + 6);
    if (const addr data = twin(state().data, ref<addr>(theirs + 0x0c))) sync_data(ref<addr>(theirs + 0x0c), data);
}
void compare_joint(Watch& w, addr theirs, addr ours) {
    w.same("joint", theirs, ours, 4, 4);
    w.equal("joint in a world", ref<addr>(theirs + 8) != 0, ref<addr>(ours + 8) != 0);
    const addr data = ref<addr>(theirs + 0x0c);
    w.equal("data of the joint", twin(state().data, data), ref<addr>(ours + 0x0c));
    w.equal("first body of the joint", beside::twin_body(ref<addr>(theirs + 0x10)), ref<addr>(ours + 0x10));
    w.equal("second body of the joint", beside::twin_body(ref<addr>(theirs + 0x14)), ref<addr>(ours + 0x14));
    w.same("joint", theirs, ours, 0x18, 2);
    w.same("joint", theirs, ours, 0x1c, 8);                // +24 is where the original's island keeps it
    if (const addr o = twin(state().data, data)) compare_data(w, data, o);
}
std::vector<addr> items_of(addr array) {
    const addr* const at = guest::ptr<addr>(ref<addr>(array));
    return {at, at + ref<int32_t>(array + 4)};
}
void compare_list(Watch& w, const char* what, addr theirs, addr ours, bool of_bodies) {
    w.equal(what, ref<uint32_t>(theirs + 4), ref<uint32_t>(ours + 4));
    w.equal(what, ref<uint32_t>(theirs + 8), ref<uint32_t>(ours + 8));
    if (ref<int32_t>(theirs + 4) != ref<int32_t>(ours + 4)) return;
    const std::vector<addr> a = items_of(theirs), b = items_of(ours);
    for (size_t i = 0; i < a.size(); ++i) w.equal(what, of_bodies ? beside::twin_body(a[i]) : twin(state().joints, a[i]), b[i]);
}
void compare_ragdoll(Watch& w, addr theirs, addr ours) {
    w.same("ragdoll", theirs, ours, 4, 4);
    compare_list(w, "bodies of the ragdoll", theirs + 0x08, ours + 0x08, true);
    compare_list(w, "joints of the ragdoll", theirs + 0x14, ours + 0x14, false);
    w.same("ragdoll", theirs, ours, 0x20, 4);
}
// The shape that the move gave the two bodies: the same kind, and the same in all that the original writes.
void compare_shape(Watch& w, addr theirs, addr ours) {
    if (theirs == ours) return;
    const Kind kind = kind_of(guest::ptr<Shape>(theirs));
    w.equal("kind of the moved shape", uint32_t(kind), uint32_t(kind_of(guest::ptr<Shape>(ours))));
    if (kind != kind_of(guest::ptr<Shape>(ours))) return;
    w.same("moved shape", theirs, ours, 4, 8);             // size, users, the game's word
    const uint32_t bytes = ref<uint16_t>(theirs + 4);
    switch (kind) {
    case Kind::Capsule: return w.same("moved capsule", theirs, ours, 0x0c, 0x24);
    case Kind::Transform: return w.same("moved transform shape", theirs, ours, 0x0c, 0x54);
    case Kind::Shifted:
    case Kind::Placed: w.same("moved shape", theirs, ours, 0x0c, 8); return w.same("moved shape", theirs, ours, 0x20, bytes - 0x20);
    case Kind::Cylinder: w.same("moved cylinder", theirs, ours, 0x0c, 8); return w.same("moved cylinder", theirs, ours, 0x20, bytes - 0x20);
    default: return w.note("a move made a shape of an unexpected kind");
    }
}
bool before_body(Watch& w, addr theirs) {
    if (beside::before_body(theirs)) return true;
    ++w.n.unknown;
    return false;
}
void after_body(Watch& w, addr theirs) {
    const std::string difference = beside::after_body(theirs);
    if (!difference.empty()) w.note("body: " + difference);
}
// The original keeps the joints of a body at the body: those that it is the master of (+6c) and the others (+78). Ours: at the world.
void compare_joints_of_body(Watch& w, const World& world, addr theirs) {
    const addr ours = beside::twin_body(theirs);
    uint32_t n = 0;
    for (const World::Bond& bond : world.joints()) n += (ref<addr>(bond.joint + 0x10) == ours) + (ref<addr>(bond.joint + 0x14) == ours);
    w.equal("joints of a body in the world", uint32_t(ref<int32_t>(theirs + 0x6c) + ref<int32_t>(theirs + 0x78)), n);
}

// ---- data ----------------------------------------------------------------------------------------------------------------------------------------
void forget_data(addr theirs) {
    const auto at = state().data.find(theirs);
    if (at == state().data.end()) return;
    guest::free(at->second);
    state().data.erase(at);
}
void try_hinges();
void make_data(guest::Call& c, Call k, uint32_t bytes, void (*start)(addr)) {
    const std::lock_guard guard(beside::lock());
    if (k == kRagdollData && !state().made_up) try_hinges();
    const addr theirs = c.r.ecx;
    Watch w(k);
    forget_data(theirs);                                   // one that ended unseen lay there
    const addr ours = guest::alloc(bytes);
    ref<uint16_t>(ours + 4) = ref<uint16_t>(theirs + 4);
    start(ours);
    port::run_original(c);
    state().data[theirs] = ours;
    compare_data(w, theirs, ours);
}
void ragdoll_data(guest::Call& c) { make_data(c, kRagdollData, kRagdollDataBytes, [](addr m) { start_ragdoll_data(m); }); }
void limited_data(guest::Call& c) { make_data(c, kLimitedData, kLimitedDataBytes, [](addr m) { start_limited_hinge(m); }); }
void hinge_data(guest::Call& c) { make_data(c, kHingeData, kHingeDataBytes, [](addr m) { start_hinge(m); }); }
void place_hinge_data(guest::Call& c) {
    const std::lock_guard guard(beside::lock());
    const addr theirs = c.r.ecx;
    Watch w(kPlaceHinge);
    const addr ours = twin(state().data, theirs);
    if (!ours) {
        ++w.n.unknown;
        return port::run_original(c);
    }
    sync_data(theirs, ours);
    const auto v = [&](int i) { return guest::ptr<Vector>(c.args[i]); };
    place_hinge(guest::ptr<HingeData>(ours), v(0), v(1), v(2), v(3));
    port::run_original(c);
    compare_data(w, theirs, ours);
}
// Hinges without limits come from the level files, and none of the missions holds one: made up ones are placed by both, once in a run.
void try_hinges() {
    std::mt19937 random(1);
    const auto number = [&]() -> float {
        const uint32_t r = random();
        if (r % 5 == 0) return float(int(r % 7) - 3) * 0.5f;       // zeros and equal sizes, which decide the side
        return float(int32_t(random())) * (1.0f / 0x40000000);
    };
    const addr vectors = guest::alloc(4 * sizeof(Vector));
    for (uint32_t i = 0; i < kMadeUpHinges; ++i) {
        ++state().made_up;
        const addr theirs = guest::alloc(kHingeDataBytes);
        ref<uint16_t>(theirs + 4) = kHingeDataBytes;
        for (uint32_t f = 0; f < 16; ++f) ref<float>(vectors + 4 * f) = number();
        guest::thiscall(kStartHinge, theirs);
        guest::thiscall(kPlaceHingeAt, theirs, {vectors, vectors + 16, vectors + 32, vectors + 48});
        port::virtual_call<void>(guest::ptr(theirs), 0, 0u);
        guest::free(theirs);
    }
    guest::free(vectors);
}
void end_data(guest::Call& c) {
    const std::lock_guard guard(beside::lock());
    const addr theirs = c.r.ecx;
    if (!state().data.contains(theirs)) return port::run_original(c);
    if (state().noting) {
        state().died.insert(theirs);
        return port::run_original(c);
    }
    Watch w(kEndData);
    port::run_original(c);
    forget_data(theirs);
}

// ---- joints --------------------------------------------------------------------------------------------------------------------------------------
void make_a_joint(guest::Call& c) {
    const std::lock_guard guard(beside::lock());
    const addr theirs = c.r.ecx, a = c.args[0], b = c.args[1], data = c.args[2];
    const auto priority = uint8_t(c.args[3]);
    const addr table = ref<addr>(data);                    // else a joint of the original's step, which holds a contact
    if (table != kHavokRagdollData && table != kHavokLimitedData && table != kHavokHingeData) return port::run_original(c);
    Watch w(kMakeJoint);
    if (const addr old = twin(state().joints, theirs)) guest::free(old), state().joints.erase(theirs);
    const addr our_data = twin(state().data, data);
    if (!beside::twin_body(a) || !beside::twin_body(b) || !our_data) {
        ++w.n.unknown;
        return port::run_original(c);
    }
    before_body(w, a), before_body(w, b);
    sync_data(data, our_data);
    const addr ours = guest::alloc(sizeof(Joint));
    ref<uint16_t>(ours + 4) = ref<uint16_t>(theirs + 4);
    make_joint(ours, guest::ptr<Body>(beside::twin_body(a)), guest::ptr<Body>(beside::twin_body(b)), guest::ptr<JointData>(our_data), priority);
    port::run_original(c);
    state().joints[theirs] = ours;
    compare_joint(w, theirs, ours);
    after_body(w, a), after_body(w, b);
}

// ---- ending --------------------------------------------------------------------------------------------------------------------------------------
// What an end of a joint or a ragdoll touches, each once.
struct Touched {
    std::vector<addr> bodies, joints, data;
    static void add(std::vector<addr>& to, addr one) {
        if (one && std::ranges::find(to, one) == to.end()) to.push_back(one);
    }
    void of_joint(addr theirs) {
        add(joints, theirs);
        add(data, ref<addr>(theirs + 0x0c));
        add(bodies, ref<addr>(theirs + 0x10));
        add(bodies, ref<addr>(theirs + 0x14));
    }
};
void hold(addr record) { ++ref<uint16_t>(record + 6); }
// One user was held over ours, so that nothing of ours is gone before it is compared. What Havok ended must have only that one left.
void compare_users(Watch& w, const char* what, addr theirs, addr ours, bool ended) {
    w.equal(what, ended ? 1u : ref<uint16_t>(theirs + 6) + 1u, ref<uint16_t>(ours + 6));
}
// Ends what `theirs` is, on both: Havok first, with what it ends noted; then ours on records that have one user more than theirs. `end`: ours of
// the record itself.
template <class F> void end_both(guest::Call& c, Watch& w, const Touched& touched, F&& end) {
    for (const addr body : touched.bodies) before_body(w, body);
    for (const addr joint : touched.joints)
        if (const addr o = twin(state().joints, joint)) sync_joint(joint, o);
    state().died.clear();
    beside::take_deaths();
    {
        const beside::Covered covered;
        state().noting = true;
        port::run_original(c);
        state().noting = false;
    }
    const std::vector<addr> dead_bodies = beside::take_deaths();
    std::vector<addr> bodies, joints, data;                // ours, in the order of `touched`
    for (const addr body : touched.bodies) bodies.push_back(beside::twin_body(body));
    for (const addr joint : touched.joints) joints.push_back(twin(state().joints, joint));
    for (const addr one : touched.data) data.push_back(twin(state().data, one));
    for (const std::vector<addr>* all : {&bodies, &joints, &data})
        for (const addr record : *all)
            if (record && ref<uint16_t>(record + 4)) hold(record);
    end(joints);
    for (size_t i = 0; i < touched.data.size(); ++i) {
        const addr theirs = touched.data[i], ours = data[i];
        if (!ours || !ref<uint16_t>(ours + 4)) continue;
        const bool ended = state().died.contains(theirs);
        compare_users(w, "users of joint data", theirs, ours, ended);
        if (ended) forget_data(theirs);
        else --ref<uint16_t>(ours + 6);
    }
    for (size_t i = 0; i < touched.bodies.size(); ++i) {
        const addr theirs = touched.bodies[i], ours = bodies[i];
        if (!ours) continue;
        const bool ended = std::ranges::find(dead_bodies, theirs) != dead_bodies.end();
        if (ended) {
            w.equal("users of a body that ends", 1, ref<uint16_t>(ours + 6));
            beside::forget_body(theirs);
        } else {
            if (ref<uint16_t>(ours + 4)) --ref<uint16_t>(ours + 6);
            after_body(w, theirs);
        }
    }
}
void end_joint(guest::Call& c) {
    const std::lock_guard guard(beside::lock());
    const addr theirs = c.r.ecx, ours = twin(state().joints, theirs);
    if (!ours) return port::run_original(c);
    if (state().noting) {
        state().died.insert(theirs);
        return port::run_original(c);
    }
    Watch w(kEndJoint);
    Touched touched;
    touched.of_joint(theirs);
    end_both(c, w, touched, [&](std::vector<addr>&) { destroy(guest::ptr<Joint>(ours), false); });
    guest::free(ours);
    state().joints.erase(theirs);
}
void end_ragdoll(guest::Call& c) {
    const std::lock_guard guard(beside::lock());
    const addr theirs = c.r.ecx, ours = twin(state().ragdolls, theirs);
    if (!ours) return port::run_original(c);
    Watch w(kEndRagdoll);
    ref<uint16_t>(ours + 6) = ref<uint16_t>(theirs + 6);   // the game counts its own users
    compare_ragdoll(w, theirs, ours);
    Touched touched;
    for (const addr body : items_of(theirs + 0x08)) Touched::add(touched.bodies, body);
    for (const addr joint : items_of(theirs + 0x14)) touched.of_joint(joint);
    end_both(c, w, touched, [&](std::vector<addr>& joints) {
        destroy(guest::ptr<RagdollInstance>(ours), false);
        for (size_t i = 0; i < touched.joints.size(); ++i) {
            const addr joint = touched.joints[i], o = joints[i];
            if (!o) continue;
            const bool ended = state().died.contains(joint);
            compare_users(w, "users of a joint", joint, o, ended);
            if (ended) {
                remove_user(guest::ptr<Joint>(o));         // the held one: ours ends too, and lets go of its bodies and data
                state().joints.erase(joint);
            } else --ref<uint16_t>(o + 6);
        }
    });
    guest::free(ours);
    state().ragdolls.erase(theirs);
}

// ---- ragdolls ------------------------------------------------------------------------------------------------------------------------------------
void make_a_ragdoll(guest::Call& c) {
    const std::lock_guard guard(beside::lock());
    const addr theirs = c.r.ecx, their_bodies = c.args[0], their_joints = c.args[1], skeleton = c.args[2];
    Watch w(kMakeRagdoll);
    if (const addr old = twin(state().ragdolls, theirs)) guest::free(old), state().ragdolls.erase(theirs);
    const std::vector<addr> bodies = items_of(their_bodies), joints = items_of(their_joints);
    if (std::ranges::any_of(bodies, [](addr b) { return !beside::twin_body(b); }) ||
        std::ranges::any_of(joints, [](addr j) { return !twin(state().joints, j); })) {
        ++w.n.unknown;
        return port::run_original(c);
    }
    for (const addr body : bodies) before_body(w, body);
    for (const addr joint : joints) sync_joint(joint, twin(state().joints, joint));
    const auto our_array = [](const std::vector<addr>& of, auto&& ours_of) {
        const addr memory = guest::alloc(sizeof(Array) + 4 * uint32_t(of.size()));
        Array& a = *guest::ptr<Array>(memory);
        a = {memory + uint32_t(sizeof(Array)), int32_t(of.size()), Array::kForeign};
        for (size_t i = 0; i < of.size(); ++i) ref<addr>(a.items + 4 * uint32_t(i)) = ours_of(of[i]);
        return memory;
    };
    const addr list = our_array(bodies, [](addr b) { return beside::twin_body(b); });
    const addr joint_list = our_array(joints, [](addr j) { return twin(state().joints, j); });
    const addr ours = guest::alloc(sizeof(RagdollInstance));
    ref<uint16_t>(ours + 4) = ref<uint16_t>(theirs + 4);
    make_ragdoll(ours, *guest::ptr<Array>(list), *guest::ptr<Array>(joint_list), skeleton);
    port::run_original(c);
    state().ragdolls[theirs] = ours;
    compare_ragdoll(w, theirs, ours);
    for (const addr body : bodies) after_body(w, body);
    for (const addr joint : joints) compare_joint(w, joint, twin(state().joints, joint));
    guest::free(list);
    guest::free(joint_list);
}
// Into a world and out of it: all of the ragdoll's bodies and joints.
void move_ragdoll(guest::Call& c, Call k, bool put) {
    const std::lock_guard guard(beside::lock());
    const addr theirs = c.r.ecx, ours = twin(state().ragdolls, theirs);
    Watch w(k);
    if (!ours) {
        ++w.n.unknown;
        return port::run_original(c);
    }
    const std::vector<addr> bodies = items_of(theirs + 0x08), joints = items_of(theirs + 0x14);
    for (const addr body : bodies)
        if (!before_body(w, body)) return port::run_original(c);
    for (const addr joint : joints) sync_joint(joint, twin(state().joints, joint));
    ref<uint16_t>(ours + 6) = ref<uint16_t>(theirs + 6);
    // The world: the one given, or that of the first body.
    const addr their_world = put ? c.args[0] : bodies.empty() ? 0 : ref<addr>(bodies.front() + 8);
    World* const world = their_world ? beside::twin_world(their_world) : nullptr;
    if (put && !world) {
        ++w.n.unknown;
        return port::run_original(c);
    }
    const bool refilter = put && uint8_t(c.args[1]) != 0;
    const uint32_t result = put ? put_ragdoll(guest::ptr<RagdollInstance>(ours), *world, refilter) : take_ragdoll(guest::ptr<RagdollInstance>(ours));
    {
        const beside::Covered covered;
        state().noting = true;
        port::run_original(c);
        state().noting = false;
    }
    w.equal("result", c.r.eax, result);
    compare_ragdoll(w, theirs, ours);
    if (world) {
        if (world->waiting()) ++state().waiting;
        const std::string difference = beside::check_world(their_world);
        if (!difference.empty()) w.note(difference);
        for (const addr body : bodies) compare_joints_of_body(w, *world, body);
    }
    for (const addr body : bodies) after_body(w, body);
    for (const addr joint : joints) compare_joint(w, joint, twin(state().joints, joint));
}
void put_one(guest::Call& c) { move_ragdoll(c, kPut, true); }
void take_one(guest::Call& c) { move_ragdoll(c, kTake, false); }
// One joint into the world or out of it, by the game itself.
void join_or_part(guest::Call& c, Call k, addr theirs, bool add) {
    const std::lock_guard guard(beside::lock());
    if (state().noting || beside::replaying()) return port::run_original(c); // part of a call that is watched, or of the queue
    const addr their_world = c.r.ecx, ours = twin(state().joints, theirs);
    Watch w(k);
    World* const world = beside::twin_world(their_world);
    if (!ours || !world) {
        ++w.n.unknown;
        return port::run_original(c);
    }
    const addr a = ref<addr>(theirs + 0x10), b = ref<addr>(theirs + 0x14);
    before_body(w, a), before_body(w, b);
    sync_joint(theirs, ours);
    const addr result = add ? 0 : c.args[0];
    bool done = true;
    if (add) world->add_joint(guest::ptr<Joint>(ours));
    else done = world->remove_joint(guest::ptr<Joint>(ours));
    {
        const beside::Covered covered;
        state().noting = true;
        port::run_original(c);
        state().noting = false;
    }
    if (!add) w.equal("result", ref<uint8_t>(result), done);
    if (world->waiting()) ++state().waiting;
    const std::string difference = beside::check_world(their_world);
    if (!difference.empty()) w.note(difference);
    compare_joint(w, theirs, ours);
    compare_joints_of_body(w, *world, a), compare_joints_of_body(w, *world, b);
    after_body(w, a), after_body(w, b);
}
void add_joint(guest::Call& c) { join_or_part(c, kAddJoint, c.args[0], true); }
void remove_joint(guest::Call& c) { join_or_part(c, kRemoveJoint, c.args[1], false); }

constexpr port::Binding method(addr at, const char* name, guest::Handler run, uint8_t arguments, bool gives = true) {
    return {"xmen", at, name, run, port::Convention::Thiscall, gives ? port::Result::Dword : port::Result::None, arguments,
        gives ? port::At::Eax : port::At::None, false};
}
constexpr port::Binding kBindings[] = {
    method(0x6cde30, "bodies::watch_ragdoll_data", &ragdoll_data, 0),
    method(0x6fc990, "bodies::watch_limited_hinge_data", &limited_data, 0),
    method(0x6fe270, "bodies::watch_hinge_data", &hinge_data, 0),
    method(0x6fe2c0, "bodies::watch_place_hinge", &place_hinge_data, 4, false),
    method(0x6fce60, "bodies::watch_delete_joint_data", &end_data, 1),
    method(0x6fd370, "bodies::watch_make_joint", &make_a_joint, 4),
    method(0x6fd340, "bodies::watch_delete_joint", &end_joint, 1),
    method(0x7189a0, "bodies::watch_make_ragdoll", &make_a_ragdoll, 3),
    method(0x718bd0, "bodies::watch_delete_ragdoll", &end_ragdoll, 1),
    method(0x718890, "bodies::watch_put_ragdoll", &put_one, 2),
    method(0x718920, "bodies::watch_take_ragdoll", &take_one, 0),
    method(0x6f6390, "bodies::watch_add_joint", &add_joint, 1),
    method(0x6f63f0, "bodies::watch_remove_joint", &remove_joint, 2),
};
} // namespace

std::span<const port::Binding> bindings() { return kBindings; }

// Ours moves before the original: the shapes that both start from are still there then.
void watch_frame(guest::addr theirs, const zge::rotations::BonePlace& pivot, bool done) {
    const std::lock_guard guard(beside::lock());
    if (!done) {
        if (!beside::before_body(theirs)) {
            ++state().counts[kFrame].unknown;
            return;
        }
        state().framing.emplace();
        Body* const b = guest::ptr<Body>(beside::twin_body(theirs));
        state().unmoved = b->shape;
        if (!move_frame(b, pivot, &take_apart)) state().unmoved = 0;
        return;
    }
    if (!state().framing) return;                          // an unknown body
    state().framing.reset();
    Watch w(kFrame);
    w.equal("the frame moves", 1, state().unmoved != 0);
    Body* const b = guest::ptr<Body>(beside::twin_body(theirs));
    const addr their_shape = ref<addr>(theirs + 0x14), ours = b->shape;
    compare_shape(w, their_shape, ours);
    ++state().shapes[kind_of(guest::ptr<Shape>(their_shape))];
    b->shape = their_shape;                                // the original's shape from here on, like the one before
    if (ours != their_shape && ours != state().unmoved) guest::free(ours);
    after_body(w, theirs);
}

void write(const char* path) {
    const std::lock_guard guard(beside::lock());
    std::ofstream o(path, std::ios::app);
    const State& s = state();
    o << std::format("Our joints and ragdolls beside Havok's\nwords compared {}, calls that waited in a world {}, made-up hinges {}\n", s.words, s.waiting,
        s.made_up);
    for (const auto& [kind, n] : s.shapes) o << std::format("moved bodies with a shape of kind {}: {}\n", uint32_t(kind), n);
    for (uint32_t i = 0; i < kCalls; ++i) {
        const Count& n = s.counts[i];
        o << std::format("{}: calls {}, differing {}, differed before {}, of unknown objects {}\n", kNames[i], n.calls, n.differing, n.drift, n.unknown);
        if (!n.first.empty()) o << " after the call:\n" << n.first;
    }
}
} // namespace xmn::bodies::ragdolls
