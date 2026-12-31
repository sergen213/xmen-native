// Matrices, lights and constants of the shaders, and the store of shaders.
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/shader_store.h"

namespace xmn::zge {
namespace {
using port::At;
using port::function;
using port::function_std;
using port::method;
using port::registers;
using port::registers_std;
using State = ShaderState;
int create_simple(State* s) { return create_simple_shaders(s); }
uint32_t is_stored(State* s, uint32_t kind, uint32_t vertices, uint32_t send) { return uint32_t(s->use_shader(kind, vertices, send)); }

// The maps, by the size of the node: 0x28 for vertex shaders, 0x18 for pixel shaders.
using Shaders = decltype(State::shaders);
using PixelShaders = decltype(State::pixel_shaders);
template <class Map> Map* insert_near(Map* m, const typename Map::Item* item, typename Map::Node** to, typename Map::Node* before) { *reinterpret_cast<addr*>(to) = guest::to_guest(m->insert_near(before, item)); return reinterpret_cast<Map*>(to); }
template <class Map> void* insert_at(Map* m, typename Map::Node* parent, addr* to, uint32_t left, const typename Map::Item* item) { *to = guest::to_guest(m->insert_at(parent, uint8_t(left) != 0, item)); return to; }
template <class Map> void rotate_left(typename Map::Node* down, Map* m) { m->rotate_left(down); }
template <class Map> void rotate_right(typename Map::Node* down, Map* m) { m->rotate_right(down); }
template <class Map> void release_nodes(typename Map::Node* n) { Map::release(n); }
template <class Map> void* find(const Map* m, addr* to, const uint32_t* key) { *to = guest::to_guest(m->find(key)); return to; }

constexpr port::Binding kShaders[] = {
    registers<&create_vertex_formats, At::None>(0x486700, "zge::create_vertex_formats"),
    registers<plain<&State::create>, At::Eax, At::Esi>(0x486750, "zge::ShaderState.create"),
    registers<&end_shaders, At::None, At::Edi>(0x486960, "zge::end_shaders"),
    function_std<&create_simple>(0x486a00, "zge::create_simple_shaders"),
    registers<pick<void(const ShaderPiece*)>(&append), At::None, At::Eax>(0x486ac0, "zge::append_piece"),
    function_std<&store_shader>(0x486ba0, "zge::store_shader"),
    function_std<&release_shaders>(0x487050, "zge::release_shaders"),
    registers_std<&is_stored, At::Eax, At::Edi>(0x487240, "zge::ShaderState.use_shader"),
    registers_std<&compile_vertex_shader, At::Eax, At::Stack, At::Stack, At::Stack, At::Eax>(0x4873b0, "zge::compile_vertex_shader"),
    registers<plain<&State::forget_shader>, At::None, At::Eax>(0x487850, "zge::ShaderState.forget_shader"),
    registers_std<plain<&State::set_transform>, At::None, At::Esi, At::Edi>(0x4878b0, "zge::ShaderState.set_transform"),
    registers<plain<&State::send_first_constants>, At::None, At::Eax>(0x487a10, "zge::ShaderState.send_first_constants"),
    registers_std<plain<&State::set_far_light>, At::None, At::Eax>(0x487e40, "zge::ShaderState.set_far_light"),
    registers_std<+[](const Light* l, const Vector* tint, State* s, uint32_t n) { s->set_point_light(l, tint, n); }, At::None, At::Eax, At::Ecx>(0x487fc0, "zge::ShaderState.set_point_light"),
    registers_std<+[](const Vector* tint, State* s, uint32_t n, const Light* l) { s->set_spot_light(tint, n, l); }, At::None, At::Eax>(0x4883d0, "zge::ShaderState.set_spot_light"),
    registers_std<+[](const Light* l, const Vector* tint, State* s, float alpha) { s->set_ambient(l, tint, alpha); }, At::None, At::Eax, At::Ecx>(0x488870, "zge::ShaderState.set_ambient"),
    registers<plain<&State::use_texture_scale>, At::None, At::Esi, At::Eax, At::Ebx>(0x488a20, "zge::ShaderState.use_texture_scale"),
    registers_std<plain<&State::set_depth_range>, At::None, At::Stack, At::Xmm1, At::Xmm2>(0x488ad0, "zge::ShaderState.set_depth_range"),
    registers_std<plain<&State::set_fog>, At::None, At::Stack, At::Xmm0>(0x488b40, "zge::ShaderState.set_fog"),
    registers_std<+[](const uint8_t* rgba, State* s, float power) { s->set_specular(rgba, power); }, At::None, At::Eax>(0x489a50, "zge::ShaderState.set_specular"),
    registers_std<+[](State* s, const uint8_t* rgba, float shine) { s->set_shiny_diffuse(rgba, shine); }, At::None, At::Esi, At::Eax>(0x489b10, "zge::ShaderState.set_shiny_diffuse"),
    registers_std<+[](const Vector* tint, State* s, ShaderKey* key, uint32_t kind, uint32_t vertices, const Ptr<Light>* lights, int32_t count) { return s->set_lights(tint, key, kind, vertices, lights, count); }, At::Eax, At::Eax>(0x488b90, "zge::ShaderState.set_lights"),
    method<plain<&State::matrix>>(0x488f70, "zge::ShaderState.matrix"),
    registers_std<plain<&State::set_matrix>, At::None, At::Edx, At::Eax>(0x489250, "zge::ShaderState.set_matrix"),
    registers_std<plain<&State::set_screen_size>, At::None, At::Stack, At::Xmm0>(0x489470, "zge::ShaderState.set_screen_size"),
    registers_std<plain<&State::set_soft_range>, At::None, At::Stack, At::Xmm1, At::Xmm2>(0x489510, "zge::ShaderState.set_soft_range"),
    registers_std<+[](State* s, float phase, float height, float length, float steepness, float a, float b, float c) { s->set_wave(phase, length, height, steepness, a, b, c); }, At::None, At::Eax, At::Xmm0, At::Xmm1>(0x489580, "zge::ShaderState.set_wave"),
    registers_std<+[](State* s, uint32_t n, float phase, float height, float length, float steepness, float x, float y) { s->set_wave_of(n, phase, length, height, steepness, x, y); }, At::None, At::Ebx, At::Edi, At::Xmm0, At::Xmm1>(0x489660, "zge::ShaderState.set_wave_of"),
    registers_std<+[](const Vector* first, State* s, float b, float c, float d, float e, int32_t count, float g, const Vector* offsets, const float* widths, const Vector* third, float k, float l, float m, float n, float o) { s->set_waves(first, b, c, d, e, count, g, offsets, widths, third, k, l, m, n, o); }, At::None, At::Ecx>(0x489750, "zge::ShaderState.set_waves"),
    registers<plain<&State::set_diffuse>, At::None, At::Esi, At::Eax>(0x489c40, "zge::ShaderState.set_diffuse"),
    registers<plain<&State::send_viewport>, At::None, At::Eax>(0x489d80, "zge::ShaderState.send_viewport"),
    registers_std<+[](State* s, float y, float x) { s->set_numbers_77(x, y); }, At::None, At::Stack, At::Stack, At::Xmm0>(0x489f60, "zge::ShaderState.set_numbers_77"),
    registers_std<plain<&State::send_matrices>, At::None, At::Ebx>(0x489fd0, "zge::ShaderState.send_matrices"),
    method<plain<&State::set_constants>>(0x48a450, "zge::ShaderState.set_constants"),
    method<plain<&State::constant>>(0x48a4a0, "zge::ShaderState.constant"),
    method<plain<&State::send_all_constants>>(0x48a4c0, "zge::ShaderState.send_all_constants"),
    registers<plain<&State::use_pixel_shader>, At::None, At::Ecx, At::Eax>(0x48a4e0, "zge::ShaderState.use_pixel_shader"),
    registers_std<plain<&State::use_stored_pixel_shader>, At::Eax, At::Esi>(0x48a550, "zge::ShaderState.use_stored_pixel_shader"),
    function_std<plain<&State::set_world>>(0x48a5e0, "zge::ShaderState.set_world"),
    function<&start_shaders>(0x48a710, "zge::start_shaders"),
    function<&create_blend_shader>(0x4a89c0, "zge::create_blend_shader"),
    registers<&register_piece, At::None, At::Esi>(0x48a780, "zge::register_piece"),
    registers<&make_piece, At::None, At::Eax, At::Ecx, At::Edx>(0x4ca9d0, "zge::make_piece"),
    registers_std<+[](const char* text, State*) { return compile_pixel_shader(text); }, At::Eax, At::Eax>(0x487790, "zge::compile_pixel_shader"),
};
constexpr port::Binding kMaps[] = {
    registers<plain<&Shaders::value_of>, At::Eax, At::Ebx, At::Esi>(0x48a7e0, "zge::ShaderMap.value_of"),
    registers<plain<&PixelShaders::value_of>, At::Eax, At::Ecx, At::Eax>(0x48aaf0, "zge::PixelShaderMap.value_of"),
    registers<&find<PixelShaders>, At::Eax, At::Ecx, At::Eax, At::Ebx>(0x48ab60, "zge::PixelShaderMap.find"),
    registers_std<&insert_near<Shaders>, At::Eax, At::Ecx, At::Eax, At::Edi>(0x48ac00, "zge::ShaderMap.insert_near"),
    registers_std<&insert_near<PixelShaders>, At::Eax, At::Ecx, At::Eax, At::Esi>(0x48aef0, "zge::PixelShaderMap.insert_near"),
    function_std<&release_nodes<Shaders>>(0x48ad90, "zge::ShaderMap.release"),
    function_std<&release_nodes<PixelShaders>>(0x48b040, "zge::PixelShaderMap.release"),
    registers_std<&rotate_left<Shaders>, At::None, At::Ecx>(0x48add0, "zge::ShaderMap.rotate_left"),
    registers_std<&rotate_left<PixelShaders>, At::None, At::Ecx>(0x48ba90, "zge::PixelShaderMap.rotate_left"),
    registers_std<&rotate_right<Shaders>, At::None, At::Ecx>(0x48ae70, "zge::ShaderMap.rotate_right"),
    registers_std<&rotate_right<PixelShaders>, At::None, At::Ecx>(0x48baf0, "zge::PixelShaderMap.rotate_right"),
    registers_std<&insert_at<Shaders>, At::Eax, At::Ecx, At::Eax>(0x48b1c0, "zge::ShaderMap.insert_at"),
    registers_std<&insert_at<PixelShaders>, At::Eax, At::Ecx, At::Eax>(0x48b4e0, "zge::PixelShaderMap.insert_at"),
    registers<plain<&Shaders::first_not_less>, At::Eax, At::Eax, At::Edx>(0x48b360, "zge::ShaderMap.first_not_less"),
    registers<&Shaders::key_less, At::Eax, At::Ecx, At::Eax>(0x48aed0, "zge::ShaderMap.key_less"),
    registers<&Shaders::step_back, At::None, At::Edx>(0x48bda0, "zge::ShaderMap.step_back"),
    registers<&PixelShaders::step_back, At::None, At::Edx>(0x48be00, "zge::PixelShaderMap.step_back"),
    function<&Shaders::new_head>(0x48b680, "zge::ShaderMap.new_head"),
    function<&PixelShaders::new_head>(0x48bb50, "zge::PixelShaderMap.new_head"),
    registers_std<+[](const Shaders::Item* item, Shaders::Node* left, Shaders::Node* parent, Shaders::Node* right, uint32_t black) { return Shaders::new_node(left, parent, right, item, uint8_t(black)); }, At::Eax, At::Ecx>(0x48b730, "zge::ShaderMap.new_node"),
    registers_std<+[](const PixelShaders::Item* item, PixelShaders::Node* left, PixelShaders::Node* parent, PixelShaders::Node* right, uint32_t black) { return PixelShaders::new_node(left, parent, right, item, uint8_t(black)); }, At::Eax, At::Ecx>(0x48bc00, "zge::PixelShaderMap.new_node"),
};
} // namespace
std::vector<std::span<const port::Binding>> shader_bindings() { return {kShaders, kMaps}; }
} // namespace xmn::zge
