#pragma once
#include "port/port.h"
#include <span>
#include <vector>

namespace xmn::films {
std::vector<std::span<const port::Binding>> bindings();
}
