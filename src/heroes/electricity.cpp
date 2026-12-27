#include "heroes/electricity.h"
#include "heroes/geometry.h"
#include "heroes/original.h"

namespace xmn::heroes {
using namespace original;
namespace {
void forget_bolt(uint8_t* bolt) {                  // with its last sound
    if (const uint32_t sounds = guest::ref<uint32_t>(guest::to_guest(bolt))) play_voice(guest::ptr<Voice>(sounds + 0x1c), guest::to_guest(bolt) + 0x20, 0, 0, 1);
    end_bolt(bolt);
    --*bolt_count;
    zge::operator_delete(bolt);
}
void forget_bolts() {
    for (int32_t i = 0; i < bolts->count; ++i) {
        Ptr<uint8_t>& b = bolts->data.get()[i];
        if (b) forget_bolt(b.get());
        b = {};
    }
    clear_array(&*bolts);
}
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
    struct Place { uint8_t bytes[0x18]; };
    if (*electricity_listener) return;
    const StackObject<Place> nowhere;
    *storm_locator = {make_locator(guest::ptr<const char>(kLocatorText), nowhere.get())};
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
void update_electricity(float seconds) {
    if (!*electricity_listener) start_electricity();
    for (int32_t i = 0; i < bolts->count; ++i) {
        Ptr<uint8_t>* const all = bolts->data.get();
        const StackObject<float> time;
        *time = seconds;
        if (!update_bolt(all[i].get(), time.get())) continue;
        if (all[i]) forget_bolt(all[i].get());
        all[i] = {};
        all[i] = all[--bolts->count];
        i = std::max(i - 1, 0);
    }
}

// ---- all effects ------------------------------------------------------------------------------------------------------------------------
void start_effects_of_game() {
    unknown_5b7e30();
    start_wall_pictures();
}
void start_effects() {
    make_hit_marks();
    start_electricity();
    make_storm_lightning();
    make_electric_arcs();
    unknown_475500();
    unknown_4cb480();
    unknown_4cb4e0();
    start_teleport_particles();
    make_blur();
    unknown_5b5a10();
}
void end_effects() {
    unknown_5b8040();
    end_wall_pictures();
    destroy_hit_marks();
    end_electricity();
    destroy_storm_lightning();
    destroy_electric_arcs();
    forget_beams();
    remove_color_effects();
    unknown_475500();
    unknown_4cb470();
    unknown_4cb4d0();
    end_teleport_particles();
    remove_picture_fades();
    unknown_5b5300();
    destroy_blur();
    unknown_5b5a10();
}
void update_effects(float seconds) {
    constexpr uint32_t kInRow = 5;
    unknown_5b7fa0(seconds);
    update_wall_pictures(seconds);
    update_electricity(seconds);
    if (StormLightning* const l = storm_lightning->get()) l->update(seconds);
    if (*electric_arc_count) {
        uint8_t* const view = screen_effects->get();
        const StackObject<Vector> eye;
        if (const Vector* const v = port::virtual_call<const Vector*>(view, 13)) geometry::put(eye.get(), *v);
        const void* const camera = guest::ptr<void>(skeleton(port::virtual_call<uint32_t>(view, 6)));
        // Five arcs lie in one row: when one is too far away, all others behind it in the row are.
        for (uint32_t i = 0; i < *electric_arc_count;) i += (*electric_arcs)[i]->update(seconds, eye.get(), camera) ? 1 : kInRow - i % kInRow;
    }
    update_beams(seconds);
    update_picture_fades(seconds);
    update_color_effects(float(seconds_of_step()));
    unknown_4cb550(seconds);
    unknown_4cb780(seconds);
    update_teleport_particles(seconds);
    unknown_5b5370(seconds);
    update_blur(float(seconds_of_step()));
}
} // namespace xmn::heroes
