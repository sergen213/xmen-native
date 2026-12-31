#include "bodies/joint.h"
#include "core/log.h"
#include "port/port.h"
#include "zge/math.h"
#include <array>
#include <cstdlib>
#include <cstring>

namespace xmn::bodies {
namespace {
using zge::x87;
constexpr uint32_t kDataSlots = 9, kJointSlots = 5, kJointMemory = 0x29;
constexpr float kHalfTurn = 3.14159274f, kConeOfNew = 1.0f, kTiltOfNew = 0.025f, kTurnOfNew = 0.5236f;

[[noreturn]] void unknown_slot(guest::Call& c) {
    log::error(log::Cat::App, "{} was called, which nobody was known to call", c.name);
    std::abort();
}
void data_destroy(guest::Call& c) {
    destroy(guest::ptr<JointData>(c.r.ecx), c.args[0] & 1);
    c.r.eax = c.r.ecx;
}
void joint_destroy(guest::Call& c) {
    destroy(guest::ptr<Joint>(c.r.ecx), c.args[0] & 1);
    c.r.eax = c.r.ecx;
}
// Slot 2: whether the data make sense. The original's placing of a hinge asks and drops the answer.
void data_valid(guest::Call& c) { *guest::ptr<uint8_t>(c.args[0]) = 1; }
template <JointKind K> void data_kind(guest::Call& c) { c.r.eax = uint32_t(K); }

struct Slot { guest::Handler run; uint32_t arguments; };
template <size_t N> addr make_table(const std::array<const char*, N>& names, const std::array<Slot, N>& slots) {
    std::array<addr, N> methods;
    for (size_t i = 0; i < N; ++i)
        methods[i] = guest::make_thunk(names[i], slots[i].run ? slots[i].run : &unknown_slot, 4 * slots[i].arguments);
    return guest::make_vtable(methods);
}
addr data_table_of(const char* name, guest::Handler kind) {
    std::array<const char*, kDataSlots> names;
    names.fill(name);
    std::array<Slot, kDataSlots> slots{};
    slots[0] = {&data_destroy, 1};
    slots[2] = {&data_valid, 1};
    slots[3] = {kind, 0};
    return make_table(names, slots);
}
struct DataTables { addr ragdoll, limited, hinge; };
const DataTables& data_tables() {
    static const DataTables tables{data_table_of("bodies::ragdoll joint data", &data_kind<JointKind::Ragdoll>),
        data_table_of("bodies::limited hinge data", &data_kind<JointKind::LimitedHinge>), data_table_of("bodies::hinge data", &data_kind<JointKind::Hinge>)};
    return tables;
}
addr joint_table() {
    static const addr table = [] {
        std::array<const char*, kJointSlots> names;
        names.fill("bodies::joint");
        std::array<Slot, kJointSlots> slots{};
        slots[0] = {&joint_destroy, 1};
        return make_table(names, slots);
    }();
    return table;
}
bool ours(addr table) {
    const DataTables& t = data_tables();
    return table == t.ragdoll || table == t.limited || table == t.hinge;
}
// A four-vector made a unit vector by the length of its first three numbers; `sum` in the order in which the original adds them.
void scale_to_unit(Vector& v, x87 square) {
    const x87 inverse = square == 0 ? x87(0) : x87(1.0f) / zge::square_root(square);
    v.x = float(inverse * v.x), v.y = float(inverse * v.y), v.z = float(inverse * v.z), v.w = float(inverse * v.w);
}
x87 square_xyz(const Vector& v) { return x87(v.x) * v.x + x87(v.y) * v.y + x87(v.z) * v.z; }
physics::Vec3 vec(const Vector& v) { return {v.x, v.y, v.z}; }
} // namespace

RagdollJointData* start_ragdoll_data(addr memory) {
    auto* const d = guest::ptr<RagdollJointData>(memory);
    d->table = data_tables().ragdoll;
    d->cone = kConeOfNew, d->tilt_from = -kTiltOfNew, d->tilt_to = kTiltOfNew, d->turn_from = -kTurnOfNew, d->turn_to = kTurnOfNew, d->friction = 0;
    d->users = 1;
    d->a = d->b = {};
    d->angles = 1;
    return d;
}
LimitedHingeData* start_limited_hinge(addr memory) {
    auto* const d = guest::ptr<LimitedHingeData>(memory);
    d->users = 1;
    d->table = data_tables().limited;
    d->lowest = -kHalfTurn, d->highest = kHalfTurn, d->friction = 0;
    d->at_a = d->axis_a = d->third_a = d->side_a = d->at_b = d->axis_b = d->side_b = {};
    return d;
}
HingeData* start_hinge(addr memory) {
    auto* const d = guest::ptr<HingeData>(memory);
    d->users = 1;
    d->table = data_tables().hinge;
    d->at_a = d->side_a = d->third_a = d->at_b = d->axis_b = {};
    return d;
}
void place_hinge(HingeData* d, const Vector* at_a, const Vector* at_b, const Vector* axis_a, const Vector* axis_b) {
    std::memcpy(&d->at_a, at_a, sizeof(Vector));
    std::memcpy(&d->at_b, at_b, sizeof(Vector));
    Vector axis = *axis_a;
    std::memcpy(&d->axis_b, axis_b, sizeof(Vector));
    scale_to_unit(axis, x87(axis.z) * axis.z + x87(axis.y) * axis.y + x87(axis.x) * axis.x);
    scale_to_unit(d->axis_b, square_xyz(d->axis_b));
    // The side: the two larger numbers of the axis changed places, one of them negated, and 0 where it is smallest.
    const float* const from = &axis.x;
    const float ax = __builtin_fabsf(axis.x), ay = __builtin_fabsf(axis.y), az = __builtin_fabsf(axis.z);
    uint32_t least = 0, first = 1, second = 2;
    float smallest = ax;
    if (ay < ax) least = 1, first = 0, smallest = ay;
    if (az < smallest) second = least, least = 2;
    float* const side = &d->side_a.x;
    side[least] = 0;
    side[3] = 0;
    side[first] = from[second];
    side[second] = -from[first];
    scale_to_unit(d->side_a, square_xyz(d->side_a));
    const Vector& s = d->side_a;
    d->third_a.w = 0;
    d->third_a.x = float(x87(axis.y) * s.z - x87(axis.z) * s.y);
    d->third_a.y = float(x87(axis.z) * s.x - x87(axis.x) * s.z);
    d->third_a.z = float(x87(axis.x) * s.y - x87(axis.y) * s.x);
}                                                          // the original then asks slot 2 and drops the answer
Joint* make_joint(addr memory, Body* a, Body* b, JointData* data, uint8_t priority) {
    auto* const j = guest::ptr<Joint>(memory);
    j->data = guest::to_guest(data);
    j->users = 1;
    j->table = joint_table();
    j->owner = 0;
    j->priority = priority, j->unknown_19 = 0;
    j->unknown_1c[0] = j->unknown_1c[1] = j->unknown_1c[2] = 0;
    add_user(data);
    j->body_a = guest::to_guest(a), j->body_b = guest::to_guest(b);
    add_user(a);
    add_user(b);
    return j;
}
JointKind kind_of_data(const JointData& d) {
    const DataTables& t = data_tables();
    return d.table == t.ragdoll ? JointKind::Ragdoll : d.table == t.limited ? JointKind::LimitedHinge : JointKind::Hinge;
}

void add_user(JointData* d) {
    if (d->bytes) ++d->users;
}
void remove_user(JointData* d) {
    if (!d->bytes || --d->users) return;
    if (ours(d->table)) destroy(d, true);
    else port::virtual_call<void>(d, 0, 1u);
}
void destroy(JointData* d, bool release) {
    if (release) give_memory(guest::to_guest(d), d->bytes, kJointMemory);
}
void add_user(Joint* j) {
    if (j->bytes) ++j->users;
}
void remove_user(Joint* j) {
    if (j->bytes && !--j->users) destroy(j, true);
}
void destroy(Joint* j, bool release) {
    if (j->body_a) remove_user(guest::ptr<Body>(j->body_a));
    if (j->body_b) remove_user(guest::ptr<Body>(j->body_b));
    if (j->data) remove_user(guest::ptr<JointData>(j->data));
    if (release) give_memory(guest::to_guest(j), j->bytes, kJointMemory);
}

std::optional<physics::Joint> jolt_joint(const JointData& data) {
    if (!ours(data.table)) return {};
    physics::Joint j;
    switch (kind_of_data(data)) {
    case JointKind::Ragdoll: {                             // the tilt is of the axis of a towards the side of b, so b is the first
        const auto& d = static_cast<const RagdollJointData&>(data);
        j.first = {.at = vec(d.b.at), .axis = vec(d.b.axis), .side = vec(d.b.side)};
        j.second = {.at = vec(d.a.at), .axis = vec(d.a.axis), .side = vec(d.a.side)};
        j.cone = d.cone, j.tilt = {d.tilt_from, d.tilt_to};
        j.turn = {-d.turn_to, -d.turn_from};               // the files have only equal limits for both ways
        j.friction = d.friction;
        return j;
    }
    case JointKind::LimitedHinge: {
        const auto& d = static_cast<const LimitedHingeData&>(data);
        j.hinge = true;
        j.first = {.at = vec(d.at_b), .axis = vec(d.axis_b), .side = vec(d.side_b)};
        j.second = {.at = vec(d.at_a), .axis = vec(d.axis_a), .side = vec(d.side_a)};
        j.turn = {d.lowest, d.highest}, j.friction = d.friction;
        return j;
    }
    case JointKind::Hinge: {
        const auto& d = static_cast<const HingeData&>(data);
        const Vector &s = d.side_a, &t = d.third_a;
        const physics::Vec3 axis_a{s.y * t.z - s.z * t.y, s.z * t.x - s.x * t.z, s.x * t.y - s.y * t.x};
        j.hinge = true;                                    // no limits, so the sides say nothing
        j.first = {.at = vec(d.at_b), .axis = vec(d.axis_b), .side = vec(d.side_a)};
        j.second = {.at = vec(d.at_a), .axis = axis_a, .side = vec(d.side_a)};
        return j;
    }
    }
    return {};
}
} // namespace xmn::bodies
