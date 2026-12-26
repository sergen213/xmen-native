#pragma once
#include "havok/shapes.h"
#include <unordered_map>

namespace xmn::havok {
// The world of Havok a second time, in Jolt. Before every question it takes over what has changed: things that came and went, places, filters
// and shapes. Each thing is a Moved body, also what stands still, so that only the table of layers decides about touching.
class Twin {
public:
    physics::World& world(guest::addr havok_world);        // up to date
    guest::addr collidable(physics::BodyId id) const { return guest::addr(world_->owner(id)); }
    physics::ShapeRef shape(guest::addr s) { return shapes_.get(s); }
    physics::BodyId body(guest::addr collidable) const { const auto at = things_.find(collidable); return at == things_.end() ? physics::kNoBody : at->second.body; }
    physics::World& as_it_is() { return *world_; }
    void forget_places();                                  // after a step of the twin: all places are taken over anew
private:
    struct Thing { physics::BodyId body = physics::kNoBody; guest::addr shape = 0; uint32_t filter = 0; uint64_t mark = 0; uint32_t seen = 0; float transform[16] = {}; };
    void begin(guest::addr havok_world);
    guest::addr of_ = 0;
    float time_ = -1;
    uint32_t round_ = 0;
    std::unique_ptr<physics::World> world_;
    std::unordered_map<guest::addr, Thing> things_;
    Shapes shapes_;
};
Twin& twin();
} // namespace xmn::havok
