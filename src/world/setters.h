#pragma once
// A small function of the engine that hands on a matrix. Bound here so that a comparison can tell which words nobody has set.
#include "world/base.h"

namespace xmn::world {
void set_effect_matrix(addr effect, const Matrix*);
} // namespace xmn::world
