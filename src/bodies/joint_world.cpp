// What a joint does in a world: the queue while it is locked, its bodies' sleep, and the same joint in Jolt.
#include "bodies/world.h"
#include <algorithm>

namespace xmn::bodies {
void World::add_joint(Joint* j) {
    const addr joint = guest::to_guest(j);
    if (locked()) return wait(Op::Join, std::span(&joint, 1));
    lock();
    add_user(j);
    j->owner = record_;
    // The original puts both into one island: a sleeping body wakes with a falling one that is awake.
    Body *const a = guest::ptr<Body>(j->body_a), *const b = guest::ptr<Body>(j->body_b);
    if (!a->fixed && !b->fixed && sleeping(a) != sleeping(b)) wake(a), wake(b);
    joints_.push_back({joint, physics::kNoJoint});
    join_in_jolt(joints_.back());
    unlock();
}
bool World::remove_joint(Joint* j) {
    const addr joint = guest::to_guest(j);
    if (locked()) {
        wait(Op::Part, std::span(&joint, 1));
        return false;
    }
    lock();
    if (const auto at = std::ranges::find(joints_, joint, &Bond::joint); at != joints_.end()) {
        if (jolt_) jolt_->part(at->id);
        joints_.erase(at);
        j->owner = 0;
        remove_user(j);
    }
    unlock();
    return true;
}
void World::join_in_jolt(Bond& bond) {
    bond.id = physics::kNoJoint;
    if (!jolt_) return;
    const Joint& j = *guest::ptr<Joint>(bond.joint);
    std::optional<physics::Joint> joint = jolt_joint(*guest::ptr<JointData>(j.data));
    if (!joint) return;
    const physics::BodyId a = jolt_id(guest::ptr<Body>(j.body_a)), b = jolt_id(guest::ptr<Body>(j.body_b));
    if (a == physics::kNoBody || b == physics::kNoBody) return;
    joint->first.body = b, joint->second.body = a;
    bond.id = jolt_->join(*joint);
}
void World::rejoin(addr body) {
    for (Bond& bond : joints_) {
        const Joint& j = *guest::ptr<Joint>(bond.joint);
        if (j.body_a != body && j.body_b != body) continue;
        jolt_->part(bond.id);                              // also gone already with the old body
        join_in_jolt(bond);
    }
}
void World::drop_joints(addr body) {                       // at once: the world is locked, and the body leaves now
    for (size_t i = 0; i < joints_.size();) {
        Joint* const j = guest::ptr<Joint>(joints_[i].joint);
        if (j->body_a != body && j->body_b != body) {
            ++i;
            continue;
        }
        if (jolt_) jolt_->part(joints_[i].id);
        joints_.erase(joints_.begin() + std::ptrdiff_t(i));
        j->owner = 0;
        remove_user(j);
    }
}
} // namespace xmn::bodies
