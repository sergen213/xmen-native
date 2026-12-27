// The Sidecar menus: 640x480 units, which the game stretches to the window. They get the 4:3 area in its middle.
#include "game/internal.h"
#include "menus/options.h"
#include <algorithm>

namespace xmn::game {
namespace {
Rect area() { return menu_area(global<int32_t>(at::window_width), global<int32_t>(at::window_height)); }

// The picture with the legal notices while the game starts: DrawPrimitiveUP(device, type, count, vertices, stride) over the whole window.
void draw_start_picture(guest::Call& c) {
    struct Vertex { float x, y, z, w; uint32_t color; float u, v; };
    const Rect r = area();
    Vertex* corner = guest::ptr<Vertex>(c.args[3]);
    for (int i = 0; i < 4; ++i) {
        corner[i].x = corner[i].x > 0 ? r.x + r.width : r.x;
        corner[i].y = corner[i].y > 0 ? r.y + r.height : r.y;
    }
}
} // namespace

void plan_menus(Plan& plan) {
    menus::options().front_end_keeps_shape = true;
    plan.before(0x42fbd1, "ff914c010000", "start picture", &draw_start_picture);
}
} // namespace xmn::game
