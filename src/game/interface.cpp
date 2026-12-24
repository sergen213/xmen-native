// The in-game display on a canvas with the shape of the window; docs/camera-analysis.md, "In-game display".
#include "core/log.h"
#include "game/internal.h"
#include <array>
#include <bit>
#include <cmath>
#include <format>
#include <map>
#include <utility>

namespace xmn::game {
namespace {
Size g_canvas;                                    // in use
guest::addr g_radar = 0;

// How a part moves when the canvas has more units than 600x450: 0 stays left (top), 1 keeps its distance to the right (bottom).
struct Part { const char* screen; const char* name; float x, y; };
constexpr std::array kParts{
    Part{"InGame", "HudElementsFore", 0.5f, 0.5f}, Part{"InGame", "HUD.INFOPOPUP", 0.5f, 1}, Part{"InGame", "HUD.SUBTITLES", 0.5f, 0},
    Part{"InGame", "HUD.WRONGWAY", 0.5f, 0.5f}, Part{"InGame", "HUD.BOSS", 1, 0}, Part{"InGame", "HUD.PICKUPS", 1, 0},
    Part{"InGame", "HUD.TIMER", 1, 0.5f}, Part{"InGame", "HUD.ALLY", 0, 1}, Part{"InGame", "ClearZ_BG2", 0, 1}, Part{"InGame", "ClearZ_BG3", 1, 0},
    Part{"Pause", "Pause", 0.5f, 0.5f},
};

guest::addr text(std::string_view s) {            // names for the game, kept for ever
    static std::map<std::string, guest::addr, std::less<>> kept;
    if (const auto it = kept.find(s); it != kept.end()) return it->second;
    return kept[std::string(s)] = guest::strdup(s);
}
guest::addr find(guest::addr object, std::string_view name) { return object ? guest::thiscall(0x4338d0, object, {text(name)}) : 0; }
float number(guest::addr property) {              // virtual function 11 returns a float in the x87 unit
    static const guest::addr cell = guest::alloc(4), code = [] {
        const guest::addr a = place_code("8b01 ff502c d91d00000000 c3");
        global<uint32_t>(a + 7) = cell;
        return a;
    }();
    guest::thiscall(code, property);
    return global<float>(cell);
}
void set_number(guest::addr property, float value) { guest::thiscall(global<guest::addr>(global<guest::addr>(property) + 0xc), property, {std::bit_cast<uint32_t>(value)}); }

void move_parts(Size from, Size to) {
    const guest::addr manager = global<guest::addr>(at::interface);
    if (!manager) return;
    for (const Part& p : kParts) {
        const guest::addr screen = find(manager, p.screen);
        for (const auto [axis, distance] : {std::pair(".Position.x", p.x * (to.width - from.width)), std::pair(".Position.y", p.y * (to.height - from.height))}) {
            if (distance == 0) continue;
            if (const guest::addr property = find(screen, std::string(p.name) + axis)) set_number(property, number(property) + distance);
        }
    }
}

// 0x61a1a0 runs once when the display of a level is built and moved the parts for 16:9 only.
void place_parts(guest::Call&) { move_parts(kCanvas, g_canvas); }
} // namespace

void interface_update() {
    const int width = global<int32_t>(at::window_width), height = global<int32_t>(at::window_height);
    Cells& c = cells();
    const Rect menu = menu_area(width, height);
    c.menu_width = int32_t(std::lround(menu.width));
    c.menu_height = int32_t(std::lround(menu.height));

    const Size canvas = hud_canvas(width, height, options().hud_scale);
    if (canvas == g_canvas) return;
    const Size old = std::exchange(g_canvas, canvas);
    c.canvas_width = canvas.width;
    c.canvas_height = canvas.height;
    c.canvas_ratio = canvas.width / canvas.height;
    c.centre_shift = (canvas.width - kCanvas.width) / 2;
    c.right_shift = canvas.width - kCanvas.width;
    const bool wide = canvas != kCanvas;
    global<uint32_t>(at::wide_layout) = wide;     // the branches it selects use the numbers above; see plan_interface
    // Centre of the radar: at 4:3 0.83 and 0.79 of the window in Tuning.xml, at 16:9 0.88 in the program, 96 units from the right.
    global<float>(0x61cea4) = wide ? 1 - 96 / canvas.width : 0.88f;
    global<float>(0x61ceba) = wide ? 1 - 81 / canvas.height : 0.82f;
    if (!old.width || !guest::on_guest_thread()) return;
    if (const guest::addr manager = global<guest::addr>(at::interface); manager && global<float>(manager + 0x3e0) == old.width) {
        global<float>(manager + 0x3e0) = canvas.width;
        global<float>(manager + 0x3e4) = canvas.height;
    }
    move_parts(old, canvas);
    log::info(log::Cat::Compat, "the display has {}x{} units for a window of {}x{}", canvas.width, canvas.height, width, height);
}

void plan_interface(Plan& plan) {
    Cells& c = cells();
    // Canvas size: 0x41f6c0 and 0x41f6e0 return it.
    const auto returns = [](uint32_t cell) { return std::format("d905{:02x}{:02x}{:02x}{:02x}c3", cell & 255, cell >> 8 & 255, cell >> 16 & 255, cell >> 24); };
    plan.patch(0x41f6c0, "a1b0cd850085c0", returns(address(c.canvas_width)));
    plan.patch(0x41f6e0, "d905200a8000c3", returns(address(c.canvas_height)));
    plan.instead(0x61a1a0, "51a1b0cd8500", "place interface", &place_parts, 0);
    plan.operand(0x4d7aa8, "d805480a8000", address(c.centre_shift)); // loading screen
    plan.operand(0x4d8ca4, "d805480a8000", address(c.centre_shift)); // subtitles of films
    for (const guest::addr where : {0x61bfff, 0x61c050, 0x61c866, 0x61c890, 0x61cce0, 0x61cd05, 0x61cd2c, 0x61cd53, 0x61cfd7, 0x61d085, 0x61d105, 0x61d1ac})
        plan.operand(where, "d905f00a8000", address(c.canvas_ratio)); // radar: 1.7778
    plan.operand(0x60df30, "8b15b0cd8500", address(c.zero));         // "widescreen" of a new profile, stays as the game writes it
}
} // namespace xmn::game
