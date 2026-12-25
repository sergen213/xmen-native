#pragma once
#include "port/port.h"
#include <span>
#include <vector>

namespace xmn::world {
std::vector<std::span<const port::Binding>> bindings();    // one table for each group of functions: objects, spawning and AI
}
