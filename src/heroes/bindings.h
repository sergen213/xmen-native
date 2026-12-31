#pragma once
#include "port/port.h"
#include <span>
#include <vector>

namespace xmn::heroes {
std::vector<std::span<const port::Binding>> bindings();    // one table for each group of functions: missions, characters, attacks and cameras
std::span<const port::Binding> small_bindings();           // the functions of a few forms, bindings_small.cpp
}
