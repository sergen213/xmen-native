// Contacts of the step, told to the collision listeners of the two bodies as the original's world tells them (0x700c40, 0x700d60): the first
// body's listeners, then the second's, each list from the last. Jolt's listener only collects; tell_contacts() runs on the game's thread while the
// world is locked, so what a listener changes waits.
#include "bodies/contacts.h"
#include "port/port.h"
#include "zge/physics_memory.h"

namespace xmn::bodies::own {
namespace {
using guest::ref, guest::to_guest;

struct Point { Vector place, normal; };
// A part of a list or a mesh as the original names it: a body of its own below the whole one (hkCdBody), with its key.
struct Piece { addr shape; uint32_t key; addr transform, parent; };                    // hkContactPoint; normal.w: distance
struct Added {                                             // hkContactPointAddedEvent
    addr first, second;                                    // collidables
    uint32_t kind;
    addr body;                                             // +0c: whose listeners are told
    addr point;
    uint32_t unknown_14;
    float speed;                                           // +18: towards each other
    uint32_t status;                                       // +1c: 0 takes the point; no listener of the game sets anything else
    addr manager;
    uint32_t properties;
};
struct Removed {                                           // hkContactPointRemovedEvent
    uint32_t number;
    addr point, first, second, body, manager;
};
static_assert(sizeof(Added) == 0x28 && offsetof(Added, speed) == 0x18 && sizeof(Removed) == 0x18);
constexpr uint32_t kContactAdded = 0, kContactRemoved = 2;

// The collidable that an event names: the body's own, or a piece below it.
addr named(addr body, uint32_t part, Piece& piece) {
    const addr whole = body + 0x14;
    if (part == physics::kNoPart) return whole;
    piece = {ref<addr>(whole), part, ref<addr>(whole + 8), whole};
    return to_guest(&piece);
}
// Havok names the falling body first and the fixed one last (every one of 6,900 points of missions 1 and 21, but 25), a led one between them.
// The game depends on it: a ragdoll counts the ends of its touches only as the first (0x522c60), a thing that is hit looks at the second.
int rank(addr body) {
    if (guest::ref<float>(guest::ref<addr>(body + 0x50) + 0xc0) > 0) return 0; // falls: it has a mass
    return guest::ref<uint8_t>(body + 0x91) ? 2 : 1;
}
template <class E> void tell(addr body, E& event, uint32_t slot) {
    Body* const b = guest::ptr<Body>(body);
    if (!b->collision_listeners.count) return;
    event.body = body;
    tell_and_tidy(b->collision_listeners, slot, to_guest(&event), teller());
}
} // namespace

void collect_touches(physics::World& world, const std::unordered_map<physics::BodyId, addr>& owners, std::vector<Event>& to) {
    // The original tells every point of a manifold by itself, when it comes and when it goes (0x704620, 0x704840).
    world.on_touch([&owners, &to](physics::TouchPhase, const physics::Touch& t) {
        if (t.points == t.before) return;
        const auto first = owners.find(t.first), second = owners.find(t.second);
        if (first == owners.end() || second == owners.end()) return;
        addr a = first->second, b = second->second;
        uint32_t a_part = t.first_part, b_part = t.second_part;
        float towards = -1;                                // the event's normal: from the second to the first
        if (rank(a) > rank(b)) std::swap(a, b), std::swap(a_part, b_part), towards = 1;
        for (uint8_t i = t.before; i < t.points; ++i) {
            const physics::Vec3 place = t.places[i];
            to.push_back({a, b, a_part, b_part, {place.x, place.y, place.z, 0}, {towards * t.normal.x, towards * t.normal.y, towards * t.normal.z, 0}, t.speeds[i], true});
        }
        for (uint8_t i = t.points; i < t.before; ++i) to.push_back({a, b, a_part, b_part, {}, {}, 0, false});
    });
}
void collect_touches(State& s) { collect_touches(*s.world->jolt(), s.owners, s.events); }
void tell_contacts(State& s) {
    while (!s.events.empty()) {                            // a listener may make more
        std::vector<Event> now;
        now.swap(s.events);
        for (const Event& e : now) {
            if (e.begins) {
                const zge::AlignedTemporary<Point> point;     // the game reads it with SSE
                *point = {e.place, e.normal};
                const zge::AlignedTemporary<Piece> first, second;
                const port::Temporary<Added> added;
                *added = {named(e.first, e.first_part, *first), named(e.second, e.second_part, *second), 1, 0, to_guest(&*point), 0, e.speed, 0, 0, 0};
                tell(e.first, *added, kContactAdded), tell(e.second, *added, kContactAdded);
            } else {
                const port::Temporary<Removed> removed;
                *removed = {0, 0, e.first, e.second, 0, 0};
                tell(e.first, *removed, kContactRemoved), tell(e.second, *removed, kContactRemoved);
            }
        }
    }
}
} // namespace xmn::bodies::own
