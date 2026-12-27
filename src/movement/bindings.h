#pragma once
#include "port/port.h"
#include <span>
#include <vector>

namespace xmn::movement {
std::vector<std::span<const port::Binding>> bindings();    // rotations, and how a character moves along surfaces
}
