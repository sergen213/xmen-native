#include "havok/phantoms.h"
#include "havok/areas.h"
#include "havok/objects.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cfloat>
#include <cstring>
#include <vector>

// Areas. Every body and phantom has a box in the broad phase; two boxes that overlap are a pair, and a pair with a phantom in it is entered in
// that phantom's list, unless the filter or a listener of the phantom says no. Only boxes are compared, never shapes. The phantoms, the world and
// the shapes are still Havok's objects: the code of Havok and of the game that reads them finds the same fields with the same contents.
// The addresses in the tables are those of what each function stands in for.
namespace xmn::havok {
namespace {
using guest::ptr, guest::to_guest;
using port::virtual_call;

// What we still call of the original.
constexpr addr kGrow = 0x6d2430;                           // hkArray: room for more entries (array, bytes of an entry)
constexpr addr kQueue = 0x6f5fd0;                          // the world: a change that waits until it is unlocked
constexpr addr kRunQueued = 0x6f5f60;                      // the world: makes the changes that waited, in their order
constexpr addr kGroupRule = 0x6d6430;                      // hkGroupFilter's rule for two collidables, which is physics::touches

// Virtual functions of a phantom, of a listener of the broad phase, of a shape and of a collision agent.
constexpr uint32_t kCalculateBox = 5, kAdd = 6, kHas = 7, kRemove = 8, kUpdateShapeFilters = 10;
constexpr uint32_t kPairBegins = 2, kPairEnds = 3;
constexpr uint32_t kShapeType = 2, kShapeBox = 3;
constexpr uint32_t kPenetrations = 2, kClosestPoints = 3, kLinearCast = 4, kCleanUp = 6, kAgentShapeFilter = 7;

// Fields of a phantom. Two families keep a list: a box (hkAabbPhantom) and a shape (hkSimpleShapePhantom, hkCachingShapePhantom).
constexpr uint32_t kWorldOfPhantom = 0x08, kListeners = 0x50, kTransform = 0x70, kPosition = 0xa0, kListOfBox = 0x90, kListOfShape = 0x120;
// An entry of a caching phantom: the agent that answers for the pair, then the collidable. The others keep the collidable alone.
struct Cached { addr agent, other; };
// What a listener of a phantom is given. `word`: whether it refuses the one that comes, or whether the one that has gone was listed.
struct Event { addr phantom, other; uint32_t word; };

// A local of the program's stack at an address that its SSE code can take.
template <class T> class Local {
    const port::Temporary<std::array<std::byte, sizeof(T) + 12>> room_;
public:
    const addr at = (to_guest(&*room_) + 15) & ~15u;
    T& operator*() const { return ref<T>(at); }
    T* operator->() const { return &ref<T>(at); }
};

// ---- the filter
bool filtered_in(addr filter, addr first, addr second) {   // filter: the hkCollidableCollidableFilter of the world's filter
    if (ref<addr>(ref<addr>(filter)) == kGroupRule)
        return physics::touches(ref<std::array<uint32_t, 32>>(filter - 8 + 0x1c), havok::filter(filter_of(first)), havok::filter(filter_of(second)));
    const port::Temporary<uint32_t> answer;
    return ref<uint8_t>(virtual_call<addr>(ptr(filter), 0, to_guest(&*answer), first, second)) != 0;
}

// ---- telling of pairs. `listeners` is a table by the kinds of the two, [first * 8 + second]
void hear(addr listeners, addr pair, uint32_t slot) {
    const HandlePair& p = ref<HandlePair>(pair);
    const uint32_t kinds = ref<Handle>(p.first).kind * 8u + ref<Handle>(p.second).kind;
    virtual_call<void>(ptr(ref<addr>(listeners + 4 * kinds)), slot, pair);
}
void offer(addr listeners, addr pair, addr filter) {       // a pair that begins, unless the filter is against it
    const HandlePair& p = ref<HandlePair>(pair);
    if (filtered_in(filter, collidable_at(p.first), collidable_at(p.second))) hear(listeners, pair, kPairBegins);
}
void begin_pairs(const HavokWorld& w, const std::vector<HandlePair>& pairs) {
    for (const HandlePair& p : pairs) {
        const port::Temporary<HandlePair> pair;
        *pair = p;
        offer(w.listeners, to_guest(&*pair), w.filter ? w.filter + 8 : 0);
    }
}
void end_pairs(const HavokWorld& w, const std::vector<HandlePair>& pairs) {
    for (const HandlePair& p : pairs) {
        const port::Temporary<HandlePair> pair;
        *pair = p;
        hear(w.listeners, to_guest(&*pair), kPairEnds);
    }
}
void begin_told(guest::Call& c) {                          // (pairs, count, filter)
    for (int32_t i = 0; i < int32_t(c.args[1]); ++i) offer(c.r.ecx, c.args[0] + sizeof(HandlePair) * uint32_t(i), c.args[2]);
}
void end_told(guest::Call& c) {                            // (pairs, count)
    for (int32_t i = 0; i < int32_t(c.args[1]); ++i) hear(c.r.ecx, c.args[0] + sizeof(HandlePair) * uint32_t(i), kPairEnds);
}
// The listener for pairs with a phantom: each phantom of the two is told of the other.
template <uint32_t Slot> void tell_phantoms(guest::Call& c) { // (pair)
    const HandlePair& pair = ref<HandlePair>(c.args[0]);
    for (const bool second : {false, true}) {
        const addr handle = second ? pair.second : pair.first;
        if (ref<Handle>(handle).kind != kPhantomKind) continue;
        virtual_call<void>(ptr(owner_of(collidable_at(handle))), Slot, collidable_at(second ? pair.first : pair.second));
    }
}
void cancel_pairs(guest::Call& c) {                        // (begins, ends), two hkArrays
    Array &begins = ref<Array>(c.args[0]), &ends = ref<Array>(c.args[1]);
    const auto [begun, ended] = physics::drop_named_in_both(std::span(ptr<HandlePair>(begins.items), size_t(begins.count)),
                                                            std::span(ptr<HandlePair>(ends.items), size_t(ends.count)));
    begins.count = int32_t(begun), ends.count = int32_t(ended);
}

// ---- the lists of phantoms
// The listeners of a phantom hear who comes and goes, the last registered first. One that comes they can refuse.
uint32_t tell_listeners(addr phantom, addr other, uint32_t slot, uint32_t word) {
    const Array& listeners = ref<Array>(phantom + kListeners);
    const port::Temporary<Event> event;
    *event = {phantom, other, word};
    for (int32_t i = listeners.count; i-- > 0;)
        if (const addr listener = ref<addr>(listeners.items + 4 * uint32_t(i))) virtual_call<void>(ptr(listener), slot, to_guest(&*event));
    return event->word;
}
bool refused(addr phantom, addr other) { return tell_listeners(phantom, other, 0, 0) != 0; }
void told_gone(addr phantom, addr other, bool was_listed) { tell_listeners(phantom, other, 1, was_listed); }
void may_come(guest::Call& c) { c.r.eax = tell_listeners(c.r.ecx, c.args[0], 0, 0); }          // (other)
void has_gone(guest::Call& c) { told_gone(c.r.ecx, c.args[0], uint8_t(c.args[1]) != 0); }      // (other, was listed)

// Makes the next entry of a list. Nothing looks whether the other one is in it already.
template <class Entry> Entry& new_entry(addr list) {
    Array& a = ref<Array>(list);
    if (uint32_t(a.count) == (a.room & 0x3fffffff)) guest::call(kGrow, {list, sizeof(Entry)});
    return ref<Entry>(a.items + sizeof(Entry) * uint32_t(a.count++));
}
void add_to_box(guest::Call& c) {                          // (other)
    if (!refused(c.r.ecx, c.args[0])) new_entry<addr>(c.r.ecx + kListOfBox) = c.args[0];
}
void add_to_shape(guest::Call& c) {                        // (other): something without a shape never gets in
    if (shape_of(c.args[0]) && !refused(c.r.ecx, c.args[0])) new_entry<addr>(c.r.ecx + kListOfShape) = c.args[0];
}
// What collides two shapes, from the dispatcher that the input begins with: it names a kind of agent for the two types of shape, and for each kind
// a function that makes one. The input says at +c whether these look ahead.
addr make_agent(addr input, addr first, addr second, addr contact_manager) {
    const uint32_t first_type = virtual_call<uint32_t>(ptr(shape_of(first)), kShapeType);
    const uint32_t second_type = virtual_call<uint32_t>(ptr(shape_of(second)), kShapeType);
    const addr dispatcher = ref<addr>(input);
    const uint32_t kind = ref<uint8_t>(dispatcher + (ref<uint8_t>(input + 0xc) ? 0x590u : 0x190u) + first_type * 32 + second_type);
    return guest::call(ref<addr>(dispatcher + 0x990 + 20 * kind), {first, second, input, contact_manager});
}
addr (*g_agents)(addr phantom, addr other) = nullptr;
void add_to_caching(guest::Call& c) {                      // (other)
    const addr phantom = c.r.ecx, other = c.args[0];
    if (!shape_of(other) || refused(phantom, other)) return;
    Cached& entry = new_entry<Cached>(phantom + kListOfShape);
    if (g_agents) {
        entry = {g_agents(phantom, other), other};
        return;
    }
    const addr input = ref<HavokWorld>(ref<addr>(phantom + kWorldOfPhantom)).collision_input;
    ref<addr>(input + 0x30) = ref<addr>(input) + 0x1a50;   // the quality of this kind of pair, of the dispatcher
    ref<uint8_t>(input + 0xc) = 0;
    const addr agent = make_agent(input, collidable_of(phantom), other, 0);
    entry = {agent, other};
}

// The place of the entry, searched from the end (the lists of shapes) or from the front (that of boxes).
template <class Entry> addr other_of(const Entry& e) {
    if constexpr (std::is_same_v<Entry, Cached>) return e.other;
    else return e;
}
template <class Entry> int32_t find(addr list, addr other, bool from_end) {
    const Array& a = ref<Array>(list);
    for (int32_t k = 0; k < a.count; ++k) {
        const int32_t i = from_end ? a.count - 1 - k : k;
        if (other_of(ref<Entry>(a.items + sizeof(Entry) * uint32_t(i))) == other) return i;
    }
    return -1;
}
// The last entry takes the place of the one that leaves.
template <class Entry> void take_out(addr list, int32_t i) {
    Array& a = ref<Array>(list);
    --a.count;
    ref<Entry>(a.items + sizeof(Entry) * uint32_t(i)) = ref<Entry>(a.items + sizeof(Entry) * uint32_t(a.count));
}
void remove_from_box(guest::Call& c) {                     // (other)
    const int32_t i = find<addr>(c.r.ecx + kListOfBox, c.args[0], false);
    told_gone(c.r.ecx, c.args[0], i >= 0);
    if (i >= 0) take_out<addr>(c.r.ecx + kListOfBox, i);
}
void remove_from_shape(guest::Call& c) {                   // (other)
    if (!shape_of(c.args[0])) return;
    const int32_t i = find<addr>(c.r.ecx + kListOfShape, c.args[0], true);
    told_gone(c.r.ecx, c.args[0], i >= 0);
    if (i >= 0) take_out<addr>(c.r.ecx + kListOfShape, i);
}
void remove_from_caching(guest::Call& c) {                 // (other)
    const addr list = c.r.ecx + kListOfShape;
    if (!shape_of(c.args[0])) return;
    const int32_t i = find<Cached>(list, c.args[0], true);
    told_gone(c.r.ecx, c.args[0], i >= 0);
    if (i < 0) return;
    if (const addr agent = ref<Cached>(ref<Array>(list).items + sizeof(Cached) * uint32_t(i)).agent) virtual_call<void>(ptr(agent), kCleanUp);
    take_out<Cached>(list, i);
}
// Whether it is in the list: (result, other).
template <class Entry, uint32_t List> void is_listed(guest::Call& c) { ref<uint8_t>(c.args[0]) = find<Entry>(c.r.ecx + List, c.args[1], false) >= 0; }
// A filter has changed: each agent of a caching phantom looks again at which parts of its shapes collide.
void update_shape_filters(guest::Call& c) {
    const addr phantom = c.r.ecx;
    const Array& list = ref<Array>(phantom + kListOfShape);
    for (int32_t i = 0; i < list.count; ++i) {
        const Cached& entry = ref<Cached>(list.items + sizeof(Cached) * uint32_t(i));
        if (entry.agent) virtual_call<void>(ptr(entry.agent), kAgentShapeFilter, collidable_of(phantom), entry.other,
                           ref<HavokWorld>(ref<addr>(phantom + kWorldOfPhantom)).collision_input);
    }
}

// The filter of the world has changed for this pair of a phantom: in or out of the lists, as the filter says now.
void judge_again(addr phantom, addr other, addr world_filter) {
    const port::Temporary<uint32_t> answer;
    virtual_call<void>(ptr(phantom), kHas, to_guest(&*answer), other);
    const bool listed = uint8_t(*answer) != 0;
    const bool wanted = filtered_in(world_filter + 8, collidable_of(phantom), other);
    if (wanted == listed) return;
    virtual_call<void>(ptr(phantom), wanted ? kAdd : kRemove, other);
    if (ref<Collidable>(other).handle.kind == kPhantomKind) virtual_call<void>(ptr(owner_of(other)), wanted ? kAdd : kRemove, collidable_of(phantom));
}
void judge_one(guest::Call& c) { judge_again(c.r.edi, c.r.esi, c.args[0]); }

// ---- a ray through a box: every shape on the list is asked, from the first to the last, in its own space
struct WorldRay { float from[4], to[4]; uint8_t ask_parts; uint32_t filter; };
struct ShapeRay { float from[4], to[4]; uint32_t filter; addr parts_filter; };
static_assert(offsetof(WorldRay, ask_parts) == 0x20 && offsetof(WorldRay, filter) == 0x24);
// A transform is three columns of a rotation and the place, each of four floats. The original multiplies in the x87 and stores floats, and adds
// in another order for the two ends.
void into_space(addr transform, const WorldRay& ray, ShapeRay& out) {
    const auto m = [&](uint32_t column, uint32_t row) { return static_cast<long double>(ref<float>(transform + 16 * column + 4 * row)); };
    const auto off = [&](const float* point, uint32_t i) { return static_cast<long double>(point[i]) - m(3, i); };
    for (uint32_t k = 0; k < 3; ++k) {
        const long double x = off(ray.from, 0), y = off(ray.from, 1), z = off(ray.from, 2);
        out.from[k] = float(x * m(k, 0) + z * m(k, 2) + y * m(k, 1));
    }
    for (uint32_t k = 0; k < 3; ++k) {
        const long double x = off(ray.to, 0), y = off(ray.to, 1), z = off(ray.to, 2);
        out.to[k] = float(z * m(k, 2) + y * m(k, 1) + x * m(k, 0));
    }
    out.from[3] = out.to[3] = 0;
}
void ray_through_box(guest::Call& c) {                     // (ray, collector)
    const addr phantom = c.r.ecx;
    const WorldRay& ray = ref<WorldRay>(c.args[0]);
    addr parts_filter = 0;
    if (ray.ask_parts)
        if (const addr f = ref<HavokWorld>(ref<addr>(phantom + kWorldOfPhantom)).filter) parts_filter = f + 0x10;
    const uint32_t ray_filter = ray.filter;
    const Array list = ref<Array>(phantom + kListOfBox);
    const Local<ShapeRay> local;
    for (int32_t i = 0; i < list.count; ++i) {
        const addr entry = list.items + 4 * uint32_t(i), other = ref<addr>(entry);
        const addr shape = shape_of(other);
        if (!shape) continue;
        local->filter = ray_filter, local->parts_filter = parts_filter;
        into_space(transform_of(other), ray, *local);
        virtual_call<void>(ptr(shape), 6, local.at, ref<addr>(entry), c.args[1]);
    }
}

// ---- triggers: a box around a shape that only tells who comes and goes (hkBvShape). Its agent asks the box first, and keeps the agent of the
// inner shape exactly while something is in the box or on its way there; making and dropping that one is what the trigger hears.
struct TriggerAgent { addr table; uint32_t unused_04; addr contact_manager, box_agent, shape_agent; };
struct CollisionBody { addr shape; uint32_t key; addr transform, whole; };
constexpr uint32_t kBoxOfTrigger = 0x0c, kShapeOfTrigger = 0x10;
// hkSimpleClosestPointCollector: the nearest of the points that it is given, and hkFlagCdBodyPairCollector: whether it was given anything.
constexpr addr kNearestTable = 0x7c3d58, kFlagTable = 0x7f1d44;
struct Nearest { addr table; float until; uint8_t found; uint32_t unused_0c; float point[8]; };
struct Flag { addr table; uint8_t found; };
static_assert(offsetof(Nearest, point) == 0x10 && sizeof(Nearest) == 0x30);
void keep_nearest(guest::Call& c) {                        // (point: place, normal; the last float is the distance)
    Nearest& nearest = ref<Nearest>(c.r.ecx);
    const float* const point = ptr<float>(c.args[0]);
    if (nearest.found && !(point[7] < nearest.point[7])) return;
    nearest.found = 1;
    std::memcpy(nearest.point, point, sizeof nearest.point);
    nearest.until = nearest.point[7];
}
void set_flag(guest::Call& c) { ref<Flag>(c.r.ecx).found = 1; } // (body, body)

// The collision body of the box, then of the inner shape, both as parts of the trigger.
CollisionBody part_of(addr trigger, uint32_t which) {
    const Collidable& whole = ref<Collidable>(trigger);
    return {ref<addr>(whole.shape + which), whole.key, whole.motion, trigger};
}
// The agent of the inner shape, made when the first comes.
addr inner_agent(TriggerAgent& agent, const Local<CollisionBody>& part, addr trigger, addr body, addr input) {
    part->shape = ref<addr>(shape_of(trigger) + kShapeOfTrigger);
    part->key = ref<Collidable>(trigger).key;
    if (!agent.shape_agent) agent.shape_agent = make_agent(input, part.at, body, agent.contact_manager);
    return agent.shape_agent;
}
void drop_inner(TriggerAgent& agent) {
    if (!agent.shape_agent) return;
    virtual_call<void>(ptr(agent.shape_agent), kCleanUp);
    agent.shape_agent = 0;
}
void trigger_cast(guest::Call& c) {                        // (trigger, body, input, hits, hits at the start)
    TriggerAgent& agent = ref<TriggerAgent>(c.r.ecx);
    const addr trigger = c.args[0], body = c.args[1], input = c.args[2];
    const Local<CollisionBody> part;
    *part = part_of(trigger, kBoxOfTrigger);
    const Local<Nearest> met;
    *met = {kNearestTable, FLT_MAX, 0, 0, {0, 0, 0, 0, 0, 0, 0, FLT_MAX}};
    virtual_call<void>(ptr(agent.box_agent), kLinearCast, part.at, body, input, met.at, met.at);
    if (!met->found) return drop_inner(agent);
    const addr inner = inner_agent(agent, part, trigger, body, input);
    virtual_call<void>(ptr(inner), kLinearCast, part.at, body, input, c.args[3], c.args[4]);
}
void trigger_closest_points(guest::Call& c) {              // (trigger, body, input, points)
    TriggerAgent& agent = ref<TriggerAgent>(c.r.ecx);
    const addr trigger = c.args[0], body = c.args[1], input = c.args[2];
    const Local<CollisionBody> part;
    *part = part_of(trigger, kBoxOfTrigger);
    const Local<Flag> touched;
    *touched = {kFlagTable, 0};
    virtual_call<void>(ptr(agent.box_agent), kPenetrations, part.at, body, input, touched.at);
    if (!touched->found) return drop_inner(agent);
    const addr inner = inner_agent(agent, part, trigger, body, input);
    virtual_call<void>(ptr(inner), kClosestPoints, part.at, body, input, c.args[3]);
}

// ---- boxes in and out, and moving
bool locked(const HavokWorld& w) { return w.locked + w.locked_for_areas != 0; }
void unlock(addr world) {
    HavokWorld& w = ref<HavokWorld>(world);
    if (--w.locked == 0 && w.pending && !w.queue_held) guest::thiscall(kRunQueued, world);
}
struct Queued { uint8_t kind; addr phantom; uint32_t value, unused; }; // hkWorldOperation
constexpr uint8_t kQueuedBox = 0x11, kQueuedFilter = 0x13;
void queue(addr world, uint8_t kind, addr phantom, uint32_t value) {
    const port::Temporary<Queued> change;                  // copied, with the box that `value` points at
    *change = {kind, phantom, value, 0};
    guest::thiscall(kQueue, world, {to_guest(&*change)});
}
// The listeners that left while they were being told are only marked; now they are taken out.
void drop_gone_listeners(addr phantom) {
    Array& a = ref<Array>(phantom + kListeners);
    addr* const items = ptr<addr>(a.items);
    a.count = int32_t(std::remove(items, items + a.count, 0u) - items);
}
void move_area(addr phantom, addr box) {
    const addr world = ref<addr>(phantom + kWorldOfPhantom);
    if (!world) return;
    HavokWorld& w = ref<HavokWorld>(world);
    if (locked(w)) return queue(world, kQueuedBox, phantom, box);
    ++w.locked;
    std::vector<HandlePair> begin, end;
    move_box(w.broad_phase, collidable_of(phantom) + offsetof(Collidable, handle), box_at(box), begin, end);
    if (!begin.empty() || !end.empty()) {
        const auto [begun, ended] = physics::drop_named_in_both(std::span(begin), std::span(end));
        begin.resize(begun), end.resize(ended);
        end_pairs(w, end);
        begin_pairs(w, begin);
        drop_gone_listeners(phantom);
    }
    unlock(world);
}
void area_moved(guest::Call& c) { move_area(c.r.ecx, c.args[0]); }                             // (box)

addr handle_of(addr thing) { return collidable_of(thing) + offsetof(Collidable, handle); }
void add(const HavokWorld& w, addr thing, addr box) {
    std::vector<HandlePair> begin;
    add_box(w.broad_phase, handle_of(thing), box_at(box), begin);
    begin_pairs(w, begin);
}
void remove(const HavokWorld& w, addr thing) {
    std::vector<HandlePair> end;
    remove_box(w.broad_phase, handle_of(thing), end);
    end_pairs(w, end);
}
// A shape's box at a place, wider by `margin`.
void box_of_shape(addr phantom_or_body, addr transform, float margin, addr box) {
    virtual_call<void>(ptr(shape_of(collidable_of(phantom_or_body))), kShapeBox, transform, margin, box);
}
float half_contact_distance(addr world) { return contact_distance_of(world) * 0.5f; }
void add_body(guest::Call& c) {                            // (world, body): one without a shape has no box
    const addr world = c.args[0], body = c.args[1];
    if (!shape_of(collidable_of(body))) return;
    const Local<HavokBox> box;
    box_of_shape(body, transform_of(collidable_of(body)), half_contact_distance(world), box.at);
    add(ref<HavokWorld>(world), body, box.at);
}
void add_area(guest::Call& c) {                            // (world, phantom)
    const Local<HavokBox> box;
    virtual_call<void>(ptr(c.args[1]), kCalculateBox, box.at);
    add(ref<HavokWorld>(c.args[0]), c.args[1], box.at);
}
void remove_body(guest::Call& c) {                         // (world, body)
    if (shape_of(collidable_of(c.args[1]))) remove(ref<HavokWorld>(c.args[0]), c.args[1]);
}
void remove_area(guest::Call& c) { remove(ref<HavokWorld>(c.args[0]), c.args[1]); }                 // (world, phantom)

// The boxes of the two families, and their new places. A box is brought up to date at once, unless the world is locked.
void calculate_shape_box(guest::Call& c) {                 // (box)
    const addr phantom = c.r.ecx;
    box_of_shape(phantom, phantom + kTransform, half_contact_distance(ref<addr>(phantom + kWorldOfPhantom)), c.args[0]);
}
void copy_box(addr to, addr from) { ref<HavokBox>(to) = ref<HavokBox>(from); }
void calculate_box(guest::Call& c) { copy_box(c.args[0], c.r.ecx + kTransform); }              // (box): an area keeps it at +70
void set_box(guest::Call& c) {                             // (box)
    copy_box(c.r.ecx + kTransform, c.args[0]);
    move_area(c.r.ecx, c.r.ecx + kTransform);
}
void set_transform(guest::Call& c) {                       // (transform)
    const addr phantom = c.r.ecx, transform = c.args[0];
    std::memcpy(ptr(phantom + kTransform), ptr(transform), 64);
    const addr world = ref<addr>(phantom + kWorldOfPhantom);
    if (!world) return;
    const Local<HavokBox> box;
    box_of_shape(phantom, transform, half_contact_distance(world), box.at);
    move_area(phantom, box.at);
}
void set_position(guest::Call& c) {                        // (position, more margin)
    const addr phantom = c.r.ecx;
    std::memcpy(ptr(phantom + kPosition), ptr(c.args[0]), 16);
    const addr world = ref<addr>(phantom + kWorldOfPhantom);
    if (!world) return;
    const Local<HavokBox> box;
    box_of_shape(phantom, phantom + kTransform, half_contact_distance(world) + std::bit_cast<float>(c.args[1]), box.at);
    move_area(phantom, box.at);
}
// The filter has changed: the world looks again at every pair of this phantom's box.
void refilter_area(guest::Call& c) {                       // hkWorld::updateCollisionFilterOnPhantom(phantom, shapes too)
    const addr world = c.r.ecx, phantom = c.args[0];
    HavokWorld& w = ref<HavokWorld>(world);
    if (w.locked) return queue(world, kQueuedFilter, phantom, uint8_t(c.args[1]));
    w.locked = 1;
    std::vector<HandlePair> pairs;
    overlaps_of(w.broad_phase, handle_of(phantom), pairs);
    for (const HandlePair& p : pairs)
        if (p.second != handle_of(phantom)) judge_again(phantom, collidable_at(p.second), w.filter);
    if (c.args[1]) virtual_call<void>(ptr(phantom), kUpdateShapeFilters);
    unlock(world);
}

constexpr port::Binding method(addr at, const char* name, guest::Handler run, uint8_t arguments, port::Result result = port::Result::None) {
    return {"xmen", at, name, run, port::Convention::Thiscall, result, arguments, result == port::Result::None ? port::At::None : port::At::Eax, false};
}
constexpr port::Binding function(addr at, const char* name, guest::Handler run, uint8_t arguments) {
    return {"xmen", at, name, run, port::Convention::Cdecl, port::Result::None, arguments, port::At::None, false};
}
constexpr port::Binding kEntries[] = {
    method(0x6f5b90, "havok::move_area", &area_moved, 1),
    function(0x6ffa40, "havok::add_body_box", &add_body, 2),
    function(0x6ffb60, "havok::add_area_box", &add_area, 2),
    function(0x6ffc60, "havok::remove_body_box", &remove_body, 2),
    function(0x6ffd40, "havok::remove_area_box", &remove_area, 2),
    method(0x6f78b0, "havok::refilter_area", &refilter_area, 2),
    method(0x6fc490, "havok::set_area_transform", &set_transform, 1),
    method(0x6fc4f0, "havok::set_area_position", &set_position, 2),
    method(0x6fb380, "havok::set_area_box", &set_box, 1),
};
constexpr port::Binding kLists[] = {
    method(0x774530, "havok::tell_new_pairs", &begin_told, 3),
    method(0x7745a0, "havok::tell_gone_pairs", &end_told, 2),
    function(0x774680, "havok::drop_pairs_in_both", &cancel_pairs, 2),
    method(0x703e50, "havok::phantoms_gain", &tell_phantoms<kAdd>, 1),
    method(0x703eb0, "havok::phantoms_lose", &tell_phantoms<kRemove>, 1),
    method(0x6f9cf0, "havok::ask_area_listeners", &may_come, 1, port::Result::Dword),
    method(0x6f9d40, "havok::tell_area_listeners", &has_gone, 2),
    method(0x6fb620, "havok::add_to_box_area", &add_to_box, 1),
    method(0x6fb410, "havok::remove_from_box_area", &remove_from_box, 1),
    method(0x6fb3d0, "havok::in_box_area", &is_listed<addr, kListOfBox>, 2),
    method(0x6fa250, "havok::add_to_shape_area", &add_to_shape, 1),
    method(0x6fa1c0, "havok::remove_from_shape_area", &remove_from_shape, 1),
    method(0x6fa180, "havok::in_shape_area", &is_listed<addr, kListOfShape>, 2),
    method(0x6fdd90, "havok::add_to_caching_area", &add_to_caching, 1),
    method(0x6fdc90, "havok::remove_from_caching_area", &remove_from_caching, 1),
    method(0x6fdc40, "havok::in_caching_area", &is_listed<Cached, kListOfShape>, 2),
    method(0x6fdd40, "havok::refilter_caching_agents", &update_shape_filters, 0),
    {"xmen", 0x6f5e00, "havok::judge_pair_again", &judge_one, port::Convention::Cdecl, port::Result::None, 1, port::At::None, false},
    method(0x6fb330, "havok::area_box", &calculate_box, 1),
    method(0x6fc560, "havok::shape_area_box", &calculate_shape_box, 1),
    method(0x6fb480, "havok::ray_through_area", &ray_through_box, 2),
    method(0x6f1f00, "havok::trigger_cast", &trigger_cast, 5),
    method(0x6f2210, "havok::trigger_closest_points", &trigger_closest_points, 4),
    method(0x6d5030, "havok::keep_nearest_point", &keep_nearest, 1),
    method(0x6f4bb0, "havok::note_touch", &set_flag, 2),
};
} // namespace

void use_agents(addr (*make)(addr phantom, addr other)) { g_agents = make; }
void box_in(addr world, addr thing) {
    if (!shape_of(collidable_of(thing)) && is_body(thing)) return;
    const Local<HavokBox> box;
    if (is_body(thing)) box_of_shape(thing, transform_of(collidable_of(thing)), half_contact_distance(world), box.at);
    else virtual_call<void>(ptr(thing), kCalculateBox, box.at);
    add(ref<HavokWorld>(world), thing, box.at);
}
void box_out(addr world, addr thing) {
    if (!shape_of(collidable_of(thing)) && is_body(thing)) return;
    remove(ref<HavokWorld>(world), thing);
}
void boxes_moved(addr world, std::span<const addr> things) {
    const HavokWorld& w = ref<HavokWorld>(world);
    std::vector<HandlePair> begin, end;
    const Local<HavokBox> box;
    for (const addr thing : things) {
        if (!shape_of(collidable_of(thing))) continue;
        box_of_shape(thing, transform_of(collidable_of(thing)), half_contact_distance(world), box.at);
        move_box(w.broad_phase, handle_of(thing), box_at(box.at), begin, end);
    }
    if (begin.empty() && end.empty()) return;
    const auto [begun, ended] = physics::drop_named_in_both(std::span(begin), std::span(end));
    begin.resize(begun), end.resize(ended);
    end_pairs(w, end);
    begin_pairs(w, begin);
}
void judge_body(addr world, addr body) {
    if (!shape_of(collidable_of(body))) return;
    const HavokWorld& w = ref<HavokWorld>(world);
    std::vector<HandlePair> pairs;
    overlaps_of(w.broad_phase, handle_of(body), pairs);
    for (const HandlePair& p : pairs) {
        const addr other = collidable_at(p.second);
        if (p.second != handle_of(body) && ref<Handle>(p.second).kind == kPhantomKind) judge_again(owner_of(other), collidable_of(body), w.filter);
    }
}
std::span<const port::Binding> entry_bindings() { return kEntries; }
std::span<const port::Binding> list_bindings() { return kLists; }
} // namespace xmn::havok
