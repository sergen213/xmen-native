#pragma once
#include "port/port.h"
#include <span>
#include <vector>

namespace xmn::sidecar {
std::vector<std::span<const port::Binding>> bindings(); // containers, elements, properties, packages
} // namespace xmn::sidecar
