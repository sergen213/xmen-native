// Where the parts of the displays stand in windows of other shapes than 4:3.
#include "menus/displays.h"
#include "menus/original.h"
#include <algorithm>
#include <array>
#include <string>

namespace xmn::menus {
namespace {
// How a part moves when the canvas has more units than 600x450: 0 stays left (top), 1 keeps its distance to the right (bottom). The original
// only knew 16:9 and moved most of these to the right, by a half or the whole of the 200 units more.
struct Part { const char* screen; const char* name; float x, y; };
constexpr std::array kParts{
    Part{"InGame", "HudElementsFore", 0.5f, 0.5f}, Part{"InGame", "HUD.INFOPOPUP", 0.5f, 1}, Part{"InGame", "HUD.SUBTITLES", 0.5f, 0},
    Part{"InGame", "HUD.WRONGWAY", 0.5f, 0.5f}, Part{"InGame", "HUD.BOSS", 1, 0}, Part{"InGame", "HUD.PICKUPS", 1, 0},
    Part{"InGame", "HUD.TIMER", 1, 0.5f}, Part{"InGame", "HUD.ALLY", 0, 1}, Part{"InGame", "ClearZ_BG2", 0, 1}, Part{"InGame", "ClearZ_BG3", 1, 0},
    Part{"Pause", "Pause", 0.5f, 0.5f},
};

// Plain rectangles that darken the whole display. They have 800x600 units, enough for 16:9 but not for wider windows.
struct Cover { const char* screen; const char* name; bool moves; }; // moves: inside a part above, with its place counted from the corner
constexpr std::array kCovers{
    Cover{"InGame", "HudElementsFore.ScreenFade", true}, Cover{"Pause", "ScreenFade", false}, Cover{"Pause", "Fadeout", false},
    Cover{"Pause", "Pause.CONFIRM.Fadeout", false}, Cover{"Pause", "Pause.Warning.Fadeout", false}, Cover{"PauseMenu", "FadeScreen", false},
};
}

Options& options() {
    static Options o;
    return o;
}

void move_parts(Size from, Size to) {
    for (const Part& p : kParts) {
        Slot* const screen = find(root(), p.screen);
        const auto move = [&](const char* axis, float distance) {
            if (distance == 0) return;
            if (Slot* const place = find(screen, (std::string(p.name) + axis).c_str())) place->set_number(place->number() + distance);
        };
        move(".Position.x", p.x * (to.width - from.width));
        move(".Position.y", p.y * (to.height - from.height));
    }
}
void stretch_covers() {
    const Size canvas = options().canvas;
    for (const Cover& cover : kCovers) {
        Slot* const screen = find(root(), cover.screen);
        const auto set = [&](const char* what, float value) { if (Slot* const s = find(screen, (std::string(cover.name) + what).c_str())) s->set_number(value); };
        set(".Width", std::max(800.f, canvas.width + 200));
        set(".Height", std::max(600.f, canvas.height + 50));
        if (cover.moves) {
            set(".Position.x", (kCanvas.width - canvas.width) / 2);
            set(".Position.y", (kCanvas.height - canvas.height) / 2 - 20);
        }
    }
}
void place_displays() {
    if (options().canvas == kCanvas) return;
    move_parts(kCanvas, options().canvas);
    stretch_covers();
}
} // namespace xmn::menus
