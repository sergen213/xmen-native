// The in-game display on a canvas with the shape of the window; docs/camera-analysis.md, "In-game display".
#include "core/log.h"
#include "game/internal.h"
#include "menus/displays.h"
#include "world/loading_screen.h"
#include <algorithm>
#include <array>
#include <format>
#include <utility>

namespace xmn::game {
namespace {
Size g_canvas;                                    // in use

// Four names of keys that 0x4a1200 recognises by their position on the pause screens and puts to a place in pixels, given in 640ths
// of the window.
struct Key { float at_x, at_y, x; };
constexpr std::array kKeys{Key{258, 392, 305}, Key{398, 392, 455}, Key{347, 271, 400}, Key{165.25f, 271, 210}};

// Radar: Blipsize, screenRadius, diskScreenBlipLimit, diskCompassRadius, diskOverlayRadius, diskUnderlayRadius, IndicatorRadius.
std::array g_radar_sizes{Tuning{0x8ddfe8}, Tuning{0x8de090}, Tuning{0x8de0a8}, Tuning{0x8de0c0}, Tuning{0x8de0d8}, Tuning{0x8de0f0}, Tuning{0x8de198}};

Tuning g_radar_flashes{0x8de150};                 // MissileThreat.FlashPerSecond, 3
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
    menus::options().subtitles = options().subtitles == Subtitles::Game ? menus::Subtitles::AsInProfile : options().subtitles == Subtitles::On ? menus::Subtitles::On : menus::Subtitles::Off;
    if (canvas == g_canvas) return;
    const Size old = std::exchange(g_canvas, canvas);
    c.canvas_width = canvas.width;
    c.canvas_height = canvas.height;
    c.centre_shift = (canvas.width - kCanvas.width) / 2;
    for (size_t i = 0; i < kKeys.size(); ++i) {
        c.key_at_x[i] = kKeys[i].at_x + c.centre_shift;
        c.key_at_y[i / 2] = kKeys[i].at_y + (canvas.height - kCanvas.height) / 2;
        c.key_x[i] = canvas == kCanvas ? kKeys[i].x : (menu.x * 640 + kKeys[i].x * menu.width) / float(std::max(width, 1));
    }
    const bool wide = canvas != kCanvas;
    global<uint32_t>(at::wide_layout) = wide;     // the branches it selects use the numbers above; see plan_interface
    menus::options().canvas = {canvas.width, canvas.height};
    world::loading_options().shift = c.centre_shift;
    if (!old.width || !guest::on_guest_thread()) return;
    if (const guest::addr manager = global<guest::addr>(at::interface); manager && global<float>(manager + 0x3e0) == old.width) {
        global<float>(manager + 0x3e0) = canvas.width;
        global<float>(manager + 0x3e4) = canvas.height;
    }
    if (!menus::application()) return;
    menus::move_parts({old.width, old.height}, menus::options().canvas);
    menus::stretch_covers();
    log::debug(log::Cat::Compat, "the display has {}x{} units for a window of {}x{}", canvas.width, canvas.height, width, height);
}

void plan_interface(Plan& plan) {
    Cells& c = cells();
    // Canvas size: 0x41f6c0 and 0x41f6e0 return it.
    const auto returns = [](uint32_t cell) { return std::format("d905{:02x}{:02x}{:02x}{:02x}c3", cell & 255, cell >> 8 & 255, cell >> 16 & 255, cell >> 24); };
    plan.patch(0x41f6c0, "a1b0cd850085c0", returns(address(c.canvas_width)));
    plan.patch(0x41f6e0, "d905200a8000c3", returns(address(c.canvas_height)));
    plan.operand(0x4d8ca4, "d805480a8000", address(c.centre_shift)); // subtitles of films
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
