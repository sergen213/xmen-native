#pragma once
#include "port/port.h"
#include <span>
#include <vector>

namespace xmn::menus {
std::vector<std::span<const port::Binding>> bindings();   //  one table for each group of functions: displays in play, menu library, front end
std::vector<std::span<const port::Binding>> bindings_of_library();
std::vector<std::span<const port::Binding>> bindings_of_front_end();
}
