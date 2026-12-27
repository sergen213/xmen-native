#pragma once
#include "port/port.h"
#include <cstdio>
#include <string_view>

namespace menu_lab {
xmn::guest::addr at(std::string_view name);                 // of the original function that the binding of this name stands for
void devices(std::FILE* out);                               // keyboard, mouse, pads and settings
void key_page(std::FILE* out);                              // the page for keys, on a graphics card that only notes what it is told
xmn::guest::addr load_code(const uint8_t* from, const uint8_t* to); // a copy that the guest can run
}
