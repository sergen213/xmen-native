// The in-game display on a canvas with the shape of the window; docs/camera-analysis.md, "In-game display".
#include "core/log.h"
#include "game/internal.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <format>
#include <map>
#include <utility>

namespace xmn::game {
namespace {
Size g_canvas;                                    // in use

// Four names of keys that 0x4a1200 recognises by their position on the pause screens and puts to a place in pixels, given in 640ths
// of the window.
struct Key { float at_x, at_y, x; };
constexpr std::array kKeys{Key{258, 392, 305}, Key{398, 392, 455}, Key{347, 271, 400}, Key{165.25f, 271, 210}};

// How a part moves when the canvas has more units than 600x450: 0 stays left (top), 1 keeps its distance to the right (bottom).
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

// Radar: Blipsize, screenRadius, diskScreenBlipLimit, diskCompassRadius, diskOverlayRadius, diskUnderlayRadius, IndicatorRadius.
std::array g_radar_sizes{Tuning{0x8ddfe8}, Tuning{0x8de090}, Tuning{0x8de0a8}, Tuning{0x8de0c0}, Tuning{0x8de0d8}, Tuning{0x8de0f0}, Tuning{0x8de198}};

Tuning g_radar_flashes{0x8de150};                 // MissileThreat.FlashPerSecond, 3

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
        for (const auto& [axis, distance] : {std::pair(".Position.x", p.x * (to.width - from.width)), std::pair(".Position.y", p.y * (to.height - from.height))}) {
            if (distance == 0) continue;
            if (const guest::addr property = find(screen, std::string(p.name) + axis)) set_number(property, number(property) + distance);
        }
    }
}

void stretch_covers(Size canvas) {
    const guest::addr manager = global<guest::addr>(at::interface);
    if (!manager) return;
    for (const Cover& cover : kCovers) {
        const guest::addr screen = find(manager, cover.screen);
        const auto set = [&](const char* what, float value) { if (const guest::addr p = find(screen, std::string(cover.name) + what)) set_number(p, value); };
        set(".Width", std::max(800.f, canvas.width + 200));
        set(".Height", std::max(600.f, canvas.height + 50));
        if (cover.moves) { set(".Position.x", (kCanvas.width - canvas.width) / 2); set(".Position.y", (kCanvas.height - canvas.height) / 2 - 20); }
    }
}

// 0x61a1a0 runs once when the display of a level is built and moved the parts for 16:9 only.
void place_parts(guest::Call&) {
    move_parts(kCanvas, g_canvas);
    if (g_canvas != kCanvas) stretch_covers(g_canvas);
}
} // namespace

void interface_update() {
    const int width = global<int32_t>(at::window_width), height = global<int32_t>(at::window_height);
    Cells& c = cells();
    const Rect menu = menu_area(width, height);

    // Pause and other screens fill the canvas; only the display during play has a size to choose.
    const uint32_t sub = guest::on_guest_thread() ? sub_state() : 0;
    const double scale = fitting_hud_scale(width, height, options().hud_scale);
    const Size canvas = hud_canvas(width, height, sub == 1 || sub == 3 || sub == 4 ? scale : 1);
    if (guest::on_guest_thread()) {
        for (Tuning& t : g_radar_sizes) t.scale(float(scale));
        g_radar_flashes.scale(options().reduced_flashing ? 1.f / 3 : 1);
    }
    if (canvas == g_canvas) return;
    const Size old = std::exchange(g_canvas, canvas);
    c.canvas_width = canvas.width;
    c.canvas_height = canvas.height;
    c.canvas_ratio = canvas.width / canvas.height;
    c.centre_shift = (canvas.width - kCanvas.width) / 2;
    c.right_shift = canvas.width - kCanvas.width;
    for (size_t i = 0; i < kKeys.size(); ++i) {
        c.key_at_x[i] = kKeys[i].at_x + c.centre_shift;
        c.key_at_y[i / 2] = kKeys[i].at_y + (canvas.height - kCanvas.height) / 2;
        c.key_x[i] = canvas == kCanvas ? kKeys[i].x : (menu.x * 640 + kKeys[i].x * menu.width) / float(std::max(width, 1));
    }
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
    stretch_covers(canvas);
    log::debug(log::Cat::Compat, "the display has {}x{} units for a window of {}x{}", canvas.width, canvas.height, width, height);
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
    plan.operand(0x4a14f2, "0f2e055c0c8000", address(c.key_at_x[0]));
    plan.operand(0x4a14f9, "f30f1005580c8000", address(c.key_at_y[0]));
    plan.operand(0x4a1525, "f30f5905540c8000", address(c.key_x[0]));
    plan.operand(0x4a1541, "0f2e0d500c8000", address(c.key_at_x[1]));
    plan.operand(0x4a161a, "0f2e05500c8000", address(c.key_at_x[1]));
    plan.operand(0x4a162c, "0f2e05580c8000", address(c.key_at_y[0]));
    plan.operand(0x4a156c, "f30f59054c0c8000", address(c.key_x[1]));
    plan.operand(0x4a1649, "f30f59054c0c8000", address(c.key_x[1]));
    plan.operand(0x4a1588, "0f2e05480c8000", address(c.key_at_x[2]));
    plan.operand(0x4a159a, "0f2e05440c8000", address(c.key_at_y[1]));
    plan.operand(0x4a166f, "0f2e05440c8000", address(c.key_at_y[1]));
    plan.operand(0x4a15b7, "f30f5905400c8000", address(c.key_x[2]));
    plan.operand(0x4a165d, "0f2e053c0c8000", address(c.key_at_x[3]));
    plan.operand(0x4a168c, "f30f5905380c8000", address(c.key_x[3]));
    plan.operand(0x60df30, "8b15b0cd8500", address(c.zero));         // "widescreen" of a new profile, stays as the game writes it
}
} // namespace xmn::game
