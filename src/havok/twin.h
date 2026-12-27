#pragma once
#include "havok/shapes.h"
#include <optional>
#include <unordered_map>
#include <unordered_set>

namespace xmn::havok {
// The world of Havok a second time, in Jolt. Before every question it takes over what has changed: things that came and went, places, filters
// and shapes. Each thing is a Moved body, also what stands still, so that only the table of layers decides about touching.
struct Held { physics::Joint joint; guest::addr first = 0, second = 0; }; // two bodies of Havok; joint names none
std::optional<Held> joint_from(guest::addr joint);         // empty: a kind that is not known
class Twin {
public:
    physics::World& world(guest::addr havok_world);        // up to date
    guest::addr collidable(physics::BodyId id) const { return guest::addr(world_->owner(id)); }
    physics::ShapeRef shape(guest::addr s) { return shapes_.get(s); }
    physics::BodyId body(guest::addr collidable) const { const auto at = things_.find(collidable); return at == things_.end() ? physics::kNoBody : at->second.body; }
    // Which one came first. For all that needs an order: addresses and Jolt's numbers can differ between two runs that are equal for the game.
    uint32_t order(physics::BodyId id) const { const auto at = things_.find(collidable(id)); return at == things_.end() ? 0 : at->second.order; }
    physics::World& as_it_is() { return *world_; }
    void forget_places();                                  // after a step of the twin: all places are taken over anew
    void take_joints(guest::addr havok_world);             // of all ragdolls; only a step needs them. After world()
    void each_joint(auto&& f) const { for (const auto& entry : joints_) f(entry.first); }
private:
    struct Thing { physics::BodyId body = physics::kNoBody; guest::addr shape = 0; uint32_t filter = 0; uint64_t mark = 0; uint32_t seen = 0, order = 0; float transform[16] = {}; };
    void begin(guest::addr havok_world);
    guest::addr of_ = 0;
    float time_ = -1;
    uint32_t round_ = 0, last_order_ = 0;
    std::unique_ptr<physics::World> world_;
    std::unordered_map<guest::addr, Thing> things_;
    struct Bond { physics::JointId joint = physics::kNoJoint; physics::BodyId first = physics::kNoBody, second = physics::kNoBody; guest::addr limits = 0; uint32_t seen = 0; };
    std::unordered_map<guest::addr, Bond> joints_;
    std::unordered_set<guest::addr> unknown_joints_;
    Shapes shapes_;
};
Twin& twin();
} // namespace xmn::havok
