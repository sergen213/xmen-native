#include "world/setters.h"
#include "world/original.h"

namespace xmn::world {
void set_matrix_of_object(zge::GraphicObject* o, const zge::Matrix* to) {
    o->matrix = *to;
    for (zge::GraphicObject* up = o; up; up = up->links ? up->links->parent.get() : nullptr) o = up;
    original::object_moved(o);
}
void set_effect_matrix(addr effect, const Matrix* to) {
    constexpr uint8_t kMoved = 2;
    guest::ref<Matrix>(effect + 0x40) = *to;
    guest::ref<uint8_t>(effect + 0x91) |= kMoved;
}
addr construct_body_owner(addr owner, addr object, addr body, const Matrix* in_body) {
    struct Owner { addr table; uint32_t unknown_04, unknown_08; };
    guest::ref<addr>(owner + 0xa4) = object;
    guest::ref<Owner>(owner) = {original::kBodyOwnerTable, 1, 1};
    guest::ref<addr>(object + 0x190) = owner;
    original::set_place_in_body(in_body, owner);
    guest::ref<addr>(owner + 0xa0) = body;
    original::update_body_owner(owner, 0, 0);
    original::set_body_property(body, 1, owner, 0);
    return owner;
}
} // namespace xmn::world
