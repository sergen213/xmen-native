// Contacts of the step, told to the collision listeners of the two bodies as the original's world tells them (0x700c40, 0x700d60): the first
// body's listeners, then the second's, each list from the last. Jolt's listener only collects; tell_contacts() runs on the game's thread while the
// world is locked, so what a listener changes waits.
#include "bodies/own.h"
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
template <class E> void tell(addr body, E& event, uint32_t slot) {
    Body* const b = guest::ptr<Body>(body);
    if (!b->collision_listeners.count) return;
    event.body = body;
    tell_and_tidy(b->collision_listeners, slot, to_guest(&event), teller());
}
} // namespace

void collect_touches(State& s) {
    s.world->jolt()->on_touch([&s](physics::TouchPhase phase, const physics::Touch& t) {
        if (phase == physics::TouchPhase::Lasts) return;
        const auto first = s.owners.find(t.first), second = s.owners.find(t.second);
        if (first == s.owners.end() || second == s.owners.end()) return;
        s.events.push_back({first->second, second->second, t.first_part, t.second_part, {t.place.x, t.place.y, t.place.z, 0}, {-t.normal.x, -t.normal.y, -t.normal.z, 0}, t.speed,
                            phase == physics::TouchPhase::Begins});
    });
}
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
