// How materials are drawn. The names of the classes are those of the original, without "XBoxMaterial_"; a function that several have bears the first one.
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/material_file.h"
#include "zge/renderer.h"
#include "zge/xbox_material_kinds.h"

namespace xmn::zge {
namespace {
using port::At;
using port::function;
using port::method;
using port::registers;
using port::registers_std;
using Writer = ShaderWriter;
struct Part { uint32_t pass; uint32_t layers; Ptr<Material> material; }; // of a MaterialKind, from its pass on
void end_text() { Writer{}.end_with_distance(); }
template<addr Text> const char* class_name(MaterialKind*) { return guest::ptr<const char>(Text); } // without "XBoxMaterial_"; nothing was found that asks

constexpr port::Binding kUse[] = {
    registers_std<&set_up, At::Eax, At::Ecx, At::Eax, At::Edi>(0x48be70, "zge::set_up_material"),
    function<&use_and_draw>(0x48bed0, "zge::use_and_draw"),
    registers<&copy_matrices, At::Eax, At::Edi, At::Esi>(0x48bf80, "zge::copy_matrices"),
    registers<&set_texture_use, At::None, At::Ecx, At::Eax>(0x48c0f0, "zge::set_texture_use"),
    registers<pick<void(Material*)>(&reset), At::None, At::Eax>(0x48c170, "zge::reset_material"),
    function<&draw_with>(0x48c240, "zge::draw_with"),
    registers<&use_material, At::Eax, At::Eax>(0x48c420, "zge::use_material"),
    function<&forget_material>(0x48c700, "zge::forget_material"),
    function<&parts_of>(0x48c780, "zge::parts_of"),
    function<&type_of>(0x48c8a0, "zge::type_of"),
    registers<&choose_kind, At::None, At::Eax>(0x4b9400, "zge::choose_kind"),
    registers<+[](Texture* t, uint8_t n, const Material* m) { bind_texture(t, n, m); }, At::None, At::Eax>(0x480650, "zge::bind_texture"),
    registers<+[](uint32_t n, addr picture) { bind_target(uint8_t(n), picture); }, At::None, At::Eax, At::Edi>(0x4808c0, "zge::bind_target"),
    registers<+[](const Part* p) { set_alpha_test(p->material.get()); }, At::None, At::Eax>(0x4bb710, "zge::set_alpha_test"),
    registers<+[](const Part* p) { set_depth(p->material.get()); }, At::None, At::Eax>(0x4bb800, "zge::set_depth"),
};
constexpr port::Binding kText[] = {
    registers<plain<&Writer::start>, At::None, At::Ecx, At::Edx, At::Esi>(0x4bacc0, "zge::ShaderWriter.start"),
    registers<plain<&Writer::add_place>, At::None, At::Ebx>(0x4bad30, "zge::ShaderWriter.add_place"),
    registers<plain<&Writer::add_colour>, At::None, At::Eax>(0x4bae30, "zge::ShaderWriter.add_colour"),
    registers_std<plain<&Writer::add_lights>, At::None, At::Eax, At::Ebx>(0x4baed0, "zge::ShaderWriter.add_lights"),
    registers<plain<&Writer::add_texture>, At::None, At::Eax>(0x4bb000, "zge::ShaderWriter.add_texture"),
    function<&end_text>(0x4bb0f0, "zge::ShaderWriter.end_with_distance"),
    registers<plain<&Writer::add_two_textures>, At::None, At::Eax>(0x4bb170, "zge::ShaderWriter.add_two_textures"),
    registers<plain<&Writer::add_reflection>, At::None, At::Eax>(0x4bb210, "zge::ShaderWriter.add_reflection"),
    registers<plain<&Writer::add_ripple_normal>, At::None, At::Eax>(0x4bb2a0, "zge::ShaderWriter.add_ripple_normal"),
    registers<plain<&Writer::add_ripple_place>, At::None, At::Eax>(0x4bb300, "zge::ShaderWriter.add_ripple_place"),
    port::function_std<plain<&Writer::add_waves>>(0x4bb3c0, "zge::ShaderWriter.add_waves"),
};
constexpr port::Binding kKinds[] = {
    method<&kind::set_alpha>(0x48c8f0, "zge::Alpha.set"),
    method<&kind::write_alpha_atten>(0x48d5a0, "zge::AlphaAtten.write"),
    method<&kind::set_alpha_atten>(0x48d6d0, "zge::AlphaAtten.set"),
    method<&kind::set_alpha_cull>(0x48d720, "zge::AlphaCull.set"),
    method<&kind::choose_alpha_cull>(0x48d740, "zge::AlphaCull.choose_pixels"),
    method<&kind::begin_particles>(0x48d7c0, "zge::Particle.begin"),
    method<&kind::set_particle>(0x48d890, "zge::Particle.set"),
    method<&kind::end_particles>(0x48e000, "zge::Particle.end"),
    method<&kind::draw_particle>(0x48e070, "zge::Particle.draw"),
    method<&kind::begin>(0x4b39a0, "zge::Overlay.begin"),
    method<&kind::set_standard>(0x4b3ab0, "zge::Standard.set"),
    method<&kind::end>(0x4b4430, "zge::Overlay.end"),
    method<&kind::write_shader>(0x4b4460, "zge::Overlay.write"),
    method<&kind::write_screen_shader>(0x4b45c0, "zge::Overlay.write_screen"),
    method<&kind::write_depth_shader>(0x4b46f0, "zge::Overlay.write_depth"),
    method<&kind::draw>(0x4b48e0, "zge::Overlay.draw"),
    method<&kind::choose_no_pixels>(0x4b4970, "zge::Particle.choose_pixels"),
    method<&kind::type_10>(0x4b49b0, "zge::StencilMask.type"),
    method<&kind::two_layers>(0x4c2120, "zge::NormalMap.layers"),
    method<&kind::three_layers>(0x4c2130, "zge::NormalMapDual.layers"),
    method<&kind::begin_two_layers>(0x4c3e90, "zge::MaterialAlpha.begin"),
    method<&kind::set_material_alpha>(0x4c3fc0, "zge::MaterialAlpha.set"),
    method<&kind::write_material_alpha>(0x4c4050, "zge::MaterialAlpha.write"),
    method<&kind::choose_decal>(0x4c41b0, "zge::Decal.choose_pixels"),
    method<&kind::draw_material_alpha>(0x4c4290, "zge::MaterialAlpha.draw"),
    method<+[](MaterialKind* k) { kind::begin_two_layers(k); }>(0x4c4840, "zge::Wave.begin"),
    method<&kind::end_two_layers>(0x4c4850, "zge::MaterialAlpha.end"),
    method<&kind::write_chrome>(0x4c48e0, "zge::Chrome.write"),
    method<&kind::choose_chrome>(0x4c4a40, "zge::Wave.choose_pixels"),
    method<&kind::choose_iced>(0x4c4c10, "zge::Iced.choose_pixels"),
    method<&kind::set_iced>(0x4c4ca0, "zge::Iced.set"),
    method<&kind::wave_features>(0x4c66b0, "zge::Wave.features"),
    method<&kind::write_wave>(0x4c6750, "zge::Wave.write"),
    method<&kind::set_wave>(0x4c6870, "zge::Wave.set"),
    method<&kind::end_distortion>(0x4c75d0, "zge::MeshDistortion.end"),
    method<&kind::begin_distortion>(0x4c7780, "zge::MeshDistortion.begin"),
    method<&kind::set_ripple>(0x4c7820, "zge::RippleMeshDistortion.set"),
    method<&kind::write_ripple>(0x4c83f0, "zge::RippleMeshDistortion.write"),
    method<&kind::begin_high_range>(0x4c1fa0, "zge::HDR.begin"),
    method<&kind::set_high_range>(0x4c20c0, "zge::HDR.set"),
    method<&kind::end_high_range>(0x4c2090, "zge::HDR.end"),
    method<&kind::begin_ice_man>(0x4c4cd0, "zge::IceMan.begin"),
    method<&kind::set_ice_man>(0x4c4e50, "zge::IceMan.set"),
    method<&kind::draw_ice_man>(0x4c5ae0, "zge::IceMan.draw"),
    method<&kind::write_ice_man>(0x4c5660, "zge::IceMan.write"),
    method<&class_name<0x7fbf00>>(0x48c8e0, "zge::Alpha.name"),
    method<&class_name<0x7fbef4>>(0x48d590, "zge::AlphaAtten.name"),
    method<&class_name<0x7fbee8>>(0x48d710, "zge::AlphaCull.name"),
    method<&class_name<0x7fbed8>>(0x48d7b0, "zge::Particle.name"),
    method<&class_name<0x7fe434>>(0x4b3990, "zge::Standard.name"),
    method<&class_name<0x800418>>(0x4c1f80, "zge::HDR.name"),
    method<&class_name<0x800640>>(0x4c3e80, "zge::Decal.name"),
    method<&class_name<0x8007c4>>(0x4c4830, "zge::Chrome.name"),
    method<&class_name<0x800598>>(0x4c4c00, "zge::Iced.name"),
    method<&class_name<0x8007bc>>(0x4c4cc0, "zge::IceMan.name"),
    method<&class_name<0x8007ac>>(0x4c6740, "zge::Wave.name"),
    method<&class_name<0x8008f0>>(0x4c7770, "zge::RippleMeshDistortion.name"),
};
constexpr port::Binding kLife[] = {
    function<&read_material_chunks>(0x46bf60, "zge::read_material_chunks"),
    function<&read_texture_layer>(0x46bfc0, "zge::read_texture_layer"),
    function<&read_material_chunk>(0x46c0a0, "zge::read_material_chunk"),
    function<&end_materials>(0x46c2f0, "zge::end_materials"),
    function<&create_material>(0x46c330, "zge::create_material"),
    function<pick<int(Material*)>(&release)>(0x46c410, "zge::release_material"),
    function<&delete_material>(0x46c450, "zge::delete_material"),
    function<&add_texture>(0x46c720, "zge::add_texture"),
    function<&find_material_with>(0x46c7c0, "zge::find_material_with"),
    function<pick<Material*(uint32_t, uint32_t)>(&find_material)>(0x46c830, "zge::find_material"),
    function<&material_count>(0x46cbf0, "zge::material_count"),
    function<pick<Material*(const MaterialSet*, uint32_t)>(&find_material)>(0x46cc00, "zge::find_material_of_set"),
    registers<&set_material_state, At::None, At::Ecx, At::Edx, At::Eax>(0x46ce30, "zge::set_material_state"),
    function<&set_material_opacity>(0x46cd70, "zge::set_material_opacity"),
    function<&material_opacity>(0x46ce00, "zge::material_opacity"),
    function<&read_material_rows>(0x46c150, "zge::read_material_rows"),
    function<&send_brightness>(0x46d010, "zge::send_brightness"),
    function<&set_flat_states>(0x46d150, "zge::set_flat_states"),
    function<&set_added_particles>(0x46d6c0, "zge::set_added_particles"),
    function<&set_merged_particles>(0x46d6d0, "zge::set_merged_particles"),
    function<&set_subtracted_particles>(0x46d6e0, "zge::set_subtracted_particles"),
};
constexpr port::Binding kFile[] = {
    registers<&texture_of_level, At::Eax, At::Edi>(0x443410, "zge::texture_of_level"),
    registers<+[](const uint8_t* file, Material* m) { read_material(m, file); }, At::None, At::Eax, At::Edi>(0x4b96e0, "zge::read_material"),
    registers<&read_common, At::Eax, At::Eax, At::Esi>(0x4c92c0, "zge::read_common_material"),
    registers<&read_second_layer, At::Eax, At::Esi>(0x4c9a40, "zge::read_second_layer"),
    registers<&read_moving, At::Eax, At::Eax, At::Edx>(0x4c9bd0, "zge::read_moving_material"),
    registers<&read_pictures, At::Eax, At::Eax>(0x4c9c90, "zge::read_picture_material"),
    registers<&read_particle, At::Eax, At::Esi, At::Ecx>(0x4c9e10, "zge::read_particle_material"),
    registers<&read_look_bits, At::Eax, At::Edx, At::Eax>(0x4c99d0, "zge::read_look_bits"),
    registers<&read_moving_palette, At::Eax, At::Esi>(0x4c96a0, "zge::read_moving_palette"),
    registers<&read_added_picture, At::Eax, At::Stack, At::Ebx>(0x4c94c0, "zge::read_added_picture"),
    registers<&read_plain_wave, At::Eax, At::Ecx, At::Eax>(0x4ca5b0, "zge::read_plain_wave"),
    registers<&read_coloured_wave, At::Eax, At::Stack, At::Eax>(0x4ca720, "zge::read_coloured_wave"),
    registers<&read_still_picture, At::Eax, At::Stack, At::Eax>(0x4c9570, "zge::read_still_picture"),
    registers<&read_one_wave, At::Eax, At::Ebx>(0x4ca0a0, "zge::read_one_wave"),
    registers<&read_chrome, At::Eax, At::Ebx, At::Esi>(0x4c9f00, "zge::read_chrome_material"),
    registers<&read_iced, At::Eax, At::Ebx, At::Esi>(0x4c9fd0, "zge::read_iced_material"),
    registers<&read_waves, At::Eax, At::Ebx>(0x4ca200, "zge::read_wave_material"),
    registers<&read_merged, At::Eax, At::Ebx, At::Esi>(0x4ca490, "zge::read_merged_material"),
    registers<+[](Material* m, const MaterialRecord* r) { return read_ripple(r, m); }, At::Eax, At::Eax>(0x4ca610, "zge::read_ripple_material"),
    registers<+[](Material* m, const MaterialRecord* r) { return read_two_layers(r, m); }, At::Eax, At::Esi>(0x4ca7e0, "zge::read_two_layer_material"),
    registers<+[](Material* m, const DecalRecord* r) { return read_decal(r, m); }, At::Eax, At::Esi>(0x4ca8b0, "zge::read_decal_material"),
};
} // namespace
std::vector<std::span<const port::Binding>> xbox_material_bindings() { return {kUse, kText, kKinds, kLife, kFile}; }
} // namespace xmn::zge
