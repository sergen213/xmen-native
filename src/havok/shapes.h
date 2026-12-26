#pragma once
#include "physics/physics.h"
#include "runtime/guest.h"
#include <map>

namespace xmn::havok {
// hkTransform: three columns of the rotation, then the place, 16 bytes each. A mirrored one is M * T * M with M = (-1, 1, 1).
physics::Place place(guest::addr transform, bool mirror = false);

// Builds shapes from Havok's objects. The classes of the game with "Mirrored" in their name hold the unchanged data of a part of the level
// that stands mirrored in x. A shape is shared while somebody uses it.
class Shapes {
    std::map<std::pair<guest::addr, bool>, std::weak_ptr<const physics::Shape>> known_;
    physics::ShapeRef mesh(guest::addr, bool mirror);
    physics::ShapeRef build(guest::addr, bool mirror);
public:
    uint32_t triangles = 0;                                // built so far
    std::map<guest::addr, uint32_t> unknown;               // tables of classes that nobody knows here
    physics::ShapeRef get(guest::addr shape, bool mirror = false);
    static float skin(guest::addr shape);                  // the radius around triangles and convex bodies that rays do not see
    static uint64_t mark(guest::addr shape);               // another number when the shape at this address is another one
};
} // namespace xmn::havok
