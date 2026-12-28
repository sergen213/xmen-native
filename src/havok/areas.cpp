#include "havok/areas.h"
#include "core/log.h"
#include "havok/objects.h"
#include "physics/broad_phase.h"
#include <algorithm>
#include <format>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

// Our broad phase (src/physics/broad_phase.h) behind Havok's table of an `hkBroadPhase`. A box is known by its handle: {uint32 number that the
// broad phase keeps: the place of its box, int8 kind, int8 offset of its collidable}. Lists are hkArrays: {items, count, room}.
//
// While the program uses Havok's heap, the object takes from it the blocks that Havok's broad phase took, in the same sizes at the same moments, and
// keeps nothing in them: what the program allocates later then lies where it did. Without that the recorded courses of 8 missions of 24 part. Not
// copied: a sweep with more than 256 boxes open at once took a block for that time; no recorded mission has one.
namespace xmn::havok {
namespace {
using physics::BroadPhase, physics::Box, physics::BoxGrid;
using Id = BroadPhase::Id;
using Pair = BroadPhase::Pair;

constexpr addr kMake = 0x75b680, kGrow = 0x6d2430;         // the factory that the world calls; hkArrayUtil, one more entry
struct HavokBox { float least[4], most[4]; };
struct Array { addr items; int32_t count; uint32_t room; };
struct HavokPair { addr first, second; };
// hkReferencedObject: whoever releases the last use calls slot 0. The arrays are those of hk3AxisSweep: nodes of 16 bytes, ends of 4 on x, y, z.
struct Object {
    addr table;
    uint16_t bytes, users;
    uint32_t unused_08[14];
    Array nodes, ends[3];                                  // +40, +4c, +58, +64
    uint32_t unused_70[4];                                 // no markers
};
static_assert(offsetof(Object, nodes) == 0x40 && offsetof(Object, ends) == 0x4c && sizeof(Object) == 0x80);
constexpr addr kMemoryAt = 0x9b1660, kReserve = 0x6d23c0;
constexpr uint32_t kOfBroadPhase = 0x1e, kOfArrays = 0x14, kForeign = 0x80000000, kNodeBytes = 16, kEndBytes = 4;
struct RayInput { float from[4]; int32_t rays; addr to; int32_t to_stride; addr cache; };
struct BoxWay { float from[4], to[4], half_size[4]; addr cache; };

struct Areas {
    BroadPhase phase;
    std::vector<addr> handles;                             // by id
    // For the calls in progress; the broad phase is used by one thread at a time.
    std::vector<Id> ids;
    std::vector<Box> boxes;
    std::vector<Pair> begin, end;
    explicit Areas(const BoxGrid& grid) : phase(grid) {}

    void keep(Id id, addr handle) {
        if (handles.size() <= id) handles.resize(id + 1);
        handles[id] = handle;
        ref<uint32_t>(handle) = phase.place_of(id);
    }
};
std::unordered_map<addr, std::unique_ptr<Areas>> g_areas;  // by our object

[[noreturn]] void give_up(const std::string& why) {
    log::error(log::Cat::Compat, "our broad phase: {}", why);
    guest::request_exit(4);
    guest::exit_thread(4);
}
Areas& of(addr object) {
    const auto found = g_areas.find(object);
    if (found == g_areas.end()) give_up("called on an object that it did not make");
    return *found->second;
}
Id id_of(const Areas& a, addr handle) {
    const Id id = a.phase.at_place(ref<uint32_t>(handle));
    if (id == BroadPhase::kNone || a.handles[id] != handle) give_up("asked about a box that it does not have");
    return id;
}
Box box(addr at) {
    const HavokBox& b = ref<HavokBox>(at);
    return {{b.least[0], b.least[1], b.least[2]}, {b.most[0], b.most[1], b.most[2]}};
}
void append(addr list, addr first, addr second) {
    Array& a = ref<Array>(list);
    if (uint32_t(a.count) == (a.room & 0x3fffffff)) guest::call(kGrow, {list, sizeof(HavokPair)});
    ref<HavokPair>(a.items + sizeof(HavokPair) * uint32_t(a.count++)) = {first, second};
}
void append(const Areas& a, addr list, const std::vector<Pair>& pairs) {
    for (const Pair& p : pairs) append(list, a.handles[p.first], a.handles[p.second]);
}

// An array of Havok's that must hold this many: at least twice as many as before when it must move.
void take(Array& a, int32_t count, uint32_t bytes) {
    const auto room = int32_t(a.room & ~kForeign);
    if (room < count) guest::call(kReserve, {guest::to_guest(&a), uint32_t(std::max(2 * room, count)), bytes});
    a.count = count;
}
void release(const Array& a, uint32_t bytes) {
    if (!(a.room & kForeign)) port::virtual_call<void>(guest::ptr(ref<addr>(kMemoryAt)), 5, a.items, (a.room & 0x3fffffff) * bytes, kOfArrays);
}
void shrink(Object& memory, int32_t boxes) {
    memory.nodes.count -= boxes;
    for (Array& ends : memory.ends) ends.count -= 2 * boxes;
}

// ---- the slots of the table. ecx: our object
void destroy(guest::Call& c) {                             // slot 0: the deleting destructor
    const addr object = c.r.ecx;
    g_areas.erase(object);
    const Object& memory = ref<Object>(object);
    for (uint32_t k = 3; k-- > 0;) release(memory.ends[k], kEndBytes);
    release(memory.nodes, kNodeBytes);
    if (c.args[0] & 1) port::virtual_call<void>(guest::ptr(ref<addr>(kMemoryAt)), 5, object, uint32_t(memory.bytes), kOfBroadPhase);
    c.r.eax = object;
}
void add_one(guest::Call& c) {                             // (handle, box, begin)
    Areas& a = of(c.r.ecx);
    Object& memory = ref<Object>(c.r.ecx);
    if (uint32_t(memory.nodes.count) == (memory.nodes.room & ~kForeign)) guest::call(kGrow, {guest::to_guest(&memory.nodes), kNodeBytes});
    ++memory.nodes.count;
    for (Array& ends : memory.ends) take(ends, ends.count + 2, kEndBytes);
    const addr handle = c.args[0];
    a.begin.clear();
    const Id id = a.phase.add(box(c.args[1]), a.begin);
    a.keep(id, handle);
    append(a, c.args[2], a.begin);
}
void add_many(guest::Call& c) {                            // (handles, boxes, begin)
    Areas& a = of(c.r.ecx);
    const Array handles = ref<Array>(c.args[0]), boxes = ref<Array>(c.args[1]);
    if (boxes.count <= 0) return;
    a.boxes.clear(), a.begin.clear();
    for (int32_t i = 0; i < handles.count; ++i) a.boxes.push_back(box(boxes.items + sizeof(HavokBox) * uint32_t(i)));
    Object& memory = ref<Object>(c.r.ecx);
    const auto more = int32_t(a.boxes.size());
    take(memory.nodes, memory.nodes.count + more, kNodeBytes);
    for (Array& ends : memory.ends) take(ends, ends.count + 2 * more, kEndBytes);
    a.ids.resize(a.boxes.size());
    a.phase.add(a.boxes, a.ids, a.begin);
    for (uint32_t i = 0; i < a.ids.size(); ++i) a.keep(a.ids[i], ref<addr>(handles.items + 4 * i));
    append(a, c.args[2], a.begin);
}
void remove_one(guest::Call& c) {                          // (handle, end)
    Areas& a = of(c.r.ecx);
    const Id id = id_of(a, c.args[0]);
    const Id last = a.phase.at_place(a.phase.count());     // takes its place
    a.end.clear();
    a.phase.remove(id, a.end);
    shrink(ref<Object>(c.r.ecx), 1);
    if (last != id) ref<uint32_t>(a.handles[last]) = a.phase.place_of(last);
    append(a, c.args[1], a.end);
}
void remove_many(guest::Call& c) {                         // (handles, end)
    Areas& a = of(c.r.ecx);
    const Array handles = ref<Array>(c.args[0]);
    a.ids.clear(), a.end.clear();
    for (int32_t i = 0; i < handles.count; ++i) a.ids.push_back(id_of(a, ref<addr>(handles.items + 4 * uint32_t(i))));
    a.phase.remove(a.ids, a.end);
    shrink(ref<Object>(c.r.ecx), int32_t(a.ids.size()));
    append(a, c.args[1], a.end);
    for (const Id id : a.ids) ref<uint32_t>(a.handles[id]) = 0;
    for (uint32_t place = 1; place <= a.phase.count(); ++place) ref<uint32_t>(a.handles[a.phase.at_place(place)]) = place;
}
void move(guest::Call& c) {                                // (handles, boxes, count, begin, end)
    Areas& a = of(c.r.ecx);
    const addr handles = c.args[0], boxes = c.args[1];
    const auto count = int32_t(c.args[2]);
    a.ids.clear(), a.boxes.clear(), a.begin.clear(), a.end.clear();
    for (int32_t i = 0; i < count; ++i) {
        a.ids.push_back(id_of(a, ref<addr>(handles + 4 * uint32_t(i))));
        a.boxes.push_back(box(boxes + sizeof(HavokBox) * uint32_t(i)));
    }
    a.phase.move(a.ids, a.boxes, a.begin, a.end);
    append(a, c.args[3], a.begin);
    append(a, c.args[4], a.end);
}
void what_touches(guest::Call& c) {                        // (box, pairs whose first stays empty)
    Areas& a = of(c.r.ecx);
    a.ids.clear();
    a.phase.overlaps(box(c.args[0]), a.ids);
    for (const Id id : a.ids) append(c.args[1], 0, a.handles[id]);
}
void ask_again(guest::Call& c) {                           // (handle, pairs)
    Areas& a = of(c.r.ecx);
    a.begin.clear();
    a.phase.overlaps(id_of(a, c.args[0]), a.begin);
    append(a, c.args[1], a.begin);
}
// The walks ask an hkBroadPhaseCastCollector about each box: slot 1 (handle, number of the ray) answers how far the way still matters.
BroadPhase::Met ask(const Areas& a, addr collector) {
    return [&a, collector](Id id) { return port::virtual_call<float>(guest::ptr(collector), 1, a.handles[id], 0); };
}
physics::Vec3 vec3(const float (&v)[4]) { return {v[0], v[1], v[2]}; }
void cast_ray(guest::Call& c) {                            // (input, collectors, their stride)
    const Areas& a = of(c.r.ecx);
    const RayInput& in = ref<RayInput>(c.args[0]);
    if (in.rays != 1 || in.cache) give_up(std::format("{} rays at once, with lists of the caller's {:x}: not written", in.rays, in.cache));
    const float* const to = guest::ptr<float>(in.to);
    a.phase.ray(vec3(in.from), {to[0], to[1], to[2]}, ask(a, c.args[1]));
}
void cast_box(guest::Call& c) {                            // (input, collector)
    const Areas& a = of(c.r.ecx);
    const BoxWay& in = ref<BoxWay>(c.args[0]);
    if (in.cache) give_up(std::format("a box on its way with lists of the caller's {:x}: not written", in.cache));
    a.phase.cast(vec3(in.from), vec3(in.to), vec3(in.half_size), ask(a, c.args[1]));
}
void unwritten(guest::Call& c) { give_up(std::format("{} is called, which no mission did and which is not written", c.name)); }

addr table() {
    static const addr made = [] {
        struct Slot { const char* name; guest::Handler run; uint32_t arguments; };
        // Slot 1 counts memory, 7 to 9 move or list all boxes, 12, 13 and 15 are about the whole world, 16 is a second kind of cast.
        constexpr Slot kSlots[]{{"areas::destroy", &destroy, 1}, {"areas::slot_1", &unwritten, 1}, {"areas::add_one", &add_one, 3}, {"areas::add_many", &add_many, 3},
            {"areas::remove_one", &remove_one, 2}, {"areas::remove_many", &remove_many, 2}, {"areas::move", &move, 5}, {"areas::slot_7", &unwritten, 0},
            {"areas::slot_8", &unwritten, 1}, {"areas::slot_9", &unwritten, 1}, {"areas::what_touches", &what_touches, 2}, {"areas::ask_again", &ask_again, 2},
            {"areas::slot_12", &unwritten, 3}, {"areas::slot_13", &unwritten, 3}, {"areas::cast_ray", &cast_ray, 3}, {"areas::slot_15", &unwritten, 0},
            {"areas::slot_16", &unwritten, 2}, {"areas::cast_box", &cast_box, 2}};
        std::vector<addr> thunks;
        for (const Slot& s : kSlots) thunks.push_back(guest::make_thunk(s.name, s.run, 4 * s.arguments));
        return guest::make_vtable(thunks);
    }();
    return made;
}
void make(guest::Call& c) {                                // (least corner, most corner, markers): the world box
    if (c.args[2] > 1) give_up(std::format("{} markers asked for; they would change the order of the answers", c.args[2]));
    const addr object = port::virtual_call<addr>(guest::ptr(ref<addr>(kMemoryAt)), 4, uint32_t(sizeof(Object)), kOfBroadPhase);
    Object& memory = ref<Object>(object);
    const Array none{0, 0, kForeign};
    memory = {table(), sizeof(Object), 1, {}, none, {none, none, none}, {}};
    take(memory.nodes, 255, kNodeBytes);                   // what Havok's constructor sets aside, then the world's own node
    for (Array& ends : memory.ends) take(ends, 512, kEndBytes), ends.count = 2;
    memory.nodes.count = 1;
    g_areas[object] = std::make_unique<Areas>(BoxGrid::around({vec(c.args[0]), vec(c.args[1])}));
    c.r.eax = object;
}
constexpr port::Binding kTable[] = {{"xmen", kMake, "havok::make_areas", &make, port::Convention::Cdecl, port::Result::Dword, 3, port::At::Eax, false}};
} // namespace

std::span<const port::Binding> area_bindings() { return kTable; }
} // namespace xmn::havok
