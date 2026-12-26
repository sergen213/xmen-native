#pragma once
// Three small functions of the engine that hand matrices on. Bound here so that a comparison can tell which words nobody has set.
#include "world/base.h"
#include "zge/entity.h"

namespace xmn::world {
void set_matrix_of_object(zge::GraphicObject*, const zge::Matrix*); // and brings all that hangs together with it up to date
void set_effect_matrix(addr effect, const Matrix*);
addr construct_body_owner(addr owner, addr object, addr body, const Matrix* in_body); // moves the object with the body; in_body: where it sits
} // namespace xmn::world
