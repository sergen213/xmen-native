#include "zge/screen_filters.h"
#include "zge/bloom.h"
#include "zge/camera.h"
#include "zge/emitter.h"
#include "zge/memory.h"
#include "zge/original.h"
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr addr kFromBehind = 0x4aa9a10, kByDistanceFlags = 0x4aa9a08, kFilterSettings = 0x49c5374, kRenderSwitches = 0x49c537a;
constexpr uint8_t kFiltered = 0x20;                      // of kRenderSwitches
constexpr float kOfByte = 1.0f / 255;

Camera* camera_or_world(Camera* c) { return c ? c : camera_with_pictures(); }
MotionBlur& motion_blur_of(Camera* c) { return *static_cast<MotionBlur*>(c->section_motion_blur.get()); }
DepthOfField& depth_of_field_of(Camera* c) { return *static_cast<DepthOfField*>(c->section_depth_of_field.get()); }
HeatHaze& heat_haze_of(Camera* c) { return *static_cast<HeatHaze*>(c->section_heat_haze.get()); }
void reset(Camera* c) {
    MotionBlur& b = motion_blur_of(c);
    const uint32_t changed = b.used ? 1u : b.changed;
    b = {};
    b.changed = changed;
}
void apply(Camera* c, const MotionBlurSettings* s) {
    set_motion_blur(c, s->strength, s->second_strength, s->numbers[2], s->mode, s->colour, s->numbers[0], s->numbers[1], s->numbers[3],
                    s->second_colour, s->second_numbers[0], s->second_numbers[1], s->second_numbers[2], s->second_numbers[3]);
}
void reset_depth_of_field(Camera* c) {
    DepthOfField& d = depth_of_field_of(c);
    d.used = 0;
    d.focus[0] = d.focus[1] = 0;
    d.near_blur = 0;
    d.far_blur = 1.0f;
}
void apply(Camera* c, const DepthOfFieldSettings* s) {
    DepthOfField& d = depth_of_field_of(c);
    d.used = s->shown != 0;
    d.focus[0] = s->focus[0];
    d.focus[1] = s->focus[1];
    d.near_blur = float(s->near_blur) * kOfByte;
    d.far_blur = float(s->far_blur) * kOfByte;
    if (s->shown) original::make_depth_of_field_pictures(c);
}
void apply(Camera* c, const SaturationSettings* s) {
    set_saturation(c, s->colour >> 24 != 0, s->mode, s->adds == 2, s->unknown == 2, s->only_blurred > 1.0f, s->first, s->second, s->colour, s->passes);
}
void apply(Camera* c, const HeatHazeSettings* s) {
    HeatHaze& h = heat_haze_of(c);
    h.used = 1;
    h.strength = s->strength;
    original::make_heat_haze_picture(c);
}
FilterSettings& filter_settings() {
    addr& at = ref<addr>(kFilterSettings);
    if (!at) at = guest::to_guest(engine_heap().allocate(16, sizeof(FilterSettings)));
    return *ptr<FilterSettings>(at);
}
void register_kind(const char* name, addr create, addr remove, addr change) { register_effect_kind(name, false, false, {create, 0, 0, remove, change}); }
} // namespace

void start_screen_effects() {
    ref<uint32_t>(kByDistanceFlags) = 0;
    ref<uint32_t>(kByDistanceFlags + 4) = 0;
    ref<uint32_t>(kFromBehind) = 0;
    ref<uint32_t>(kByDistanceFlags) = 1;
    ref<uint32_t>(kByDistanceFlags + 4) = 1;
    ref<uint32_t>(kFromBehind) = guest::to_guest(create_depth_table(16, 64.0f));
    register_kind("FSMotionBlur", 0x4b1290, 0x4b14b0, 0x4b1350);
    register_kind("DepthOfField", 0x4b1560, 0x4b1790, 0x4b1650);
    register_kind("Saturation", 0x4b17e0, 0x4b1990, 0x4b18c0);
    register_kind("Bloom", 0x4743f0, 0x474490, 0x4b1170);
    register_kind("FSFilter", 0x4b19f0, 0x4b1a50, 0x4b19a0);
    register_kind("FSHeatHaze", 0x4b1a60, 0x4b1bb0, 0x4b1b00);
    start_first_lens_flare();
}
void start_first_lens_flare() { register_effect_kind("LensFlare", false, true, {0x4be320, 0, 0x4be390, 0x4b3190, 0x4b2760}); }

void set_motion_blur(Camera* c, uint8_t strength, uint8_t second_strength, float number_2, uint8_t mode, uint32_t colour, float number_0, float number_1,
                     float number_3, uint32_t second_colour, float second_0, float second_1, float second_2, float second_3) {
    MotionBlur& b = motion_blur_of(c);
    if (uint32_t(strength != 0) != b.used) b.changed = 1;
    b.used = strength != 0;
    b.colour = (colour & 0xffffff) | uint32_t(strength) << 24;
    b.numbers[2] = number_2;
    b.numbers[3] = number_3;
    b.numbers[0] = number_0;
    b.numbers[1] = number_1;
    b.mode = mode;
    b.second_used = second_strength != 0;
    b.second_colour = (second_colour & 0xffffff) | uint32_t(second_strength) << 24;
    b.second_numbers[2] = second_2;
    b.second_numbers[3] = second_3;
    b.second_numbers[0] = second_0;
    b.second_numbers[1] = second_1;
}
int create_motion_blur(RunningEffect* e, const MotionBlurSettings* s) {
    Camera* const c = camera_or_world(s->camera.get());
    e->camera = ptr_to(c);
    apply(c, s);
    return 1;
}
void change_motion_blur(RunningEffect* e, const MotionBlurSettings* s) {
    Camera* const c = camera_or_world(s->camera.get());
    if (e->camera.get() != c) {
        reset(e->camera.get());
        e->camera = ptr_to(c);
    }
    apply(c, s);
}
void remove_motion_blur(RunningEffect* e) { reset(e->camera.get()); }

int create_depth_of_field(RunningEffect* e, const DepthOfFieldSettings* s) {
    Camera* const c = camera_or_world(s->camera.get());
    e->camera = ptr_to(c);
    apply(c, s);
    return 1;
}
void change_depth_of_field(RunningEffect* e, const DepthOfFieldSettings* s) {
    Camera* const c = camera_or_world(s->camera.get());
    reset_depth_of_field(e->camera.get());
    e->camera = ptr_to(c);
    apply(c, s);
}
void remove_depth_of_field(RunningEffect* e) { reset_depth_of_field(e->camera.get()); }

int create_saturation(RunningEffect* e, const SaturationSettings* s) {
    Camera* const c = camera_or_world(s->camera.get());
    e->camera = ptr_to(c);
    apply(c, s);
    return 1;
}
void change_saturation(RunningEffect* e, const SaturationSettings* s) {
    Camera* const c = camera_or_world(s->camera.get());
    reset_saturation(e->camera.get());
    e->camera = ptr_to(c);
    apply(c, s);
}
void remove_saturation(RunningEffect* e) { reset_saturation(e->camera.get()); }

int create_filter(RunningEffect*, const FilterSettings* s) {
    ref<uint8_t>(kRenderSwitches) |= kFiltered;
    filter_settings() = *s;
    return 1;
}
void change_filter(RunningEffect*, const FilterSettings* s) { filter_settings() = *s; }
void remove_filter(RunningEffect*) { ref<uint8_t>(kRenderSwitches) &= uint8_t(~kFiltered); }

int create_heat_haze(RunningEffect* e, const HeatHazeSettings* s) {
    Camera* const c = camera_or_world(s->camera.get());
    e->camera = ptr_to(c);
    apply(c, s);
    return 1;
}
void change_heat_haze(RunningEffect* e, const HeatHazeSettings* s) {
    Camera* const c = camera_or_world(s->camera.get());
    HeatHaze& old = heat_haze_of(e->camera.get());
    old.used = 0;
    old.strength = 0;
    e->camera = ptr_to(c);
    apply(c, s);
}
void remove_heat_haze(RunningEffect* e) {
    HeatHaze& h = heat_haze_of(e->camera.get());
    h.used = 0;
    h.strength = 0;
}
} // namespace xmn::zge
