#pragma once
// The picture that stands on the screen while the game loads. A thread of its own draws it, with a bright bar that runs across.
#include "port/port.h"

namespace xmn::zge {
// A name that ends in "w" is read as raw pixels of red, green, blue and, with 32 bits, alpha; any other is a picture that Direct3D can read.
int show_loading_picture(const char* file, uint32_t width, uint32_t height, uint32_t bits); // always 1
void end_loading_picture();                             // waits for the thread and frees the picture
void draw_loading_picture();                            // one picture with the bar, shown
uint32_t loading_picture_thread(guest::addr own_handle); // ends once the picture does
} // namespace xmn::zge
