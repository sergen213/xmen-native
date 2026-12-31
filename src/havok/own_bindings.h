#pragma once
#include "port/port.h"
#include <span>

namespace xmn::havok {
// Functions of Havok that are rewritten as they are: they run with every XMN_PHYSICS and are compared like the rest of the rewrite.
std::span<const port::Binding> own_bindings();
} // namespace xmn::havok
