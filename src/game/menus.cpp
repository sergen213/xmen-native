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
// Window procedure 0x623d20(return address, window, message, w, l). The menus compute with a mouse in the whole window, so the place in
// their area is stretched to that. On the bars beside the area the pointer stops at its edge.
void window_message(guest::Call& c) {
    if (c.args[2] < 0x200 || c.args[2] > 0x20a) return;
    const Rect r = area();
    const auto stretched = [](int16_t place, float start, float length, int32_t whole) {
        return uint32_t(std::clamp((float(place) - start) * float(whole) / length, 0.f, float(whole - 1)) + 0.5f);
    };
    if (r.width <= 0) return;
    c.args[4] = stretched(int16_t(c.args[4]), r.x, r.width, global<int32_t>(at::window_width))
              | stretched(int16_t(c.args[4] >> 16), r.y, r.height, global<int32_t>(at::window_height)) << 16;
}
} // namespace

void plan_menus(Plan& plan) {
    menus::options().front_end_keeps_shape = true;
    plan.before(0x42fbd1, "ff914c010000", "start picture", &draw_start_picture);
    plan.before(0x623d20, "a0100b8e00", "window message", &window_message);
}
} // namespace xmn::game
