#pragma once
// The arrow that shows Iceman where his target is, also when it lies outside of the picture.
#include "heroes/objects.h"

namespace xmn::heroes {
struct GameCamera;
struct NavMarker {
    uint32_t table;
    uint8_t unknown_04[0xc];
    Vector target;                                 // 10
    uint32_t shown, listener;                      // 20
    uint8_t unknown_28[0x18];
    NavMarker* create();
    void destroy();
    NavMarker* destroy_with(uint32_t frees);
    void set_target(const Vector*);
    void draw();
};
static_assert(offsetof(NavMarker, shown) == 0x20 && sizeof(NavMarker) == 0x40);
struct ScreenPoint { Vector place; uint32_t unknown_10[2], color, unknown_1c; };
void put_on_screen(GameCamera* view, ScreenPoint* to, const Vector* from); // in pixels
uint32_t draw_marker(NavMarker*);
} // namespace xmn::heroes
