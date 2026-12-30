#pragma once
#include "port/port.h"
#include <span>

// Areas and the lists of phantoms on our broad phase (havok/areas.h). Both tables belong to it and do not work without it.
namespace xmn::havok {
// Boxes going into the broad phase, moving in it and leaving it. It is ours and not part of the program's memory, so these are never compared.
std::span<const port::Binding> entry_bindings();
// What is told of pairs, the lists, a ray through an area and the agent of a trigger: they only work on the program's memory.
std::span<const port::Binding> list_bindings();
} // namespace xmn::havok
