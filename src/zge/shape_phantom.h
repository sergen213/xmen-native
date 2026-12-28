#pragma once
// A shape that hears what overlaps it, and knows the entity it belongs to.
#include "zge/physics_original.h"

namespace xmn::zge {
struct Entity;
struct EntityShapePhantom {                              // zhkEntityShapePhantom, over hkpSimpleShapePhantom
    static constexpr uint32_t kBytes = 0x140;
    ShapeUser head;
    uint32_t of_library[73];
    Ptr<Entity> entity;                                  // +130
    uint32_t unknown_134[3];

    EntityShapePhantom* create(Entity*, Shape*, const Matrix* place, uint32_t filter);
    EntityShapePhantom* destroy(uint32_t free);
};
static_assert(offsetof(EntityShapePhantom, entity) == 0x130 && sizeof(EntityShapePhantom) == EntityShapePhantom::kBytes);
} // namespace xmn::zge
