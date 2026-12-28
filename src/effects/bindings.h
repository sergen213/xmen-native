#pragma once
#include "port/port.h"
#include <span>
#include <vector>

namespace xmn::effects {
std::vector<std::span<const port::Binding>> container_bindings();
std::vector<std::span<const port::Binding>> bindings();    // definitions of effects, their parts, the steps of scenes that deal with them
}
