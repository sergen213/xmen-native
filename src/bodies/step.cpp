// Our step (0x6f5e80) with XMN_PHYSICS=own: Jolt moves what falls and what the game leads by its speed, the records get places and speeds, the
// boxes move in our broad phase in the order in which the bodies came, the phantoms are told, then the listeners of contacts, then sleep.
#include "bodies/own.h"
#include "bodies/shape.h"
#include "havok/phantoms.h"
#include <bit>

namespace xmn::bodies::own {
namespace {
// Jolt has the truth after its step. The bodies that moved, in the order of the world.
std::vector<addr> write_back(State& s) {
    World& w = *s.world;
    physics::World& jolt = *w.jolt();
    std::vector<addr> moved;
    for (const addr body : w.bodies()) {
        Body* const b = guest::ptr<Body>(body);
        Motion& m = motion_of(*b);
        const MotionKind kind = kind_of_motion(m.table);
        if (kind == MotionKind::Fixed) continue;
        const physics::BodyId id = w.jolt_id(b);
        if (id == physics::kNoBody) continue;
        const bool asleep = falls(kind) && jolt.sleeping(id);
        if (asleep && w.sleeping(b)) continue;
        const physics::Vec3 v = jolt.velocity(id), a = jolt.angular_velocity(id);
        const bool still = !v.x && !v.y && !v.z && !a.x && !a.y && !a.z;
        if (kind == MotionKind::Keyframed && still) continue; // the game put it where it is
        const physics::Place p = jolt.place(id);
        const Vector at{p.position.x, p.position.y, p.position.z, m.sweep.now.row[3].w};
        const Quaternion turn{p.turn.x, p.turn.y, p.turn.z, p.turn.w};
        set_position_and_turn(m, &at, &turn);
        if (falls(kind)) m.speed = {v.x, v.y, v.z, 0}, m.spin = {a.x, a.y, a.z, 0};
        if (falls(kind)) w.note_sleep(b, asleep);
        moved.push_back(body);
    }
    return moved;
}
} // namespace

void step_world(guest::Call& c) {
    State* const s = state();
    const float seconds = std::bit_cast<float>(c.args[0]);
    c.r.eax = 0;
    if (!s || s->record != c.r.ecx || !(seconds > 0)) return;
    World& w = *s->world;
    apply_actions(*s, seconds);
    w.lock();
    w.record().time += seconds;
    w.record().step_time = w.record().time;
    w.jolt()->step(seconds);
    const std::vector<addr> moved = write_back(*s);
    havok::boxes_moved(s->record, moved);                  // phantoms first (docs/physics.md, "Order within a step")
    tell_volumes(*s, moved);
    tell_contacts(*s);
    w.unlock();                                            // what the listeners changed
}
} // namespace xmn::bodies::own
