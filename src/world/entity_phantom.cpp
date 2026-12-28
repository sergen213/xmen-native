#include "world/entity_phantom.h"
#include "world/original_director_events.h"
#include "world/physics_original.h"
#include <cstring>

namespace xmn::world {
EntityPhantom* EntityPhantom::construct(EntityPhantom* p, addr owner, addr shape, const void* transform, uint32_t filter) {
    original::construct_shape_phantom(p, shape, transform, filter);
    const addr at = guest::to_guest(p);
    guest::ref<addr>(at + 0x130) = owner;                  // original::entity_of_phantom()
    guest::ref<addr>(at) = original::kEntityPhantomTable;
    return p;
}
EntityPhantom* EntityPhantom::release(EntityPhantom* p, uint32_t how) {
    const addr at = guest::to_guest(p);
    guest::ref<addr>(at) = original::kEntityPhantomTable;
    original::destruct_shape_phantom(p);
    if (how & 1) original::release_physics_block(at, guest::ref<uint16_t>(at + 4), 0x2e);
    return p;
}
Vec* set_only_x(Vec* v, float x) {
    v->x = x;
    v->y = v->z = v->w = 0;
    return v;
}
void copy_vector(Vec* to, const Vec* from) {
    to->x = from->x;
    to->y = from->y;
    to->z = from->z;
    std::memcpy(&to->w, &from->w, 4);
}
} // namespace xmn::world
