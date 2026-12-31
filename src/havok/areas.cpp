#include "havok/areas.h"
#include "core/log.h"
#include "havok/memory.h"
#include "physics/broad_phase.h"
#include <algorithm>
#include <format>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

// Our broad phase (src/physics/broad_phase.h) behind Havok's table of an `hkBroadPhase`. A box is known by its handle: {uint32 number that the
// broad phase keeps: the place of its box, int8 kind, int8 offset of its collidable}. Lists are hkArrays: {items, count, room}.
namespace xmn::havok {
namespace {
using physics::BroadPhase, physics::Box, physics::BoxGrid;
using Id = BroadPhase::Id;
using Pair = BroadPhase::Pair;

constexpr addr kMake = 0x75b680, kGrow = 0x6d2430;         // the factory that the world calls; hkArrayUtil, one more entry
struct RayInput { float from[4]; int32_t rays; addr to; int32_t to_stride; addr cache; };
struct BoxWay { float from[4], to[4], half_size[4]; addr cache; };

struct Areas {
    BroadPhase phase;
    std::vector<addr> handles;                             // by id
    // For the calls in progress; the broad phase is used by one thread at a time.
    std::vector<Id> ids;
    std::vector<Box> boxes;
    std::vector<Pair> begin, end;
    std::vector<HandlePair> began, ended;                  // of a call through the table
    explicit Areas(const BoxGrid& grid) : phase(grid) {}

    void keep(Id id, addr handle) {
        if (handles.size() <= id) handles.resize(id + 1);
        handles[id] = handle;
        ref<uint32_t>(handle) = phase.place_of(id);
    }
    void name(const std::vector<Pair>& pairs, std::vector<HandlePair>& out) const {
        for (const Pair& p : pairs) out.push_back({handles[p.first], handles[p.second]});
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
void append(addr list, HandlePair pair) {
    Array& a = ref<Array>(list);
    if (uint32_t(a.count) == (a.room & 0x3fffffff)) guest::call(kGrow, {list, sizeof(HandlePair)});
    ref<HandlePair>(a.items + sizeof(HandlePair) * uint32_t(a.count++)) = pair;
}
void append(addr list, const std::vector<HandlePair>& pairs) {
    for (const HandlePair& p : pairs) append(list, p);
}

// ---- the slots of the table. ecx: our object, of which the program sees only the head of a counted object: whoever releases the last use calls slot 0
void destroy(guest::Call& c) {                             // slot 0: the deleting destructor
    const addr object = c.r.ecx;
    g_areas.erase(object);
    if (c.args[0] & 1) guest::free(object);
    c.r.eax = object;
}
void add_one(guest::Call& c) {                             // (handle, box, begin)
    Areas& a = of(c.r.ecx);
    a.began.clear();
    add_box(c.r.ecx, c.args[0], box_at(c.args[1]), a.began);
    append(c.args[2], a.began);
}
void add_many(guest::Call& c) {                            // (handles, boxes, begin)
    Areas& a = of(c.r.ecx);
    const Array handles = ref<Array>(c.args[0]), boxes = ref<Array>(c.args[1]);
    if (boxes.count <= 0) return;
    a.boxes.clear(), a.begin.clear();
    for (int32_t i = 0; i < handles.count; ++i) a.boxes.push_back(box_at(boxes.items + sizeof(HavokBox) * uint32_t(i)));
    a.ids.resize(a.boxes.size());
    a.phase.add(a.boxes, a.ids, a.begin);
    for (uint32_t i = 0; i < a.ids.size(); ++i) a.keep(a.ids[i], ref<addr>(handles.items + 4 * i));
    a.began.clear();
    a.name(a.begin, a.began);
    append(c.args[2], a.began);
}
void remove_one(guest::Call& c) {                          // (handle, end)
    Areas& a = of(c.r.ecx);
    a.ended.clear();
    remove_box(c.r.ecx, c.args[0], a.ended);
    append(c.args[1], a.ended);
}
void remove_many(guest::Call& c) {                         // (handles, end)
    Areas& a = of(c.r.ecx);
    const Array handles = ref<Array>(c.args[0]);
    a.ids.clear(), a.end.clear();
    for (int32_t i = 0; i < handles.count; ++i) a.ids.push_back(id_of(a, ref<addr>(handles.items + 4 * uint32_t(i))));
    a.phase.remove(a.ids, a.end);
    a.ended.clear();
    a.name(a.end, a.ended);
    append(c.args[1], a.ended);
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
        a.boxes.push_back(box_at(boxes + sizeof(HavokBox) * uint32_t(i)));
    }
    a.phase.move(a.ids, a.boxes, a.begin, a.end);
    a.began.clear(), a.ended.clear();
    a.name(a.begin, a.began), a.name(a.end, a.ended);
    append(c.args[3], a.began);
    append(c.args[4], a.ended);
}
void what_touches(guest::Call& c) {                        // (box, pairs whose first stays empty)
    Areas& a = of(c.r.ecx);
    a.ids.clear();
    a.phase.overlaps(box_at(c.args[0]), a.ids);
    for (const Id id : a.ids) append(c.args[1], HandlePair{0, a.handles[id]});
}
void ask_again(guest::Call& c) {                           // (handle, pairs)
    Areas& a = of(c.r.ecx);
    a.began.clear();
    overlaps_of(c.r.ecx, c.args[0], a.began);
    append(c.args[1], a.began);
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
    const addr object = guest::alloc(sizeof(Counted));
    ref<Counted>(object) = {table(), sizeof(Counted), 1};
    g_areas[object] = std::make_unique<Areas>(BoxGrid::around({vec(c.args[0]), vec(c.args[1])}));
    c.r.eax = object;
}
constexpr port::Binding kTable[] = {{"xmen", kMake, "havok::make_areas", &make, port::Convention::Cdecl, port::Result::Dword, 3, port::At::Eax, false}};
} // namespace

std::span<const port::Binding> area_bindings() { return kTable; }

void add_box(addr object, addr handle, const Box& box, std::vector<HandlePair>& begin) {
    Areas& a = of(object);
    a.begin.clear();
    const Id id = a.phase.add(box, a.begin);
    a.keep(id, handle);
    a.name(a.begin, begin);
}
void remove_box(addr object, addr handle, std::vector<HandlePair>& end) {
    Areas& a = of(object);
    const Id id = id_of(a, handle);
    const Id last = a.phase.at_place(a.phase.count());     // takes its place
    a.end.clear();
    a.phase.remove(id, a.end);
    if (last != id) ref<uint32_t>(a.handles[last]) = a.phase.place_of(last);
    a.name(a.end, end);
}
void move_box(addr object, addr handle, const Box& box, std::vector<HandlePair>& begin, std::vector<HandlePair>& end) {
    Areas& a = of(object);
    a.ids.assign(1, id_of(a, handle)), a.boxes.assign(1, box), a.begin.clear(), a.end.clear();
    a.phase.move(a.ids, a.boxes, a.begin, a.end);
    a.name(a.begin, begin), a.name(a.end, end);
}
void overlaps_of(addr object, addr handle, std::vector<HandlePair>& pairs) {
    Areas& a = of(object);
    a.begin.clear();
    a.phase.overlaps(id_of(a, handle), a.begin);
    a.name(a.begin, pairs);
}
} // namespace xmn::havok
