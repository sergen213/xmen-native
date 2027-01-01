// XMN_PHYSICS=own: our functions at Havok's entries. The world, bodies, motions, shapes, phantoms and the agents of triggers are ours, with the
// original's fields at the original's places; the lists of areas and the boxes are those of src/havok, on the same objects. The questions of the
// game are answered by src/havok/bindings.cpp out of our world.
#include "bodies/own.h"
#include "bodies/joint.h"
#include "bodies/ragdoll_objects.h"
#include "bodies/shape.h"
#include "core/log.h"
#include "havok/bindings.h"
#include "havok/objects.h"
#include "havok/phantoms.h"
#include "havok/ragdoll.h"
#include "havok/shapes.h"
#include "port/port.h"
#include "zge/physics_memory.h"
#include <algorithm>
#include <bit>
#include <cstdlib>
#include <cstring>
#include <string_view>

namespace xmn::bodies {
namespace own {
namespace {
using guest::ptr, guest::ref, guest::to_guest;
using port::virtual_call;

std::unique_ptr<State> g_state;                            // the game has one world at a time

// Phantoms and worlds of the original (0x6fc680, 0x6fb720, 0x6f6df0).
constexpr addr kShapePhantomTable = 0x7f2d04, kCachingPhantomTable = 0x7f3094, kBoxPhantomTable = 0x7f2eac;
constexpr addr kMakeAreas = 0x75b680, kGainPhantoms = 0x703e50, kLosePhantoms = 0x703eb0;
constexpr uint32_t kPhantomMemory = 0x2e;
constexpr uint32_t kPhantomListeners = 0x5c, kOverlapListeners = 0x50, kTransform = 0x70, kBoxList = 0x90, kShapeList = 0x120;
constexpr uint32_t kAddedToWorld = 1, kRemovedFromWorld = 2, kDeletedPhantom = 4; // slots of a phantom's listeners
constexpr uint32_t kTriggerEntered = 7, kTriggerLeft = 8;  // slots of a trigger's callback (hkPhantomCallbackShape)

Array& array_at(addr at) { return ref<Array>(at); }
Shape* shape_at(addr s) { return ptr<Shape>(s); }
addr shape_of_thing(addr thing) { return havok::shape_of(havok::collidable_of(thing)); }
bool is_trigger(addr shape) { return shape && kind_of(shape_at(shape)) == Kind::Trigger; }

// ---- ghosts: what is in Jolt beside the bodies ----------------------------------------------------------------------------------------------
uint64_t mark_of(const Shape* s) {
    uint64_t h = 0xcbf29ce484222325;
    const char* const bytes = reinterpret_cast<const char*>(s);
    for (size_t i = 8; i + 4 <= s->bytes; i += 4) {
        uint32_t word;
        std::memcpy(&word, bytes + i, 4);
        h = (h ^ word) * 0x100000001b3;
    }
    return h;
}
void drop_ghost(State& s, addr thing) {
    const auto at = s.ghosts.find(thing);
    if (at == s.ghosts.end()) return;
    if (at->second.id != physics::kNoBody) s.world->jolt()->remove(at->second.id), s.owners.erase(at->second.id);
    s.ghosts.erase(at);
}
void sync_ghost(State& s, addr thing, addr shape) {
    Ghost& g = s.ghosts[thing];
    const addr collidable = havok::collidable_of(thing), transform = havok::transform_of(collidable);
    if (!shape || !transform) return;
    const uint32_t filter = havok::filter_of(collidable);
    const uint64_t mark = mark_of(shape_at(shape));
    physics::World& jolt = *s.world->jolt();
    if (g.id == physics::kNoBody || g.shape != shape || g.mark != mark) {
        if (g.id != physics::kNoBody) jolt.remove(g.id), s.owners.erase(g.id);
        g = {physics::kNoBody, shape, mark, filter, {}};
        std::memcpy(g.transform, ptr(transform), sizeof g.transform);
        const Shape* solid = shape_at(shape);
        if (kind_of(solid) == Kind::Trigger) solid = static_cast<const TriggerShape*>(solid)->inner.get();
        g.id = jolt.add({.shape = counterpart(solid), .place = havok::place(transform), .motion = physics::Motion::Moved, .filter = havok::filter(filter),
                         .skin = margin(solid), .ghost = true, .owner = thing});
        if (g.id != physics::kNoBody) s.owners[g.id] = thing;
        return;
    }
    if (std::memcmp(g.transform, ptr(transform), sizeof g.transform) != 0) {
        std::memcpy(g.transform, ptr(transform), sizeof g.transform);
        jolt.set_place(g.id, havok::place(transform));
    }
    if (g.filter != filter) jolt.set_filter(g.id, havok::filter(g.filter = filter));
}

// ---- the questions --------------------------------------------------------------------------------------------------------------------------
physics::World& question_world(addr world) {
    State* const s = g_state.get();
    if (!s || s->record != world) {
        log::error(log::Cat::App, "own physics: a question to the world {:x}, which is none of ours", world);
        std::abort();
    }
    const Array& phantoms = s->world->record().phantoms;
    for (int32_t i = 0; i < phantoms.count; ++i) {
        const addr phantom = ref<addr>(phantoms.items + 4 * uint32_t(i));
        if (const addr shape = shape_of_thing(phantom)) sync_ghost(*s, phantom, shape);
    }
    for (const addr body : s->triggers) sync_ghost(*s, body, shape_of_thing(body));
    return *s->world->jolt();
}
physics::ShapeRef question_shape(addr shape) { return counterpart(shape_at(shape)); }
addr question_collidable(physics::BodyId id) {
    const auto at = g_state->owners.find(id);
    return at == g_state->owners.end() ? 0 : havok::collidable_of(at->second);
}
uint32_t question_order(physics::BodyId id) {
    const auto at = g_state->owners.find(id);
    return at == g_state->owners.end() ? 0 : g_state->order[at->second];
}
bool question_ball_capsule(addr asker, addr other) { return kind_of(shape_at(asker)) == Kind::Capsule && kind_of(shape_at(other)) == Kind::Sphere; }

// The bodies whose shape is a trigger have a ghost in Jolt for the questions. The game gives a trigger its shape when it is in the world already.
void note_shape(State& s, addr body, addr shape) {
    const bool listed = std::ranges::find(s.triggers, body) != s.triggers.end();
    if (is_trigger(shape) == listed) return;
    if (!listed) return s.triggers.push_back(body);
    std::erase(s.triggers, body);
    drop_ghost(s, body);
}

void leave_volumes(State&, addr thing);                   // below the agents
void drop_actions(State&, addr body);

// ---- the hooks of World ---------------------------------------------------------------------------------------------------------------------
void came(State& s, addr thing) { s.order.try_emplace(thing, ++s.arrivals); }
void entered(World&, Body* b) {
    State& s = *g_state;
    const addr body = to_guest(b);
    came(s, body);
    if (!b->fixed && kind_of_motion(motion_of(*b).table) != MotionKind::Fixed) s.awake.push_back(body), show_island(s);
    note_shape(s, body, b->shape);
    havok::box_in(s.record, body);
}
void left(World& w, Body* b) {
    State& s = *g_state;
    const addr body = to_guest(b);
    tell_contacts(s);                                      // what ended when it left Jolt, while it still is what it was
    leave_volumes(s, body);
    drop_actions(s, body);
    havok::box_out(s.record, body);
    std::erase(s.triggers, body);
    drop_ghost(s, body);
    if (std::erase(s.awake, body)) show_island(s);
    s.order.erase(body);
    if (const physics::BodyId id = w.jolt_id(b); id != physics::kNoBody) s.owners.erase(id);
}
void moved(World&, Body* b) {
    const addr body = to_guest(b);
    havok::boxes_moved(g_state->record, {&body, 1});
}
void refiltered(World&, Body* b) { havok::judge_body(g_state->record, to_guest(b)); }
void in_jolt(World&, Body* b, physics::BodyId id) { g_state->owners[id] = to_guest(b); }
void waited(World&) {
    std::vector<std::function<void()>> now;
    now.swap(g_state->waiting);
    for (const auto& one : now) one();
}
constexpr WorldHooks kHooks{&entered, &left, &moved, &refiltered, &in_jolt, &waited};

// ---- phantoms -------------------------------------------------------------------------------------------------------------------------------
bool locked(const WorldRecord& r) { return r.locked + r.locked_for_areas != 0; }
void later(std::function<void()> what) {
    g_state->waiting.push_back(std::move(what));
    WorldRecord& r = g_state->world->record();
    if (!r.pending) r.pending = 1;
}
void tell_phantom_listeners(addr phantom, uint32_t slot) { tell_listeners(array_at(phantom + kPhantomListeners), slot, phantom, teller()); }
void put_phantom(addr phantom) {
    World& w = *g_state->world;
    if (locked(w.record())) return later([phantom] { put_phantom(phantom); });
    came(*g_state, phantom);
    w.add_phantom(phantom);                                // it would wait in a locked world
    w.lock();
    havok::box_in(g_state->record, phantom);
    tell_phantom_listeners(phantom, kAddedToWorld);
    w.unlock();
}
void take_phantom(addr phantom) {
    World& w = *g_state->world;
    if (locked(w.record())) return later([phantom] { take_phantom(phantom); });
    if (ref<addr>(phantom + 8) != g_state->record) return;
    w.lock();
    tell_phantom_listeners(phantom, kRemovedFromWorld);
    havok::box_out(g_state->record, phantom);
    drop_ghost(*g_state, phantom);
    g_state->order.erase(phantom);
    w.unlock();
    w.remove_phantom(phantom);
    if (ref<uint16_t>(phantom + 4) && !ref<uint16_t>(phantom + 6)) virtual_call<void>(ptr(phantom), 0, 1u); // the world's was the last use
}
void add_phantom(guest::Call& c) { put_phantom(c.args[0]); c.r.eax = c.args[0]; }
void remove_phantom(guest::Call& c) { take_phantom(c.args[0]); }

// The head that every phantom begins with (hkWorldObject, hkCdBody and the broad phase's handle), and its two lists of listeners.
void start_phantom(addr p, addr table, addr shape) {
    ref<addr>(p) = table;
    ref<uint16_t>(p + 6) = 1;
    ref<addr>(p + 8) = 0;
    ref<uint32_t>(p + 0xc) = 0, ref<uint32_t>(p + 0x10) = 0;
    ref<addr>(p + 0x14) = shape;
    ref<uint32_t>(p + 0x18) = ~0u;
    ref<addr>(p + 0x1c) = 0, ref<addr>(p + 0x20) = 0;
    ref<int32_t>(p + 0x24) = -0x14;
    ref<uint32_t>(p + 0x28) = 0;
    ref<uint8_t>(p + 0x2c) = havok::kPhantomKind, ref<int8_t>(p + 0x2d) = -0x14;
    ref<uint16_t>(p + 0x2e) = 0;
    ref<uint32_t>(p + 0x30) = 0, ref<uint32_t>(p + 0x34) = 0;
    array_at(p + 0x38) = kEmptyArray, array_at(p + 0x44) = kEmptyArray;
    array_at(p + kOverlapListeners) = kEmptyArray, array_at(p + kPhantomListeners) = kEmptyArray;
    if (shape && shape_at(shape)->bytes) add_user(shape_at(shape));
}
template <addr Table> void make_shape_phantom(guest::Call& c) { // (shape, transform, filter)
    const addr p = c.r.ecx;
    start_phantom(p, Table, c.args[0]);
    std::memcpy(ptr(p + kTransform), ptr(c.args[1]), 64);
    ref<addr>(p + 0x1c) = p + kTransform;
    ref<uint32_t>(p + 0x30) = c.args[2];
    array_at(p + kShapeList) = kEmptyArray;
    c.r.eax = p;
}
void make_box_phantom(guest::Call& c) {                    // (box, filter)
    const addr p = c.r.ecx;
    start_phantom(p, kBoxPhantomTable, 0);
    std::memcpy(ptr(p + kTransform), ptr(c.args[0]), 32);
    array_at(p + kBoxList) = kEmptyArray;
    ref<uint32_t>(p + 0x30) = c.args[1];
    c.r.eax = p;
}
// The destructors: the listeners hear of the end, the last first; the agents of a caching phantom end; arrays and the shape go.
void end_phantom(addr p) {
    const addr table = ref<addr>(p);
    drop_ghost(*g_state, p);
    Array& listeners = array_at(p + kPhantomListeners);
    for (int32_t i = listeners.count; i-- > 0;)
        if (const addr listener = ref<addr>(listeners.items + 4 * uint32_t(i))) virtual_call<void>(ptr(listener), kDeletedPhantom, p);
    if (table != kBoxPhantomTable) {
        Array& list = array_at(p + kShapeList);
        const uint32_t entry = table == kShapePhantomTable ? 4 : 8;
        // A game's subclass of either kind: a caching one has an agent in every entry.
        if (entry == 8)
            for (int32_t i = list.count; i-- > 0;)
                if (const addr agent = ref<addr>(list.items + 8 * uint32_t(i))) virtual_call<void>(ptr(agent), 6);
        release(list, entry);
    } else release(array_at(p + kBoxList), 4);
    release(array_at(p + kOverlapListeners), 4), release(listeners, 4);
    release(array_at(p + 0x38), 8), release(array_at(p + 0x44), 16);
    if (const addr shape = ref<addr>(p + 0x14); shape && shape_at(shape)->bytes) remove_user(shape_at(shape));
}
// The destructor proper, called by the game's subclasses; `Caching` and such by the table that the destructor writes first.
template <addr Table> void destroy_phantom(guest::Call& c) {
    ref<addr>(c.r.ecx) = Table;
    end_phantom(c.r.ecx);
}
template <addr Table> void delete_phantom(guest::Call& c) { // slot 0: (release memory)
    const addr p = c.r.ecx;
    ref<addr>(p) = Table;
    end_phantom(p);
    if (c.args[0] & 1) give_memory(p, ref<uint16_t>(p + 4), kPhantomMemory);
    c.r.eax = p;
}
void add_listener_at(guest::Call& c, uint32_t at) { add_listener(array_at(c.r.ecx + at), c.args[0]); }
void add_overlap_listener(guest::Call& c) { add_listener_at(c, kOverlapListeners); }
void remove_overlap_listener(guest::Call& c) { remove_listener(array_at(c.r.ecx + kOverlapListeners), c.args[0]); }
void add_phantom_listener(guest::Call& c) { add_listener_at(c, kPhantomListeners); }
void remove_phantom_listener(guest::Call& c) { remove_listener(array_at(c.r.ecx + kPhantomListeners), c.args[0]); }

// ---- the agent of a trigger in a caching phantom's list: it asks the box, and tells the trigger's callback who comes and goes ----------------
struct Agent { addr table, trigger, other; uint32_t inside; };
struct CastInput { addr dispatcher; uint32_t unknown_04; float within; uint32_t unknown_0c; float way[4]; };

// Whether the asker's shape meets the trigger's box on its way, or starts within this of it. Where it stands (closest points), the original asks the
// box for penetrations: only an overlap counts.
bool meets(const Agent& a, float within, const float* way) {
    State& s = *g_state;
    const addr asker = a.other;
    physics::World& w = question_world(s.record);
    const auto ghost = s.ghosts.find(a.trigger - 0x14);
    if (ghost == s.ghosts.end() || ghost->second.id == physics::kNoBody) return false;
    const physics::BodyId id = ghost->second.id;
    const auto only = [id](physics::BodyId other) { return other == id; };
    const physics::ShapeRef shape = question_shape(havok::shape_of(asker));
    const physics::Place from = havok::place(havok::transform_of(asker));
    physics::Filter all;
    all.all = true;
    if (way && (way[0] || way[1] || way[2])) {
        const physics::Vec3 to{from.position.x + way[0], from.position.y + way[1], from.position.z + way[2]};
        if (w.cast_shape(shape, from, to, all, only)) return true;
    }
    return !w.near(shape, from, within, all, only).empty();
}
void tell_trigger(const Agent& a, uint32_t slot, addr input) {
    const addr shape = havok::shape_of(a.trigger);
    const addr callback = ptr<TriggerShape>(shape)->callback;
    if (!callback) return;
    if (slot == kTriggerEntered) virtual_call<void>(ptr(callback), slot, a.trigger, a.other, input);
    else virtual_call<void>(ptr(callback), slot, a.trigger, a.other);
}
void ask(Agent& a, addr input, const float* way) {
    const bool inside = meets(a, way ? ref<float>(input + 8) : 0.0f, way);
    if (inside == (a.inside != 0)) return;
    a.inside = inside;
    tell_trigger(a, inside ? kTriggerEntered : kTriggerLeft, input);
}
Agent& agent_of(const guest::Call& c) { return ref<Agent>(c.r.ecx); }
void agent_closest_points(guest::Call& c) { ask(agent_of(c), c.args[2], nullptr); } // (asker, trigger, input, points)
void agent_cast(guest::Call& c) { ask(agent_of(c), c.args[2], ref<CastInput>(c.args[2]).way); } // (asker, trigger, input, hits, start)
void agent_end(guest::Call& c) {
    Agent& a = agent_of(c);
    if (a.inside) tell_trigger(a, kTriggerLeft, 0);
    guest::free(c.r.ecx);
}
void agent_filter(guest::Call&) {}                         // a box has no parts to choose
void agent_unwritten(guest::Call& c) {
    log::error(log::Cat::App, "own physics: {} is called, which nobody was known to call", c.name);
    std::abort();
}
addr agent_table() {
    static const addr made = [] {
        struct Slot { const char* name; guest::Handler run; uint32_t arguments; };
        constexpr Slot kSlots[]{{"trigger_agent::0", &agent_unwritten, 0}, {"trigger_agent::1", &agent_unwritten, 0}, {"trigger_agent::2", &agent_unwritten, 0},
            {"trigger_agent::closest_points", &agent_closest_points, 4}, {"trigger_agent::cast", &agent_cast, 5}, {"trigger_agent::5", &agent_unwritten, 0},
            {"trigger_agent::end", &agent_end, 0}, {"trigger_agent::filter", &agent_filter, 3}};
        std::vector<addr> thunks;
        for (const Slot& slot : kSlots) thunks.push_back(guest::make_thunk(slot.name, slot.run, 4 * slot.arguments));
        return guest::make_vtable(thunks);
    }();
    return made;
}
addr make_agent(addr phantom, addr other) {                // 0: only triggers have one
    if (!is_trigger(havok::shape_of(other))) return 0;
    const addr agent = guest::alloc(sizeof(Agent));
    ref<Agent>(agent) = {agent_table(), other, havok::collidable_of(phantom), 0};
    return agent;
}

// ---- falling bodies in the boxes of triggers ------------------------------------------------------------------------------------------------
// Havok's step has an agent for every falling body whose box meets a trigger's; it asks whether the two overlap. Led and fixed bodies do not collide
// with a fixed one, so triggers do not hear of them.
void tell_volume(const State& s, addr trigger, addr body, uint32_t slot) {
    tell_trigger({0, havok::collidable_of(trigger), havok::collidable_of(body), 1}, slot, s.world->record().collision_input);
}
void leave_volumes(State& s, addr thing) {                 // a trigger or a body goes
    for (size_t i = 0; i < s.inside.size();) {
        const auto [trigger, body] = s.inside[i];
        if (trigger != thing && body != thing) { ++i; continue; }
        s.inside.erase(s.inside.begin() + ptrdiff_t(i));
        tell_volume(s, trigger, body, kTriggerLeft);
    }
}

// ---- actions (hkAction): what acts on its body before every step. Only the game's jet pack is one. --------------------------------------------
constexpr addr kUnaryActionTable = 0x7f2fa8;
constexpr uint32_t kApplyAction = 2;                       // of an action's table, after the destructor and a listener
struct UnaryAction { addr table; uint16_t bytes, users; addr world; uint32_t unknown_0c, data, unknown_14; addr body; }; // hkUnaryAction
static_assert(offsetof(UnaryAction, body) == 0x18);
void make_unary_action(guest::Call& c) {                   // (body, data): 0x6fc6d0
    UnaryAction& a = ref<UnaryAction>(c.r.ecx);
    a.table = kUnaryActionTable, a.users = 1, a.world = 0, a.unknown_0c = 0, a.data = c.args[1], a.unknown_14 = 0, a.body = c.args[0];
    if (a.body && ref<uint16_t>(a.body + 4)) ++ref<uint16_t>(a.body + 6);
    c.r.eax = c.r.ecx;
}
void use_action(addr action) {
    UnaryAction& a = ref<UnaryAction>(action);
    if (a.bytes) ++a.users;
}
void leave_action(addr action) {
    UnaryAction& a = ref<UnaryAction>(action);
    if (a.bytes && !--a.users) virtual_call<void>(ptr(action), 0, 1u);
}
// The world's use of an action is counted while it waits for an unlocked world, too.
void place_action(addr action) {
    UnaryAction& a = ref<UnaryAction>(action);
    a.world = g_state->record;
    add_listener(ptr<Body>(a.body)->actions, action);
    g_state->actions.push_back(action);
}
void take_action(State& s, addr action) {
    UnaryAction& a = ref<UnaryAction>(action);
    if (a.world != s.record) return;
    remove_listener(ptr<Body>(a.body)->actions, action);
    std::erase(s.actions, action);
    a.world = 0;
    leave_action(action);
}
void drop_actions(State& s, addr body) {                   // a body that goes takes them with it
    for (size_t i = s.actions.size(); i-- > 0;)
        if (i < s.actions.size() && ref<UnaryAction>(s.actions[i]).body == body) take_action(s, s.actions[i]);
}

// ---- small things of Havok that the game's code calls -----------------------------------------------------------------------------------------
// hkWorldCinfo (0x6fc810): what a world is made from, with Havok's values for what the game leaves. Written as the original does, hole by hole.
void start_world_info(guest::Call& c) {
    const addr w = c.r.ecx;
    const auto word = [w](uint32_t at, uint32_t value) { ref<uint32_t>(w + at) = value; };
    const auto byte = [w](uint32_t at, uint8_t value) { ref<uint8_t>(w + at) = value; };
    const auto number = [w](uint32_t at, float value) { ref<float>(w + at) = value; };
    word(0, 0x7f2fcc), ref<uint16_t>(w + 6) = 1;
    word(0x10, 0), number(0x14, -9.8f), word(0x18, 0), word(0x1c, 0), word(0x20, 0x400), number(0x24, 0.2f), byte(0x28, 0);
    for (const uint32_t at : {0x30u, 0x34u, 0x38u}) number(at, -500);
    for (const uint32_t at : {0x40u, 0x44u, 0x48u}) number(at, 500);
    word(0x3c, 0), word(0x4c, 0), number(0x50, 0.1f), word(0x54, 0), number(0x58, 200), number(0x5c, 1.0f / 30), word(0x60, 0), word(0x64, 0);
    byte(0x68, 2), number(0x6c, 0.6f), number(0x70, 1), word(0x74, 4), number(0x7c, 0.01f), word(0x80, 20), number(0x84, 0.1f), number(0x88, 1);
    byte(0x8c, 1), number(0x90, 0.2f), byte(0x94, 1), byte(0x95, 4), byte(0x96, 1);
    c.r.eax = w;
}
addr root_of(addr collidable) {                            // hkCdBody::getRootCollidable
    while (const addr parent = ref<addr>(collidable + 0xc)) collidable = parent;
    return collidable;
}
addr room_for_one_more(addr array, uint32_t bytes) {
    Array& a = array_at(array);
    if (uint32_t(a.count) == a.size()) zge::grow_array(&a, bytes);
    return a.items + bytes * uint32_t(a.count++);
}
void add_body_pair(guest::Call& c) {                       // hkAllCdBodyPairCollector::addCdBodyPair(a, b), 0x6d6a20
    const addr at = room_for_one_more(c.r.ecx + 8, 16), a = c.args[0], b = c.args[1];
    ref<addr>(at) = root_of(a), ref<uint32_t>(at + 4) = ref<uint32_t>(a + 4);
    ref<addr>(at + 8) = root_of(b), ref<uint32_t>(at + 0xc) = ref<uint32_t>(b + 4);
}
void add_ray_hit(guest::Call& c) {                         // hkAllRayHitCollector::addRayHit(body, output), 0x6d8c10
    const addr at = room_for_one_more(c.r.ecx + 0x10, 0x30);
    std::memcpy(ptr(at), ptr(c.args[1]), 0x18);
    ref<addr>(at + 0x20) = root_of(c.args[0]);
}
constexpr uint32_t kMoppCodeMemory = 0x25;
void delete_mopp_code(guest::Call& c) {                    // hkMoppCode's deleting destructor (0x717350): its bytes, and itself
    const addr code = c.r.ecx;
    ref<addr>(code) = 0x7f3a8c;
    release(array_at(code + 0x20), 1);
    ref<addr>(code) = 0x7aeaf8;
    if (c.args[0] & 1) give_memory(code, ref<uint16_t>(code + 4), kMoppCodeMemory);
    c.r.eax = code;
}
// Functions of a few bytes, which the linker shares between classes of Havok and of the game: they answer the same whoever asks.
template <uint32_t Value> void answer(guest::Call& c) { c.r.eax = Value; }

// ---- the world ------------------------------------------------------------------------------------------------------------------------------
struct WorldInfo { uint8_t unknown_00[0x10]; Vector gravity; uint8_t unknown_20[0x10]; Vector low, high; float tolerance; addr filter; };
static_assert(offsetof(WorldInfo, low) == 0x30 && offsetof(WorldInfo, filter) == 0x54);

void nothing(guest::Call&) {}
// Who hears of pairs, by the kinds of the two: the phantoms of a pair, and nobody else (contacts are Jolt's).
addr pair_listeners() {
    static const addr made = [] {
        const addr quiet = guest::make_thunk("own::pair", &nothing, 4);
        const std::array<addr, 4> silent{quiet, quiet, quiet, quiet}, phantom{quiet, quiet, kGainPhantoms, kLosePhantoms};
        const addr ignore = guest::alloc(4), tell = guest::alloc(4), table = guest::alloc(64 * 4);
        ref<addr>(ignore) = guest::make_vtable(silent), ref<addr>(tell) = guest::make_vtable(phantom);
        for (uint32_t a = 0; a < 8; ++a)
            for (uint32_t b = 0; b < 8; ++b) ref<addr>(table + 4 * (a * 8 + b)) = a == havok::kPhantomKind || b == havok::kPhantomKind ? tell : ignore;
        return table;
    }();
    return made;
}
void destroy_world(guest::Call& c);
addr world_table() {
    static const addr made = [] {
        const std::array<addr, 1> slots{guest::make_thunk("own::destroy_world", &destroy_world, 4)};
        return guest::make_vtable(slots);
    }();
    return made;
}
void make_world(guest::Call& c) {                          // (info, version)
    const addr record = c.r.ecx;
    const WorldInfo& info = ref<WorldInfo>(c.args[0]);
    WorldRecord& r = ref<WorldRecord>(record);
    const uint16_t bytes = r.bytes;
    std::memset(ptr(record), 0, sizeof r);
    r.table = world_table(), r.bytes = bytes, r.users = 1;
    r.gravity = info.gravity, r.low = info.low, r.high = info.high;
    r.filter = info.filter;
    if (r.filter && ref<uint16_t>(r.filter + 4)) ++ref<uint16_t>(r.filter + 6);
    r.collision_input = guest::alloc(0x40);
    std::memset(ptr(r.collision_input), 0, 0x40);
    ref<addr>(r.collision_input) = guest::alloc(0x40);     // the dispatcher, which nothing of ours asks
    ref<float>(r.collision_input + 8) = info.tolerance;
    const port::Temporary<std::array<Vector, 2>> ends;
    *ends = {info.low, info.high};
    r.broad_phase = guest::call(kMakeAreas, {to_guest(&(*ends)[0]), to_guest(&(*ends)[1]), 0});
    r.pair_listeners = pair_listeners();
    r.wake_moved = 1;
    r.phantoms = kEmptyArray, r.listeners = kEmptyArray;
    g_state = std::make_unique<State>();
    g_state->record = record;
    g_state->world = std::make_unique<World>(record, true);
    g_state->island = guest::alloc(0x40);
    std::memset(ptr(g_state->island), 0, 0x40);
    array_at(g_state->island + 0x34) = kEmptyArray;
    const addr islands = guest::alloc(4);
    ref<addr>(islands) = g_state->island;
    array_at(record + 0x38) = {islands, 1, Array::kForeign | 1};
    collect_touches(*g_state);
    log::info(log::Cat::App, "own physics: world at {:x}, contacts from {} m", record, info.tolerance);
    c.r.eax = record;
}
void destroy_world(guest::Call& c) {                       // slot 0: (release memory)
    const addr record = c.r.ecx;
    if (State* const s = g_state.get(); s && s->record == record) {
        WorldRecord& r = s->world->record();
        while (r.phantoms.count) take_phantom(ref<addr>(r.phantoms.items + 4 * uint32_t(r.phantoms.count - 1)));
        const std::vector<addr> bodies = s->world->bodies();
        if (!bodies.empty()) s->world->remove(std::span(bodies));
        release(r.phantoms, 4), release(r.listeners, 4);
        if (const addr areas = r.broad_phase; !--ref<uint16_t>(areas + 6)) virtual_call<void>(ptr(areas), 0, 1u);
        if (const addr filter = r.filter; filter && ref<uint16_t>(filter + 4) && !--ref<uint16_t>(filter + 6)) virtual_call<void>(ptr(filter), 0, 1u);
        guest::free(ref<addr>(r.collision_input)), guest::free(r.collision_input);
        guest::free(ref<addr>(record + 0x38)), guest::free(s->island);
        g_state.reset();
    }
    if (c.args[0] & 1) give_memory(record, ref<uint16_t>(record + 4), kWorldMemory);
    c.r.eax = record;
}
void register_agents(guest::Call&) {}                      // 0x6d8df0: Jolt has its own
World& world_of(addr record) {
    if (!g_state || g_state->record != record) {
        log::error(log::Cat::App, "own physics: the world {:x} is none of ours", record);
        std::abort();
    }
    return *g_state->world;
}
void add_action(guest::Call& c) {                          // (action): 0x6f8760
    const addr action = c.args[0];
    use_action(action);
    const bool waits = locked(world_of(c.r.ecx).record());
    if (waits) later([action] { place_action(action); });
    else place_action(action);
    c.r.eax = waits ? 0 : action;
}
void remove_action(guest::Call& c) {                       // (action): 0x6f9ca0
    const addr action = c.args[0];
    if (locked(world_of(c.r.ecx).record())) later([action] { take_action(*g_state, action); });
    else take_action(*g_state, action);
}
float mass(Motion* m) { return mass_of(*m); }
void add_entity(guest::Call& c) {                          // (body, activate)
    world_of(c.r.ecx).add(ptr<Body>(c.args[0]), c.args[1] != 0);
    c.r.eax = c.args[0];
}
void remove_entity(guest::Call& c) {                       // (result, body)
    Body* const b = ptr<Body>(c.args[1]);
    ref<uint8_t>(c.args[0]) = b->world != 0 && world_of(c.r.ecx).remove(b);
    c.r.eax = c.args[0];
}
void add_entities(guest::Call& c) {                        // (bodies, count, activate)
    world_of(c.r.ecx).add(std::span(ptr<addr>(c.args[0]), c.args[1]), c.args[2] != 0);
}
void remove_entities(guest::Call& c) {                     // (bodies, count)
    world_of(c.r.ecx).remove(std::span(ptr<addr>(c.args[0]), c.args[1]));
}
void refilter_entity(guest::Call& c) {                     // (body, ...)
    Body* const b = ptr<Body>(c.args[0]);
    if (b->world) world_of(c.r.ecx).refilter(b);
}
void queue_phantom_change(guest::Call& c) {                // 0x6f5fd0: what phantoms.cpp could not do in a locked world
    struct Box { float corners[8]; };
    const addr world = c.r.ecx, change = c.args[0];
    const uint8_t kind = ref<uint8_t>(change);
    const addr phantom = ref<addr>(change + 4), value = ref<uint32_t>(change + 8);
    if (kind == 0x11) later([phantom, box = ref<Box>(value)] {
        const port::Temporary<Box> copy;
        *copy = box;
        guest::thiscall(0x6f5b90, phantom, {to_guest(&*copy)});
    });
    else if (kind == 0x13) later([world, phantom, value] { guest::thiscall(0x6f78b0, world, {phantom, value}); });
}
void run_queued(guest::Call& c) { world_of(c.r.ecx).run_waiting(); } // 0x6f5f60

// ---- bodies ---------------------------------------------------------------------------------------------------------------------------------
void body_info(guest::Call& c) { start_body_info(ptr<BodyInfo>(c.r.ecx)); c.r.eax = c.r.ecx; }
void new_body(guest::Call& c) { make_body(c.r.ecx, ptr<BodyInfo>(c.args[0])); c.r.eax = c.r.ecx; }
void motion_type(guest::Call& c) { set_motion_of(ptr<Body>(c.r.ecx), c.args[0], c.args[1] != 0); }
void after_move(Body* b) {
    if (b->world) world_of(b->world).moved(b);
}
void body_transform(guest::Call& c) {
    Body* const b = ptr<Body>(c.r.ecx);
    set_transform_of(b, ptr<zge::Matrix>(c.args[0])), after_move(b);
}
void body_position(guest::Call& c) {
    Body* const b = ptr<Body>(c.r.ecx);
    set_place_of(b, ptr<Vector>(c.args[0])), after_move(b);
}
void body_place_and_turn(guest::Call& c) {
    Body* const b = ptr<Body>(c.r.ecx);
    set_position_and_turn(motion_of(*b), ptr<Vector>(c.args[0]), ptr<zge::Quaternion>(c.args[1])), after_move(b);
}
void body_wake(guest::Call& c) {
    Body* const b = ptr<Body>(c.r.ecx);
    if (b->world) world_of(b->world).wake(b);
}
void body_sleep(guest::Call& c) {
    Body* const b = ptr<Body>(c.r.ecx);
    if (b->world) world_of(b->world).sleep(b);
}
template <Array Body::*List> void add_body_listener(guest::Call& c) { add_listener(ptr<Body>(c.r.ecx)->*List, c.args[0]); }
template <Array Body::*List> void remove_body_listener(guest::Call& c) { remove_listener(ptr<Body>(c.r.ecx)->*List, c.args[0]); }
void body_shape(guest::Call& c) {
    Body* const b = ptr<Body>(c.r.ecx);
    if (!b->world) return set_shape(b, c.args[0]);
    world_of(b->world).set_shape(b, c.args[0]);
    note_shape(*g_state, c.r.ecx, c.args[0]);
}
void body_centre(guest::Call& c) { set_centre(ptr<Body>(c.r.ecx), ptr<Vector>(c.args[0])); }

// ---- shapes ---------------------------------------------------------------------------------------------------------------------------------
const Vector* vector(uint32_t at) { return ptr<Vector>(at); }
float number(uint32_t word) { return std::bit_cast<float>(word); }
void sphere(guest::Call& c) { c.r.eax = to_guest(make_sphere(c.r.ecx, number(c.args[0]))); }
void box(guest::Call& c) { c.r.eax = to_guest(make_box(c.r.ecx, vector(c.args[0]), number(c.args[1]))); }
void capsule(guest::Call& c) { c.r.eax = to_guest(make_capsule(c.r.ecx, vector(c.args[0]), vector(c.args[1]), number(c.args[2]))); }
void cylinder(guest::Call& c) { c.r.eax = to_guest(make_cylinder(c.r.ecx, vector(c.args[0]), vector(c.args[1]), number(c.args[2]), number(c.args[3]))); }
void points(guest::Call& c) {
    c.r.eax = to_guest(make_points(c.r.ecx, c.args[0], int32_t(c.args[1]), int32_t(c.args[2]), ptr<zge::PhysicsArray<Vector>>(c.args[3]), number(c.args[4])));
}
void shifted(guest::Call& c) { c.r.eax = to_guest(make_shifted(c.r.ecx, shape_at(c.args[0]), vector(c.args[1]))); }
void placed(guest::Call& c) { c.r.eax = to_guest(make_placed(c.r.ecx, shape_at(c.args[0]), ptr<zge::Matrix>(c.args[1]))); }
void transformed(guest::Call& c) { c.r.eax = to_guest(make_transform(c.r.ecx, shape_at(c.args[0]), ptr<zge::Matrix>(c.args[1]))); }
void list(guest::Call& c) { c.r.eax = to_guest(make_list(c.r.ecx, ptr<guest::Ptr<Shape>>(c.args[0]), int32_t(c.args[1]))); }
void mesh(guest::Call& c) { c.r.eax = to_guest(make_mesh(c.r.ecx, number(c.args[0]), c.args[1])); }
void mesh_part(guest::Call& c) { add_part(shape_at(c.r.ecx), ptr<MeshPart>(c.args[0])); }
void tree(guest::Call& c) { c.r.eax = to_guest(make_tree(c.r.ecx, shape_at(c.args[0]), c.args[1])); }

// ---- joints and ragdolls (slice 4) ----------------------------------------------------------------------------------------------------------
void ragdoll_data(guest::Call& c) { start_ragdoll_data(c.r.ecx); c.r.eax = c.r.ecx; }
void limited_data(guest::Call& c) { start_limited_hinge(c.r.ecx); c.r.eax = c.r.ecx; }
void hinge_data(guest::Call& c) { start_hinge(c.r.ecx); c.r.eax = c.r.ecx; }
void place_hinge_data(guest::Call& c) {                    // (place in each body, axis in each)
    place_hinge(ptr<HingeData>(c.r.ecx), vector(c.args[0]), vector(c.args[1]), vector(c.args[2]), vector(c.args[3]));
}
void new_joint(guest::Call& c) {                           // (body, body, data, priority)
    make_joint(c.r.ecx, ptr<Body>(c.args[0]), ptr<Body>(c.args[1]), ptr<JointData>(c.args[2]), uint8_t(c.args[3]));
    c.r.eax = c.r.ecx;
}
void add_joint(guest::Call& c) { world_of(c.r.ecx).add_joint(ptr<Joint>(c.args[0])); c.r.eax = c.args[0]; }
void remove_joint(guest::Call& c) {                        // (result, joint)
    ref<uint8_t>(c.args[0]) = world_of(c.r.ecx).remove_joint(ptr<Joint>(c.args[1]));
    c.r.eax = c.args[0];
}
void new_ragdoll(guest::Call& c) {                         // (bodies, joints, skeleton)
    make_ragdoll(c.r.ecx, ref<Array>(c.args[0]), ref<Array>(c.args[1]), c.args[2]);
    c.r.eax = c.r.ecx;
}
void ragdoll_in(guest::Call& c) {                          // (world, refilter)
    c.r.eax = put_ragdoll(ptr<RagdollInstance>(c.r.ecx), world_of(c.args[0]), uint8_t(c.args[1]) != 0);
}
void ragdoll_out(guest::Call& c) { c.r.eax = take_ragdoll(ptr<RagdollInstance>(c.r.ecx)); }
// The frame of a body moves within it (havok/ragdoll.cpp): in a world, Jolt gets the body anew.
void frame_moved(addr body, const zge::rotations::BonePlace& pivot) {
    Body* const b = ptr<Body>(body);
    if (move_frame(b, pivot) && b->world) world_of(b->world).set_shape(b, b->shape);
}

constexpr port::Binding method(addr at, const char* name, guest::Handler run, uint8_t arguments) {
    return {"xmen", at, name, run, port::Convention::Thiscall, port::Result::Dword, arguments, port::At::Eax, false};
}
constexpr port::Binding function(addr at, const char* name, guest::Handler run, uint8_t arguments) {
    return {"xmen", at, name, run, port::Convention::Cdecl, port::Result::Dword, arguments, port::At::Eax, false};
}
constexpr port::Binding kTable[] = {
    method(0x6f6df0, "own::make_world", &make_world, 2),
    function(0x6d8df0, "own::register_agents", &register_agents, 1),
    method(0x6f5e80, "own::step_world", &step_world, 1),
    method(0x6f6040, "own::add_entity", &add_entity, 2),
    method(0x6f61e0, "own::remove_entity", &remove_entity, 2),
    method(0x6f7ef0, "own::add_entities", &add_entities, 3),
    method(0x6f8400, "own::remove_entities", &remove_entities, 2),
    method(0x6f7ae0, "own::refilter_entity", &refilter_entity, 3),
    method(0x6f6870, "own::add_phantom", &add_phantom, 1),
    method(0x6f6450, "own::remove_phantom", &remove_phantom, 1),
    method(0x6f5fd0, "own::queue_phantom_change", &queue_phantom_change, 1),
    method(0x6f5f60, "own::run_queued", &run_queued, 0),
    method(0x6fbc30, "own::body_info", &body_info, 0),
    method(0x6fae20, "own::make_body", &new_body, 1),
    method(0x6faa70, "own::set_motion_type", &motion_type, 3),
    method(0x6fae00, "own::set_body_transform", &body_transform, 1),
    method(0x6fadb0, "own::set_body_position", &body_position, 1),
    method(0x6fadd0, "own::set_body_place_and_turn", &body_place_and_turn, 2),
    method(0x6f4ed0, "own::wake", &body_wake, 0),
    method(0x6f4f00, "own::sleep", &body_sleep, 0),
    method(0x6f5010, "own::add_entity_listener", &add_body_listener<&Body::entity_listeners>, 1),
    method(0x6f4e10, "own::remove_entity_listener", &remove_body_listener<&Body::entity_listeners>, 1),
    method(0x6f5080, "own::add_collision_listener", &add_body_listener<&Body::collision_listeners>, 1),
    method(0x6f4e60, "own::remove_collision_listener", &remove_body_listener<&Body::collision_listeners>, 1),
    method(0x6faae0, "own::set_body_shape", &body_shape, 1),
    method(0x6fac20, "own::set_body_centre", &body_centre, 1),
    method(0x6fa350, "own::make_shape_phantom", &make_shape_phantom<kShapePhantomTable>, 3),
    method(0x6fdf50, "own::make_caching_phantom", &make_shape_phantom<kCachingPhantomTable>, 3),
    method(0x6fb720, "own::make_box_phantom", &make_box_phantom, 2),
    method(0x6fa390, "own::destroy_shape_phantom", &destroy_phantom<kShapePhantomTable>, 0),
    method(0x6fdf90, "own::destroy_caching_phantom", &destroy_phantom<kCachingPhantomTable>, 0),
    method(0x6fb7c0, "own::destroy_box_phantom", &destroy_phantom<kBoxPhantomTable>, 0),
    method(0x6fa590, "own::delete_shape_phantom", &delete_phantom<kShapePhantomTable>, 1),
    method(0x6fe1c0, "own::delete_caching_phantom", &delete_phantom<kCachingPhantomTable>, 1),
    method(0x6fb990, "own::delete_box_phantom", &delete_phantom<kBoxPhantomTable>, 1),
    method(0x5d0630, "own::delete_iceman_phantom", &delete_phantom<kBoxPhantomTable>, 1), // the game's own kind of box phantom
    method(0x6f59b0, "own::add_overlap_listener", &add_overlap_listener, 1),
    method(0x6f5920, "own::remove_overlap_listener", &remove_overlap_listener, 1),
    method(0x6f5970, "own::add_phantom_listener", &add_phantom_listener, 1),
    method(0x6f58d0, "own::remove_phantom_listener", &remove_phantom_listener, 1),
    method(0x6d6670, "own::make_sphere", &sphere, 1),
    method(0x6d7220, "own::make_box", &box, 2),
    method(0x6d7f40, "own::make_capsule", &capsule, 3),
    method(0x6db860, "own::make_cylinder", &cylinder, 4),
    method(0x6d5f40, "own::make_points", &points, 5),
    method(0x6d9660, "own::make_shifted", &shifted, 2),
    method(0x6d9060, "own::make_placed", &placed, 2),
    method(0x6d6ba0, "own::make_transform", &transformed, 2),
    method(0x6dbe60, "own::make_list", &list, 2),
    method(0x6dc580, "own::make_mesh", &mesh, 2),
    method(0x6dc4c0, "own::add_part", &mesh_part, 1),
    method(0x6dc710, "own::make_tree", &tree, 2),
    // Joints and ragdolls (slice 4).
    method(0x6cde30, "own::ragdoll_joint_data", &ragdoll_data, 0),
    method(0x6fc990, "own::limited_hinge_data", &limited_data, 0),
    method(0x6fe270, "own::hinge_data", &hinge_data, 0),
    method(0x6fe2c0, "own::place_hinge", &place_hinge_data, 4),
    method(0x6fd370, "own::make_joint", &new_joint, 4),
    method(0x6f6390, "own::add_joint", &add_joint, 1),
    method(0x6f63f0, "own::remove_joint", &remove_joint, 2),
    method(0x7189a0, "own::make_ragdoll", &new_ragdoll, 3),
    method(0x718890, "own::put_ragdoll", &ragdoll_in, 2),
    method(0x718920, "own::take_ragdoll", &ragdoll_out, 0),
    // Actions: of the jet packs, which no mission of 1 to 24 has.
    method(0x6f8760, "own::add_action", &add_action, 1),
    method(0x6f9ca0, "own::remove_action", &remove_action, 1),
    method(0x6fc6d0, "own::unary_action", &make_unary_action, 2),
    port::method<&mass>(0x6fbd70, "own::mass_of_motion"),
    method(0x6fc810, "own::start_world_info", &start_world_info, 0),
    method(0x6d6a20, "own::add_body_pair", &add_body_pair, 2),
    method(0x6d8c10, "own::add_ray_hit", &add_ray_hit, 2),
    method(0x717350, "own::delete_mopp_code", &delete_mopp_code, 1),
    method(0x6d5090, "own::answer_9", &answer<9>, 0),
    method(0x6d6400, "own::answer_0", &answer<0>, 0),
    method(0x6dc670, "own::answer_24", &answer<24>, 0),
    method(0x707a10, "own::answer_128", &answer<128>, 0),
    method(0x707a20, "own::answer_7", &answer<7>, 0),
    method(0x707b40, "own::answer_6", &answer<6>, 0),
    method(0x708370, "own::answer_5", &answer<5>, 0),
    method(0x7087f0, "own::answer_4", &answer<4>, 0),
    method(0x70b220, "own::answer_11", &answer<11>, 0),
    method(0x709880, "own::answer_2", &answer<2>, 0),
    method(0x7075b0, "own::answer_3", &answer<3>, 0),
    method(0x6d7e90, "own::hear_nothing", &nothing, 3),
};
} // namespace

State* state() { return g_state.get(); }
void apply_actions(State& s, float seconds) {
    if (s.actions.empty()) return;
    const float start = s.world->record().time;
    const port::Temporary<std::array<float, 4>> step;      // hkStepInfo: from, to, how long, one through that
    *step = {start, start + seconds, seconds, 1 / seconds};
    for (const addr action : std::vector(s.actions)) virtual_call<void>(ptr(action), kApplyAction, to_guest(&*step));
}
void tell_volumes(State& s, const std::vector<addr>& moved) {
    if (s.triggers.empty()) return;
    for (const addr trigger : s.triggers) sync_ghost(s, trigger, shape_of_thing(trigger));
    physics::World& jolt = *s.world->jolt();
    const auto is_box = [&s](physics::BodyId id) {
        const auto at = s.owners.find(id);
        return at != s.owners.end() && s.ghosts.contains(at->second) && is_trigger(shape_of_thing(at->second));
    };
    std::vector<addr> now;
    for (const addr body : moved) {
        Body* const b = ptr<Body>(body);
        if (!b->world || !falls(kind_of_motion(motion_of(*b).table))) continue;
        const addr collidable = havok::collidable_of(body), shape = havok::shape_of(collidable);
        if (!shape || is_trigger(shape)) continue;
        now.clear();
        for (const physics::Near& n : jolt.near(question_shape(shape), havok::place(havok::transform_of(collidable)), 0,
                                                havok::filter(havok::filter_of(collidable)), is_box))
            if (const addr trigger = s.owners.at(n.body); std::ranges::find(now, trigger) == now.end()) now.push_back(trigger);
        std::ranges::sort(now, {}, [&s](addr trigger) { return s.order.at(trigger); });
        // Who is in no longer, then who came in.
        for (size_t i = 0; i < s.inside.size();) {
            const auto [trigger, who] = s.inside[i];
            if (who != body || std::erase(now, trigger)) { ++i; continue; }
            s.inside.erase(s.inside.begin() + ptrdiff_t(i));
            tell_volume(s, trigger, body, kTriggerLeft);
        }
        for (const addr trigger : now) {
            s.inside.emplace_back(trigger, body);
            tell_volume(s, trigger, body, kTriggerEntered);
        }
    }
}
void show_island(State& s) {
    Array& bodies = array_at(s.island + 0x34);
    if (bodies.size() < s.awake.size()) {
        const uint32_t room = std::max<uint32_t>(64, uint32_t(s.awake.size()) * 2);
        const addr items = guest::alloc(room * 4);
        if (bodies.items) guest::free(bodies.items);
        bodies.items = items, bodies.room = Array::kForeign | room;
    }
    if (!s.awake.empty()) std::memcpy(ptr(bodies.items), s.awake.data(), s.awake.size() * 4);
    bodies.count = int32_t(s.awake.size());
}
} // namespace own

void install_own() {
    const char* const wish = std::getenv("XMN_PHYSICS");
    if (!wish || std::string_view(wish) != "own") return;
    use_world_hooks(&own::kHooks);
    havok::use_source({&own::question_world, &own::question_shape, &own::question_collidable, &own::question_order, &own::question_ball_capsule});
    havok::use_agents(&own::make_agent);
    havok::use_frame_mover(&own::frame_moved);
    guest::ref<guest::addr>(body_table() + 2 * 4) = 0x6faae0; // setShape, which the game calls through the table
    port::install(own::kTable, port::Mode::Native);
    static std::vector<port::Binding> slots;
    slots.clear();
    for (const OriginalSlot& s : original_slots()) slots.push_back(own::method(s.original, s.name, s.run, s.arguments));
    port::install(slots, port::Mode::Native);
    log::info(log::Cat::App, "the physics are ours: nothing of Havok is made or stepped");
}
} // namespace xmn::bodies
