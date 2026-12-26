#pragma once
// Two small functions of the engine that hand on matrices. Bound here so that a comparison can tell which words nobody has set.
#include "world/base.h"
#include "zge/entity.h"

namespace xmn::world {
void set_matrix_of_object(zge::GraphicObject*, const zge::Matrix*); // and brings all that hangs together with it up to date
void set_effect_matrix(addr effect, const Matrix*);
} // namespace xmn::world
