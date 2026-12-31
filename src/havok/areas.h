#pragma once
#include "havok/objects.h"
#include "port/port.h"
#include <span>
#include <vector>

namespace xmn::havok {
// Our broad phase takes the place of Havok's `hk3AxisSweep`, behind the same table: the world's factory makes our object.
std::span<const port::Binding> area_bindings();

// The calls on that object for code of ours. `broad_phase` is the object, `handle` that of a collidable; pairs are appended.
void add_box(addr broad_phase, addr handle, const physics::Box& box, std::vector<HandlePair>& begin);
void remove_box(addr broad_phase, addr handle, std::vector<HandlePair>& end);
void move_box(addr broad_phase, addr handle, const physics::Box& box, std::vector<HandlePair>& begin, std::vector<HandlePair>& end);
void overlaps_of(addr broad_phase, addr handle, std::vector<HandlePair>& pairs);
} // namespace xmn::havok
