// The in-game display on a canvas with the shape of the window; docs/camera-analysis.md, "In-game display".
#include "core/log.h"
#include "game/internal.h"
#include "menus/displays.h"
#include "world/loading_screen.h"
#include <array>
#include <utility>

namespace xmn::game {
namespace {
Size g_canvas;                                    // in use

// Radar: Blipsize, screenRadius, diskScreenBlipLimit, diskCompassRadius, diskOverlayRadius, diskUnderlayRadius, IndicatorRadius.
std::array g_radar_sizes{Tuning{0x8ddfe8}, Tuning{0x8de090}, Tuning{0x8de0a8}, Tuning{0x8de0c0}, Tuning{0x8de0d8}, Tuning{0x8de0f0}, Tuning{0x8de198}};

Tuning g_radar_flashes{0x8de150};                 // MissileThreat.FlashPerSecond, 3
} // namespace

void interface_update() {
    const int width = global<int32_t>(at::window_width), height = global<int32_t>(at::window_height);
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
    cells().centre_shift = (canvas.width - kCanvas.width) / 2;
    const bool wide = canvas != kCanvas;
    global<uint32_t>(at::wide_layout) = wide;     // the branches it selects use the numbers above; see plan_interface
    menus::options().canvas = {canvas.width, canvas.height};
    world::loading_options().shift = cells().centre_shift;
    menus::options().screens = {0, 1};
    if (wide && width > 0) menus::options().screens = {float(menu.x) / float(width), float(menu.width) / float(width)};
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
    plan.operand(0x4d8ca4, "d805480a8000", address(c.centre_shift)); // subtitles of films
    plan.operand(0x60df30, "8b15b0cd8500", address(c.zero));         // "widescreen" of a new profile, stays as the game writes it
}
} // namespace xmn::game
