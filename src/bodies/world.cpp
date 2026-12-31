#include "bodies/world.h"
#include "bodies/shape.h"
#include <algorithm>
#include <cstring>

namespace xmn::bodies {
namespace {
std::vector<World*> g_worlds;                              // the game has one at a time
const WorldHooks* g_hooks = nullptr;

physics::Vec3 vec(const Vector& v) { return {v.x, v.y, v.z}; }
physics::Quat quat(const Quaternion& q) { return {q.x, q.y, q.z, q.w}; }
physics::Place place_of(const Motion& m) { return {vec(m.sweep.now.row[3]), quat(m.sweep.turn[1])}; }
physics::Motion jolt_motion(MotionKind k) {
    return k == MotionKind::Fixed ? physics::Motion::Fixed : k == MotionKind::Keyframed ? physics::Motion::Moved : physics::Motion::Free;
}
void motion_changed(addr motion) {
    for (World* const w : g_worlds) w->speeds_changed(motion);
}
} // namespace

void use_world_hooks(const WorldHooks* hooks) { g_hooks = hooks; }
World::World(addr record, bool jolt) : record_(record) {
    std::memset(touched_, 0xff, sizeof touched_);
    if (jolt) {
        physics::World::Settings settings{.gravity = vec(this->record().gravity), .as_original = true};
        // Contacts begin as far apart as the original's (hkCollisionInput, its tolerance).
        if (const addr input = this->record().collision_input) settings.look_ahead = guest::ref<float>(input + 8);
        jolt_ = std::make_unique<physics::World>(settings);
    }
    g_worlds.push_back(this);
    on_motion_changed(&motion_changed);
}
World::~World() { std::erase(g_worlds, this); }
World* World::of(addr record) {
    for (World* const w : g_worlds)
        if (w->record_ == record) return w;
    return nullptr;
}

// ---- the queue -----------------------------------------------------------------------------------------------------------------------------
void World::wait(Op op, std::span<const addr> things, uint32_t type, bool activate) {
    if (holds_bodies(op))
        for (const addr thing : things) add_user(guest::ptr<Body>(thing));
    else if (op == Op::Join || op == Op::Part)
        for (const addr thing : things) add_user(guest::ptr<Joint>(thing));
    queue_.push_back({op, {things.begin(), things.end()}, type, activate});
    ++record().pending;
}
int32_t World::holds(addr body) const {
    int32_t n = 0;
    for (const Waiting& w : queue_)
        if (holds_bodies(w.op)) n += int32_t(std::ranges::count(w.things, body));
    return n;
}
void World::unlock() {
    WorldRecord& r = record();
    if (--r.locked == 0 && r.pending && !r.held) run_waiting();
}
void World::run_waiting() {
    record().pending = 0;
    std::vector<Waiting> now;
    now.swap(queue_);                                      // what they do may wait again
    for (const Waiting& w : now) {
        Body* const b = guest::ptr<Body>(w.things[0]);
        // (the hook for what waited comes behind the loop)
        switch (w.op) {
        case Op::Add: add(w.things, w.activate); break;
        case Op::Remove: remove(w.things); break;
        case Op::Motion: set_motion(b, w.type, w.activate); break;
        case Op::Moved: moved(b); break;
        case Op::Shape: set_shape(b, w.type); break;
        case Op::AddPhantom: add_phantom(w.things[0]); break;
        case Op::RemovePhantom: remove_phantom(w.things[0]); break;
        case Op::Join: add_joint(guest::ptr<Joint>(w.things[0])); break;
        case Op::Part: remove_joint(guest::ptr<Joint>(w.things[0])); break;
        }
        if (holds_bodies(w.op))
            for (const addr thing : w.things) remove_user(guest::ptr<Body>(thing));
        else if (w.op == Op::Join || w.op == Op::Part)
            for (const addr thing : w.things) remove_user(guest::ptr<Joint>(thing));
    }
    if (g_hooks) g_hooks->waited(*this);
}

// ---- Jolt ----------------------------------------------------------------------------------------------------------------------------------
void World::match_touching() {
    const addr filter = record().filter;
    if (!filter) return;
    const uint32_t* const rows = guest::ptr<uint32_t>(filter + 0x1c); // LayerFilter::touched
    for (uint32_t a = 0; a < 32; ++a) {
        if (rows[a] == touched_[a]) continue;
        for (uint32_t b = 0; b < 32; ++b) jolt_->set_touching(uint8_t(a), uint8_t(b), rows[a] >> b & 1);
        touched_[a] = rows[a];
    }
}
void World::put_in_jolt(Body& b, Entry& e) {
    if (!jolt_ || !b.shape) return;
    match_touching();
    const Shape* const shape = guest::ptr<Shape>(b.shape);
    const Motion& m = motion_of(b);
    const MotionKind k = kind_of_motion(m.table);
    physics::BodySettings s{.shape = bodies::counterpart(shape), .place = place_of(m), .motion = jolt_motion(k), .filter = filter_of(b.filter),
        .friction = b.friction, .bounce = b.bounce, .linear_damping = m.damping, .angular_damping = m.spin_damping, .skin = margin(shape),
        .owner = guest::to_guest(&b), .order = e.order};
    if (falls(k)) {
        Matrix inertia;
        get_inertia_local(m, k, &inertia);
        s.weight = physics::Weight{.mass = mass_of(m), .inertia = {inertia.row[0].x, inertia.row[1].y, inertia.row[2].z}, .centre = vec(m.sweep.own_centre),
            // Havok's step does not hold a falling body to its most spin (27 rad/s with a limit of 10.5, measured): half a turn per step is ours.
            .most_speed = m.sweep.most_speed, .most_spin = 90};
    }
    e.id = jolt_->add(s);
    if (e.id == physics::kNoBody) return;
    jolt_->set_velocity(e.id, vec(m.speed), vec(m.spin));
    if (e.sleeping) jolt_->put_to_sleep(e.id);
    if (g_hooks) g_hooks->in_jolt(*this, &b, e.id);
    rejoin(guest::to_guest(&b));
}
void World::take_from_jolt(Entry& e) {
    if (jolt_ && e.id != physics::kNoBody) jolt_->remove(e.id);
    e.id = physics::kNoBody;
}
physics::BodyId World::jolt_id(const Body* b) const {
    const auto at = entries_.find(guest::to_guest(b));
    return at == entries_.end() ? physics::kNoBody : at->second.id;
}
void World::speeds_changed(addr motion) {
    const auto found = by_motion_.find(motion);
    if (found == by_motion_.end() || !jolt_) return;
    const Entry& e = entries_.at(found->second);
    if (e.id == physics::kNoBody) return;
    const Motion& m = *guest::ptr<Motion>(motion);
    jolt_->set_velocity(e.id, vec(m.speed), vec(m.spin));
    if (e.sleeping) jolt_->put_to_sleep(e.id);             // only wake() wakes
}

void World::follow(const Body* b) {
    const physics::BodyId id = jolt_id(b);
    if (id == physics::kNoBody) return;
    jolt_->set_place(id, place_of(motion_of(*b)));
    speeds_changed(b->motion);
}

// ---- bodies --------------------------------------------------------------------------------------------------------------------------------
void World::add(Body* b, bool activate) {
    const addr body = guest::to_guest(b);
    add(std::span(&body, 1), activate);
}
void World::add(std::span<const addr> bodies, bool activate) {
    if (locked()) return wait(Op::Add, bodies, 0, activate);
    lock();
    for (const addr body : bodies) {
        Body& b = *guest::ptr<Body>(body);
        if (!b.transform) b.transform = b.motion + uint32_t(offsetof(Motion, sweep));
        MotionSweep& s = motion_of(b).sweep;
        s.centre[0].w = 0, s.centre[1].w = 0;              // the step has no time yet
        add_user(&b);
        b.world = record_;
        bodies_.push_back(body);
        Entry& e = entries_[body];
        e = {.sleeping = !activate && !b.fixed, .motion = b.motion, .order = ++arrivals_};
        by_motion_[b.motion] = body;
        put_in_jolt(b, e);
    }
    if (g_hooks)
        for (const addr body : bodies) g_hooks->entered(*this, guest::ptr<Body>(body));
    for (const addr body : bodies) {
        tell_and_tidy(record().listeners, kAdded, body, teller());
        tell_listeners(guest::ptr<Body>(body)->entity_listeners, kAdded, body, teller());
    }
    unlock();
}
bool World::remove(Body* b) {
    const addr body = guest::to_guest(b);
    const bool now = !locked();
    remove(std::span(&body, 1));
    return now;
}
void World::remove(std::span<const addr> bodies) {
    if (locked()) return wait(Op::Remove, bodies);
    lock();
    for (const addr body : bodies)
        if (const auto at = entries_.find(body); at != entries_.end()) take_from_jolt(at->second);
    for (const addr body : bodies) {
        tell_and_tidy(record().listeners, kRemoved, body, teller());
        tell_listeners(guest::ptr<Body>(body)->entity_listeners, kRemoved, body, teller());
    }
    for (const addr body : bodies) {
        Body* const b = guest::ptr<Body>(body);
        if (!b->world) continue;
        drop_joints(body);
        if (g_hooks) g_hooks->left(*this, b);
        std::erase(bodies_, body);
        if (const auto at = entries_.find(body); at != entries_.end()) by_motion_.erase(at->second.motion), entries_.erase(at);
        b->world = 0;
        remove_user(b);
    }
    unlock();
}
void World::set_motion(Body* b, uint32_t type, bool activate) {
    const addr waiting = guest::to_guest(b);
    if (locked()) return wait(Op::Motion, std::span(&waiting, 1), type, activate);
    const auto old = uint32_t(motion_kind(*b));
    if (old == type) return;
    const bool falls_now = type != kUnmoving && type != kLed, fell = old != kUnmoving && old != kLed;
    if (falls_now && !fell && !motion_of(*b).held.saved) return; // made without a mass
    add_user(b);
    const addr body = guest::to_guest(b);
    const bool in_world = b->world != 0, island_changes = in_world && (old == kUnmoving) != (type == kUnmoving);
    if (island_changes) lock();
    change_motion(b, type, falls_now, fell, in_world ? &record().time : nullptr);
    if (const auto at = entries_.find(body); at != entries_.end()) {
        Entry& e = at->second;
        by_motion_.erase(e.motion);
        e.motion = b->motion, by_motion_[b->motion] = body;
        if (island_changes) {
            if (type == kUnmoving) step_to(motion_of(*b), record().step_time);
            e.sleeping = !activate && !b->fixed;
        }
        take_from_jolt(e);
        put_in_jolt(*b, e);
    }
    if (island_changes) unlock();
    remove_user(b);
}
void set_motion_of(Body* b, uint32_t type, bool activate) {
    if (b->world) return World::of(b->world)->set_motion(b, type, activate);
    const auto old = uint32_t(motion_kind(*b));
    if (old == type) return;
    const bool falls_now = type != kUnmoving && type != kLed, fell = old != kUnmoving && old != kLed;
    if (falls_now && !fell && !motion_of(*b).held.saved) return;
    add_user(b);
    change_motion(b, type, falls_now, fell, nullptr);
    remove_user(b);
}
void World::moved(Body* b) {
    const addr waiting = guest::to_guest(b);
    if (locked()) return wait(Op::Moved, std::span(&waiting, 1));
    lock();
    if (const auto at = entries_.find(guest::to_guest(b)); at != entries_.end() && at->second.id != physics::kNoBody)
        jolt_->set_place(at->second.id, place_of(motion_of(*b)));
    if (g_hooks) g_hooks->moved(*this, b);
    if (record().wake_moved) wake(b);
    unlock();
}
void World::set_shape(Body* b, addr shape) {
    const addr body = guest::to_guest(b);
    if (locked()) return wait(Op::Shape, std::span(&body, 1), shape);
    lock();
    const auto at = entries_.find(body);
    if (at != entries_.end()) take_from_jolt(at->second);
    bodies::set_shape(b, shape);
    tell_and_tidy(record().listeners, kShapeSet, body, teller());
    tell_listeners(b->entity_listeners, kShapeSet, body, teller());
    if (at != entries_.end()) put_in_jolt(*b, at->second);
    if (g_hooks && at != entries_.end()) g_hooks->moved(*this, b);
    unlock();
}
void World::refilter(Body* b) {
    const auto at = entries_.find(guest::to_guest(b));
    if (at == entries_.end()) return;
    if (g_hooks) g_hooks->refiltered(*this, b);
    if (at->second.id == physics::kNoBody) return;
    match_touching();
    jolt_->set_filter(at->second.id, filter_of(b->filter));
}
void World::wake(Body* b) {
    const auto at = entries_.find(guest::to_guest(b));
    if (at == entries_.end() || !at->second.sleeping || b->fixed) return;
    at->second.sleeping = false;
    if (at->second.id != physics::kNoBody) jolt_->wake(at->second.id);
}
void World::sleep(Body* b) {
    const auto at = entries_.find(guest::to_guest(b));
    if (at == entries_.end() || at->second.sleeping || b->fixed) return;
    at->second.sleeping = true;
    if (at->second.id != physics::kNoBody) jolt_->put_to_sleep(at->second.id);
}
bool World::sleeping(const Body* b) const {
    const auto at = entries_.find(guest::to_guest(b));
    return at != entries_.end() && at->second.sleeping;
}
void World::note_sleep(const Body* b, bool sleeping) {
    const auto at = entries_.find(guest::to_guest(b));
    if (at != entries_.end()) at->second.sleeping = sleeping;
}

// ---- phantoms ------------------------------------------------------------------------------------------------------------------------------
// A phantom of ours is counted like a body: +4 its size (0: not counted), +6 its users, +8 the world. One of the original is only listed.
void World::add_phantom(addr phantom) {
    if (record().locked + record().locked_for_areas) return wait(Op::AddPhantom, std::span(&phantom, 1));
    lock();
    if (!foreign_objects()) {
        ref<addr>(phantom + 8) = record_;
        if (ref<uint16_t>(phantom + 4)) ++ref<uint16_t>(phantom + 6);
    }
    ref<addr>(append(record().phantoms, 4)) = phantom;
    unlock();
}
void World::remove_phantom(addr phantom) {
    if (record().locked + record().locked_for_areas) return wait(Op::RemovePhantom, std::span(&phantom, 1));
    lock();
    Array& all = record().phantoms;
    for (int32_t i = 0; i < all.count; ++i)
        if (ref<addr>(all.items + 4 * uint32_t(i)) == phantom) {
            ref<addr>(all.items + 4 * uint32_t(i)) = ref<addr>(all.items + 4 * uint32_t(--all.count)); // the last one takes its place
            if (!foreign_objects()) {
                ref<addr>(phantom + 8) = 0;
                if (ref<uint16_t>(phantom + 4)) --ref<uint16_t>(phantom + 6);
            }
            break;
        }
    unlock();
}
} // namespace xmn::bodies
