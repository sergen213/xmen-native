#pragma once
// Our broad phase (src/physics/broad_phase.h) answering the game in the place of Havok's: XMN_PHYSICS=areas, jolt and bodies.
#include "port/port.h"
#include <span>

namespace xmn::havok {
std::span<const port::Binding> area_bindings();            // the world gets our object instead of Havok's
} // namespace xmn::havok
