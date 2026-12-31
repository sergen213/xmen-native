#pragma once
// The device and the frame of the whole drawing: its start and end, one whole picture, the picture of one camera, the picture while
// something is loaded.
#include "runtime/guest.h"
#include "zge/math.h"
#include <cstdint>

namespace xmn::zge {
struct Camera;

int start_device();                                     // the renderer's own part of it: lists, shaders, usual numbers; always 1
// Gives the device the size the settings ask for. The arguments are not read; whether the device is reset at all is decided by a byte
// of the program that nothing writes.
void set_screen_mode(uint32_t width, uint32_t height, uint32_t refresh_rate);
int end_device();                                       // always 1

int draw_everything();                                  // cameras that draw into textures, mirrors, the world, what lies on top; always 1
void save_screenshot();                                    // Print Screen: of the screen, into the documents of the player
// clears: bit 0 the camera's own area, bit 1 the whole target. target: a surface to draw into, 0: what is the target already. view: the
// camera is seen from here for this one picture. unstretched: pictures of the screen are stretched a little, one into a texture is not.
int draw_camera_picture(Camera*, uint32_t clears, guest::addr target, const Matrix* view, uint32_t unstretched); // 0: the device refused
void draw_scene_lists();                                // what the camera that draws has put into the lists, and empties them
void update_listed_materials();                         // those that change by themselves; also lets finished reads of files arrive
int draw_single_picture(guest::addr draw, guest::addr context); // outside the main loop, as while loading: draw(context), then it; always 1
} // namespace xmn::zge
