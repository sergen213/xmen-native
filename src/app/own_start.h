#pragma once
// XMN_START=own: our start in the place of the original's entry point, the start-up code of Visual C++ 7.1.
#include "port/port.h"
#include <span>

namespace xmn::app {
bool own_start_wanted();
// Code for the game's main thread. `tables`: every function of ours that is bound, among them the constructors of the game's static objects.
guest::addr own_start(std::span<const std::span<const port::Binding>> tables);
} // namespace xmn::app
