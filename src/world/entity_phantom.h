#pragma once
// The phantom of an entity: Havok's "caching shape phantom" that also knows whose it is ("zhkCachingEntityShapePhantom"), and two
// small helpers for vectors of the physics.
#include "world/base.h"

namespace xmn::world {
struct EntityPhantom {
    static EntityPhantom* construct(EntityPhantom*, addr owner, addr shape, const void* transform, uint32_t filter);
    static EntityPhantom* release(EntityPhantom*, uint32_t how);
};
Vec* set_only_x(Vec*, float x);                            // y, z and w become 0
void copy_vector(Vec* to, const Vec* from);
} // namespace xmn::world
