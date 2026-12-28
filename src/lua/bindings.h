#pragma once
#include "port/port.h"
#include <span>
#include <vector>

namespace xmn::lua {
std::vector<std::span<const port::Binding>> bindings();   // strings, tables and values; functions, states and stacks; the collector
}
