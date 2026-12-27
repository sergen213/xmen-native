// The Sidecar menus: 640x480 units, which the game stretches to the window. They get the 4:3 area in its middle.
#include "d3d9/frame.h"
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
// 0x482660(font, float* position, text) of the page for key bindings.
void draw_page_text(guest::Call& c) {
    const Rect r = area();
    float* position = guest::ptr<float>(c.args[1]);
    position[0] = r.x + position[0] * r.width / float(global<int32_t>(at::window_width));
    position[1] = r.y + position[1] * r.height / float(global<int32_t>(at::window_height));
    c.r.eax = guest::call(0x482660, {c.args[0], c.args[1], c.args[2]});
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

// The page for key bindings and the pointer draw with a library of their own (0x624000 to 0x62a000), straight to the device.
void place_menu_draws(d3d9::Frame& frame) {
    if (!frame.back_buffer) return;
    const auto width = float(frame.back_buffer->desc.width), height = float(frame.back_buffer->desc.height);
    const Rect r = menu_area(int(width), int(height));
    if (r.width == width && r.height == height) return;
    const float x = r.width / width, y = r.height / height;
    for (d3d9::Draw& d : frame.draws) {
        if (d.caller < 0x624000 || d.caller >= 0x62a000) continue;
        d.viewport.x = r.x + d.viewport.x * x;
        d.viewport.y = r.y + d.viewport.y * y;
        d.viewport.width *= x;
        d.viewport.height *= y;
    }
}

void plan_menus(Plan& plan) {
    menus::options().front_end_keeps_shape = true;
    plan.before(0x42fbd1, "ff914c010000", "start picture", &draw_start_picture);
    plan.call(0x626c2e, 0x482660, "key page text", &draw_page_text, 0);
    plan.before(0x623d20, "a0100b8e00", "window message", &window_message);
}
} // namespace xmn::game
