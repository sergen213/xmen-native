#pragma once
// Havok's broad phase against ours (src/physics/broad_phase.h): the same calls, the pairs that begin and end, and the lists of the phantoms.
#include "port/port.h"
#include <ostream>
#include <span>

namespace xmn::havok {
std::span<const port::Binding> box_bindings();             // Havok answers; every call is compared
void report_boxes(std::ostream&);
} // namespace xmn::havok
