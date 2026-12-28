#pragma once
#include "port/port.h"
#include <span>
#include <vector>

namespace xmn::menus {
std::vector<std::span<const port::Binding>> bindings();   //  one table for each group of functions: displays in play, menu library, front end
std::vector<std::span<const port::Binding>> bindings_of_library();
std::vector<std::span<const port::Binding>> bindings_of_front_end();
std::vector<std::span<const port::Binding>> bindings_of_input();      // devices, pads, settings
std::vector<std::span<const port::Binding>> bindings_of_keys();       // page for keys, pointer
std::vector<std::span<const port::Binding>> bindings_of_fonts();
std::vector<std::span<const port::Binding>> bindings_of_program();
std::vector<std::span<const port::Binding>> bindings_of_save_library();    // start, window, main loop, end
}
