#include "heroes/electricity.h"
#include "heroes/geometry.h"
#include "heroes/original.h"
#include "zge/shapes.h"

namespace xmn::heroes {
using namespace original;
namespace {
// The original keeps a list of bolts, moves and draws them every step, and empties it here. Nothing ever adds one (0x82d924 is used by these
// functions alone), so there is only the list's memory to give back, and it never has any.
void forget_bolts() { clear_array(&*bolts); }
void drop(Ptr<float>* curve) {
    if (!*curve) return;
    zge::operator_delete(curve->get());
    *curve = {};
}
void take_curve(Ptr<float>* to) {
    constexpr uint32_t kBytes = kCurveSteps * 4;
    *to = keep(static_cast<float*>(zge::operator_new(kBytes)));
    std::memcpy(to->get(), (*noise)->values(), kBytes);
}
}
void start_electricity() {
    constexpr uint32_t kLine = 0x24b, kWhen = 0xbf, kKnots = 1, kOctaves = 5;
    if (*electricity_listener) return;
    *storm_locator = {make_locator(guest::ptr<const char>(kLocatorText))};
    *electricity_listener = add_level_listener(1, kElectricityAgain, nullptr, kWhen, kElectricitySource, kLine);
    forget_bolts();
    auto* const made = static_cast<Noise*>(zge::operator_new(sizeof(Noise)));
    *noise = keep(made ? made->create() : nullptr);
    for (uint32_t i = 0; i < kCurves; ++i) {
        (*noise)->set(0, 1, kOctaves, kCurveSteps, kKnots, 0.25f, 1);
        drop(&(*rough_curves)[i]);
        (*noise)->add_octaves();
        take_curve(&(*rough_curves)[i]);
        (*noise)->smooth();
        drop(&(*smooth_curves)[i]);
        take_curve(&(*smooth_curves)[i]);
    }
}
void end_electricity() {
    remove_level_listener(*electricity_listener);
    *electricity_listener = 0;
    destroy_locator(storm_locator->get());
    *storm_locator = {};
    forget_bolts();
    for (uint32_t i = 0; i < kCurves; ++i) {
        drop(&(*rough_curves)[i]);
        drop(&(*smooth_curves)[i]);
    }
    if (Noise* const n = noise->get()) {
        n->destroy();
        zge::operator_delete(n);
        *noise = {};
    }
}
void update_electricity(float) {
    if (!*electricity_listener) start_electricity();
}

// ---- all effects ------------------------------------------------------------------------------------------------------------------------
void start_effects_of_game() {
    start_tracers();
    start_wall_pictures();
}
void start_effects() {
    make_hit_marks();
    start_electricity();
    make_storm_lightning();
    make_electric_arcs();
    end_second_screen_effect();
    reset_view_angle();
    reset_view_fade();
    make_hero_fade();
    make_blur();
    clear_unknown_5b5a10();
}
uint32_t draw_electricity() { return 1; }         // the bolts of the list that stays empty
void end_effects() {
    end_tracers();
    end_wall_pictures();
    destroy_hit_marks();
    end_electricity();
    destroy_storm_lightning();
    destroy_electric_arcs();
    forget_fury_pictures();
    remove_color_effects();
    end_second_screen_effect();
    stop_view_angle();
    stop_view_fade();
    destroy_hero_fade();
    remove_picture_fades();
    remove_samurai_teleports();
    destroy_blur();
    clear_unknown_5b5a10();
}
void update_effects(float seconds) {
    constexpr uint32_t kInRow = 5;
    update_tracers(seconds);
    update_wall_pictures(seconds);
    update_electricity(seconds);
    if (StormLightning* const l = storm_lightning->get()) l->update(seconds);
    if (*electric_arc_count) {
        GameCamera* const view = the_camera();
        const StackObject<Vector> eye;
        if (const Vector* const v = view->position()) geometry::put(eye.get(), *v);
        const void* const camera = guest::ptr<void>(skeleton(port::virtual_call<uint32_t>(view, 6)));
        // Five arcs lie in one row: when one is too far away, all others behind it in the row are.
        for (uint32_t i = 0; i < *electric_arc_count;) i += (*electric_arcs)[i]->update(seconds, eye.get(), camera) ? 1 : kInRow - i % kInRow;
    }
    update_fury_pictures(seconds);
    update_picture_fades(seconds);
    update_color_effects(float(seconds_of_step()));
    update_view_angle(seconds);
    update_view_fade(seconds);
    update_hero_fade(seconds);
    update_samurai_teleports(seconds);
    update_blur(float(seconds_of_step()));
}
} // namespace xmn::heroes
