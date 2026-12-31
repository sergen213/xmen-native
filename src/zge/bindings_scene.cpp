// Drawing the objects of a scene.
#include "zge/screen_filters.h"
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/bloom.h"
#include "zge/graphic_object.h"
#include "zge/level.h"
#include "zge/material.h"
#include "zge/math.h"
#include "zge/particle.h"
#include "zge/renderer.h"
#include "zge/scene_objects.h"

namespace xmn::zge {
namespace {
using port::At;
using port::function;
using port::method;
using port::registers;
using port::registers_std;
int set_saturation_in(Camera* c, uint32_t shows, uint32_t mode, uint32_t adds, uint32_t unknown, uint32_t only_blurred, uint32_t first, uint32_t second, uint32_t colour, uint32_t passes) {
    return set_saturation(c, shows, mode, adds, unknown, only_blurred, first, second, colour, uint8_t(passes));
}
int blur_with(addr target, uint32_t by_alpha, addr from, uint32_t count, const BlurPoint* points, float x, float y, const device::Rectangle* to, const device::Rectangle* area, uint32_t first_replaces) {
    return blur(target, uint8_t(by_alpha), from, count, points, x, y, to, area, uint8_t(first_replaces));
}
void set_state_of_layer(Material* m, uint32_t layer, uint32_t state, uint32_t value) { set_material_state(m, state, value, uint8_t(layer)); }
void run_bloom_event(BloomEvent* e, Director* d) { e->run(d); }
BloomEvent* destroy_bloom_event(BloomEvent* e, uint32_t with_memory) { return e->destroy(with_memory); }
constexpr port::Binding kObjects[] = {
    function<&draw_ice>(0x470aa0, "zge::draw_ice"),
    function<&draw_iceman>(0x471270, "zge::draw_iceman"),
    function<&draw_shadow_of>(0x471300, "zge::draw_shadow_of"),
    function<&draw_waving_object>(0x471630, "zge::draw_waving_object"),
    function<&draw_mixed_object>(0x471a10, "zge::draw_mixed_object"),
    function<&draw_object>(0x472090, "zge::draw_object"),
    function<&draw_normal_mapped_object>(0x471380, "zge::draw_normal_mapped_object"),
    function<&draw_glow_object>(0x471f00, "zge::draw_glow_object"),
    function<&draw_plain_object>(0x4728a0, "zge::draw_plain_object"),
    function<&prepare_ripple_object>(0x4b9990, "zge::prepare_ripple_object"),
    function<&by_material>(0x472870, "zge::by_material"),
    function<&sort_groups>(0x472ab0, "zge::sort_groups"),
    function<&draw_sorted_kinds>(0x4730b0, "zge::draw_sorted_kinds"),
    function<&draw_sorted_groups>(0x4733c0, "zge::draw_sorted_groups"),
    function<&start_mask>(0x621d30, "zge::start_mask"),
    function<&power_of>(0x410a60, "zge::power_of"),
    registers<&draw_sky, At::None, At::Ecx, At::Stack, At::Stack, At::Stack>(0x410ae0, "zge::draw_sky"),
    function<&use_matrix_of>(0x410e80, "zge::use_matrix_of"),
    registers<&renew_drawable, At::None, At::Eax>(0x4117e0, "zge::renew_drawable"),
    registers<&is_see_through, At::Eax, At::Eax>(0x411840, "zge::is_see_through"),
    registers<&list_jointed, At::None, At::Ebx, At::Stack>(0x411890, "zge::list_jointed"),
    registers<&list_plain, At::None, At::Esi, At::Stack>(0x411a00, "zge::list_plain"),
    registers<&list_object, At::None, At::Eax>(0x411b30, "zge::list_object"),
    function<&put_into_lists>(0x411d40, "zge::put_into_lists"),
    function<&set_opacity>(0x411f40, "zge::set_opacity"),
    function<&add_lights_to_key>(0x475610, "zge::add_lights_to_key"),
    function<&add_material_to_key>(0x475720, "zge::add_material_to_key"),
};
constexpr port::Binding kParticles[] = {
    registers<&turn_with_camera, At::Eax, At::Edi, At::Eax, At::Ebx, At::Esi>(0x40f130, "zge::turn_with_camera"),
    function<&draw_as_meshes>(0x46d6f0, "zge::Emitter.draw_as_meshes"),
    function<&draw_as_squares>(0x46dfe0, "zge::Emitter.draw_as_squares"),
    function<&draw_as_lines>(0x46e9d0, "zge::Emitter.draw_as_lines"),
    function<&draw_by_depth>(0x4707a0, "zge::Emitter.draw_by_depth"),
    registers<&draw_by_kind, At::None, At::Eax>(0x470800, "zge::Emitter.draw_by_kind"),
    function<&draw_one_by_one>(0x46f1d0, "zge::Emitter.draw_one_by_one"),
    registers_std<&colour_at, At::None, At::Edi, At::Esi>(0x4a99c0, "zge::ParticleColours.at"),
    registers<&light_at, At::Eax, At::Stack, At::Edi>(0x441820, "zge::light_at"),
    registers_std<&add_light, At::None, At::Eax, At::Edx, At::Stack, At::Xmm0>(0x4a9ad0, "zge::ParticleColours.add_light"),
};
constexpr port::Binding kPicture[] = {
    registers<&set_section, At::None, At::Eax, At::Ecx>(0x45dd20, "zge::set_section"),
    function<&set_section>(0x45df70, "zge::set_section"),
    function<&set_clears_depth>(0x45df80, "zge::set_clears_depth"),
    function<&end_dormant_effect>(0x45dfa0, "zge::end_dormant_effect"),
    function<&forget_dormant_effect>(0x45e020, "zge::forget_dormant_effect"),
    function<&end_sectors>(0x475ea0, "zge::end_sectors"),
    function<&set_level_color>(0x476c20, "zge::set_level_color"),
    function<&set_level_mode>(0x476c30, "zge::set_level_mode"),
    function<&level_mode>(0x476c40, "zge::level_mode"),
    function<&set_picture_curve>(0x46cfe0, "zge::set_picture_curve"),
    function<&set_saturation_colour>(0x473690, "zge::set_saturation_colour"),
    function<&set_saturation_alpha>(0x4736a0, "zge::set_saturation_alpha"),
    function<&set_saturation_added>(0x4736b0, "zge::set_saturation_added"),
    function<&draw_saturation>(0x4736c0, "zge::draw_saturation"),
    function<&draw_saturation_once>(0x473700, "zge::draw_saturation_once"),
    method<&reset_saturation>(0x4742c0, "zge::reset_saturation"),
    function<&start_screen_effects>(0x4b1be0, "zge::start_screen_effects"),
    function<&start_first_lens_flare>(0x4be930, "zge::start_first_lens_flare"),
    function<&create_bloom>(0x4b1170, "zge::change_bloom"),
    registers<&set_motion_blur, At::None, At::Eax, At::Ebx, At::Edx, At::Xmm0, At::Stack, At::Stack, At::Stack, At::Stack, At::Stack, At::Stack, At::Stack, At::Stack, At::Stack, At::Stack>(0x4b1180, "zge::set_motion_blur"),
    function<&create_motion_blur>(0x4b1290, "zge::create_motion_blur"),
    function<&draw_motion_blur>(0x4add80, "zge::draw_motion_blur"),
    function<&draw_filter>(0x4b04d0, "zge::draw_filter"),
    function<&draw_night_vision>(0x4bcf80, "zge::draw_night_vision"),
    function<&night_vision_lines>(0x4a8320, "zge::night_vision_lines"),
    function<&create_lens_flare>(0x4be320, "zge::create_lens_flare"),
    function<&change_lens_flare>(0x4b2760, "zge::change_lens_flare"),
    function<&remove_lens_flare>(0x4b3190, "zge::remove_lens_flare"),
    function<&draw_lens_flare>(0x4be390, "zge::draw_lens_flare"),
    registers<&probe_flare, At::Eax, At::Esi, At::Stack, At::Stack, At::Stack, At::Stack>(0x4be230, "zge::probe_flare"),
    registers<&draw_flare_test, At::None, At::Eax, At::Ecx, At::Stack, At::Stack>(0x4bdb10, "zge::draw_flare_test"),
    registers<&draw_flare_star, At::None, At::Eax, At::Ecx, At::Stack, At::Stack, At::Stack, At::Stack>(0x4bdc40, "zge::draw_flare_star"),
    registers<&draw_flare_ring, At::None, At::Eax, At::Edx, At::Esi, At::Stack, At::Stack, At::Stack>(0x4bde40, "zge::draw_flare_ring"),
    function<&draw_heat_haze>(0x4ae7f0, "zge::draw_heat_haze"),
    function<&draw_depth_of_field>(0x4af5d0, "zge::draw_depth_of_field"),
    registers<&make_heat_haze_picture, At::None, At::Eax>(0x4ae590, "zge::make_heat_haze_picture"),
    registers<&make_depth_of_field_pictures, At::None, At::Eax>(0x4af310, "zge::make_depth_of_field_pictures"),
    function<&create_heat_haze_shader>(0x4ae6d0, "zge::create_heat_haze_shader"),
    function<&create_depth_of_field_shader>(0x4af4b0, "zge::create_depth_of_field_shader"),
    function<&heat_haze_pattern>(0x4a8280, "zge::heat_haze_pattern"),
    registers<&find_media_file, At::Eax, At::Esi, At::Edi>(0x486290, "zge::find_media_file"),
    registers_std<&load_packed_resources, At::Eax, At::Ebx, At::Eax, At::Stack, At::Stack>(0x4babc0, "zge::load_packed_resources"),
    function<&change_motion_blur>(0x4b1350, "zge::change_motion_blur"),
    function<&remove_motion_blur>(0x4b14b0, "zge::remove_motion_blur"),
    function<&create_depth_of_field>(0x4b1560, "zge::create_depth_of_field"),
    function<&change_depth_of_field>(0x4b1650, "zge::change_depth_of_field"),
    function<&remove_depth_of_field>(0x4b1790, "zge::remove_depth_of_field"),
    function<&create_saturation>(0x4b17e0, "zge::create_saturation"),
    function<&change_saturation>(0x4b18c0, "zge::change_saturation"),
    function<&remove_saturation>(0x4b1990, "zge::remove_saturation"),
    function<&change_filter>(0x4b19a0, "zge::change_filter"),
    function<&create_filter>(0x4b19f0, "zge::create_filter"),
    function<&remove_filter>(0x4b1a50, "zge::remove_filter"),
    function<&create_heat_haze>(0x4b1a60, "zge::create_heat_haze"),
    function<&change_heat_haze>(0x4b1b00, "zge::change_heat_haze"),
    function<&remove_heat_haze>(0x4b1bb0, "zge::remove_heat_haze"),
    registers<&set_saturation_in, At::Eax, At::Eax, At::Edx>(0x474340, "zge::set_saturation"),
    function<&set_bloom_strength>(0x4743c0, "zge::set_bloom_strength"),
    function<&set_bloom_extreme>(0x4743d0, "zge::set_bloom_extreme"),
    function<&set_bloom_light>(0x4743e0, "zge::set_bloom_light"),
    function<&draw_bloom>(0x4744b0, "zge::draw_bloom"),
    registers<&blur_with, At::Eax, At::Ecx, At::Eax>(0x4a8b10, "zge::blur"),
    function<&create_bloom>(0x4743f0, "zge::create_bloom"),
    function<&stop_bloom>(0x474490, "zge::stop_bloom"),
    method<&destroy_bloom_event>(0x474ce0, "zge::BloomEvent.destroy"),
    registers_std<plain<&BloomEvent::construct>, At::Eax, At::Eax, At::Ecx, At::Edx, At::Xmm0>(0x475050, "zge::BloomEvent.construct"),
    function<&read_bloom_event>(0x474d00, "zge::read_bloom_event"),
    method<&run_bloom_event>(0x475110, "zge::BloomEvent.run"),
    method<plain<&BloomFade::step>>(0x474e60, "zge::BloomFade.step"),
    method<&destroy_plain_event>(0x474cc0, "zge::destroy_plain_event"),
    method<&destroy_plain_procedure>(0x475030, "zge::destroy_plain_procedure"),
    function<&remove_bloom>(0x475500, "zge::remove_bloom"),
};
constexpr port::Binding kMaterials[] = {
    function<&start_materials>(0x46c210, "zge::start_materials"),
    function<&set_state_of_layer>(0x46c7a0, "zge::set_state_of_layer"),
    function<pick<Material*(const Material*)>(&copy)>(0x46c8a0, "zge::copy_material"),
    function<&start_box>(0x4759d0, "zge::start_box"),
};
} // namespace
std::vector<std::span<const port::Binding>> scene_bindings() { return {kObjects, kParticles, kPicture, kMaterials}; }
} // namespace xmn::zge
