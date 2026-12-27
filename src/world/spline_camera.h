#pragma once
// A camera that goes along a path of the level while it looks along another one.
#include "world/original.h"

namespace xmn::world {
void end_spline_cameras(addr camera);
void* follow_path_with_camera(addr camera, addr path, addr look_path); // 0: it does already, or there is no path
} // namespace xmn::world
