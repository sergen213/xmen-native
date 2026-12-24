// The Sidecar menus: 640x480 units, which the game stretches to the window. They get the 4:3 area in its middle.
#include "game/internal.h"

namespace xmn::game {
namespace {
Rect area() { return menu_area(global<int32_t>(at::window_width), global<int32_t>(at::window_height)); }

// 0x44b470(flags, quads, count, matrix): the menus pass a matrix that changes nothing, for positions in pixels.
void draw_menu_quad(guest::Call& c) {
    const Rect r = area();
    float* m = guest::ptr<float>(c.args[3]);
    m[0] *= r.width / float(global<int32_t>(at::window_width));
    m[5] *= r.height / float(global<int32_t>(at::window_height));
    m[12] += r.x;
    m[13] += r.y;
    c.r.eax = guest::call(0x44b470, {c.args[0], c.args[1], c.args[2], c.args[3]});
}
// Before SetScissorRect(device, rectangle) of a list that scrolls.
void clip_menu(guest::Call& c) {
    const Rect r = area();
    int32_t* edge = guest::ptr<int32_t>(c.args[1]);
    const float x = r.width / float(global<int32_t>(at::window_width)), y = r.height / float(global<int32_t>(at::window_height));
    for (int i = 0; i < 4; ++i) edge[i] = int32_t(float(edge[i]) * (i & 1 ? y : x) + (i & 1 ? r.y : r.x) + 0.5f);
}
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
void mouse_position(guest::Call&) {
    const Rect r = area();
    cells().mouse_x = global<int32_t>(0x8e02b4) - int32_t(r.x);
    cells().mouse_y = global<int32_t>(0x8e02b8) - int32_t(r.y);
}
} // namespace

void plan_menus(Plan& plan) {
    Cells& c = cells();
    plan.call(0x60f0a3, 0x44b470, "menu picture", &draw_menu_quad, 0);
    plan.call(0x60f788, 0x44b470, "menu text", &draw_menu_quad, 0);
    plan.before(0x60f346, "ff912c010000", "menu clipping", &clip_menu);
    plan.before(0x42fbd1, "ff914c010000", "start picture", &draw_start_picture);
    // 0x615bc0 publishes the mouse as Mouse/PosX and PosY in units.
    plan.before(0x615bc0, "51a108038e00", "menu mouse", &mouse_position);
    plan.operand(0x615bf5, "db05b4028e00", address(c.mouse_x));
    plan.operand(0x615c00, "da3578858300", address(c.menu_width));
    plan.operand(0x615c1e, "db05b8028e00", address(c.mouse_y));
    plan.operand(0x615c29, "da357c858300", address(c.menu_height));
}
} // namespace xmn::game
