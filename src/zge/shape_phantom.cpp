#include "zge/shape_phantom.h"

namespace xmn::zge {
namespace {
constexpr addr kEntityShapePhantomTable = 0x7fafd4;
}
EntityShapePhantom* EntityShapePhantom::create(Entity* of, Shape* shape, const Matrix* place, uint32_t filter) {
    original::construct_shape_phantom(this, shape, place, filter);
    entity = ptr_to(of);
    head.table = kEntityShapePhantomTable;
    return this;
}
EntityShapePhantom* EntityShapePhantom::destroy(uint32_t free) {
    head.table = kEntityShapePhantomTable;
    original::destruct_shape_phantom(this);
    if (free & 1) original::release_physics(guest::to_guest(this), head.bytes, original::kPhantoms);
    return this;
}
} // namespace xmn::zge
