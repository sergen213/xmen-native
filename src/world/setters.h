#pragma once
// Small functions of the engine that hand things on. Bound here so that a comparison can tell which words nobody has set.
#include "world/original.h"

namespace xmn::world {
addr create_effect(EffectOrder*);               // 0: there is none with this name
void set_effect_matrix(addr effect, const Matrix*);
} // namespace xmn::world
