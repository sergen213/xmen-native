#pragma once
// Parts of the physics that no mission of the game uses: the ends of collectors of hits, and a listener of the world.
#include "world/base.h"

namespace xmn::world {
// Havok's collectors of what a query of the physics met. Their list is Havok's memory unless its room has the top bit.
void* destroy_point_collector(void* collector, uint32_t with_memory);   // hkAllCdPointCollector
void* destroy_pair_collector(void* collector, uint32_t with_memory);    // hkAllCdBodyPairCollector
void* destroy_ray_collector(void* collector, uint32_t with_memory);     // hkAllRayHitCollector
// A listener of the physics world hears that an entity's shape was set: it takes the entity out and adds it again.
void entity_shape_set(void* listener, void* entity);
} // namespace xmn::world
