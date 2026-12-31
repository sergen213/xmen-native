// The engine as a whole, effects over the picture, animation scripts, lists of things to draw.
#include "zge/animation_script.h"
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/draw_list.h"
#include "zge/engine.h"
#include "zge/graphic_object.h"
#include "zge/entity.h"
#include "zge/math.h"
#include "zge/scene_effects.h"
#include "zge/shapes.h"

namespace xmn::zge {
void start_lens_flares();
void start_sun_glare();
void start_sea();
int delete_effect_kind(EffectKind*, void*);
int place_object(GraphicObject*, void*);
const uint32_t* play_command(const uint32_t*, uint32_t to_the_end);
const uint32_t* play_loaded_command(const uint32_t*, uint32_t to_the_end);
const uint32_t* loop_command(const uint32_t*);
void draw(const DrawVertices*, uint32_t texture, const Matrix* place);
namespace {
using port::At;
using port::function;
using port::registers;

constexpr port::Binding kEffects[] = {
    function<&delete_effect_kind>(0x422f70, "zge::delete_effect_kind"),
    function<&update_scene_effects>(0x422fb0, "zge::update_scene_effects"),
    function<&draw_scene_effects>(0x4230b0, "zge::draw_scene_effects"),
    function<&start_scene_effects>(0x4230f0, "zge::start_scene_effects"),
    function<&end_scene_effects>(0x4231b0, "zge::end_scene_effects"),
    registers<&register_effect, At::Eax, At::Eax, At::Stack>(0x423270, "zge::register_effect"),
    function<&create_effect>(0x423310, "zge::create_effect"),
    function<&change_effect>(0x4233d0, "zge::change_effect"),
    function<&remove_effect>(0x423410, "zge::remove_effect"),
    function<&start_lens_flares>(0x4b2cf0, "zge::start_lens_flares"),
    function<&start_sun_glare>(0x4b31c0, "zge::start_sun_glare"),
    function<&start_sea>(0x4b36f0, "zge::start_sea"),
};

int read_script_chunk(ChunkReader* r, addr* to) { *to = read_script(r); return 1; }
int start_script_chunk(ChunkReader* r, int* to) { *to = start_script_file(r); return 1; }
constexpr port::Binding kScripts[] = {
    function<&read_script_chunk>(0x4234a0, "zge::read_script_chunk"),
    function<&start_script_chunk>(0x4234c0, "zge::start_script_chunk"),
    registers<&play_command, At::Eax, At::Eax, At::Stack>(0x423570, "zge::play_command"),
    registers<&play_loaded_command, At::Eax, At::Eax, At::Stack>(0x4235d0, "zge::play_loaded_command"),
    function<&loop_command>(0x423780, "zge::loop_command"),
    function<&start_animation_scripts>(0x4239d0, "zge::start_animation_scripts"),
    function<&end_animation_scripts>(0x423a30, "zge::end_animation_scripts"),
    registers<&read_script, At::Eax, At::Eax>(0x423a80, "zge::read_script"),
    registers<&start_script_file, At::Eax, At::Eax>(0x423ba0, "zge::start_script_file"),
    function<&delete_animation_scripts>(0x423d60, "zge::delete_animation_scripts"),
    function<&link_animation_scripts>(0x424180, "zge::link_animation_scripts"),
    function<&run_start_scripts>(0x424590, "zge::run_start_scripts"),
    function<&run_script>(0x4245f0, "zge::run_script"),
    function<&set_script_camera>(0x424730, "zge::set_script_camera"),
    function<&run_named_script>(0x424740, "zge::run_named_script"),
    registers<&forget_started_by_script, At::None>(0x424880, "zge::forget_started_by_script"),
};

constexpr port::Binding kEngine[] = {
    registers<&read_arguments, At::Eax, At::Stack, At::Ebx>(0x424990, "zge::read_arguments"),
    function<&place_object>(0x424a40, "zge::place_new_object"),
    registers<&start_engine, At::Eax, At::Eax, At::Ebx>(0x424a90, "zge::start_engine"),
    function<&set_frame_time>(0x424bb0, "zge::set_frame_time"),
    function<&frame_time>(0x424bd0, "zge::frame_time"),
    function<&run_engine>(0x424bf0, "zge::run_engine"),
    function<&end_engine>(0x424d00, "zge::end_engine"),
    function<&forget_scene>(0x424dc0, "zge::forget_scene"),
    function<&loading_picture_shown>(0x424dd0, "zge::loading_picture_shown"),
    function<&set_loading_picture_shown>(0x424de0, "zge::set_loading_picture_shown"),
    function<&start_design_readers>(0x4256f0, "zge::start_design_readers"),
    registers<&add_design_reader, At::None, At::Edi, At::Stack>(0x425740, "zge::add_design_reader"),
};

void draw_shape(const Matrix* m, uint32_t count, uint32_t texture, uint32_t shape, const DrawVertex* v) { draw(shape, v, count, texture, m); }
// The same with the arguments on the stack, as the game calls them.
void triangles_placed(uint32_t flags, TriangleShape* shapes, uint32_t count, const Matrix* world) { draw_triangles(world, flags, shapes, count); }
void strips_placed(uint32_t flags, StripShape* shapes, uint32_t count, const Matrix* world) { draw_strips(world, count, flags, shapes); }
void quads_placed(uint32_t flags, QuadShape* shapes, uint32_t count, const Matrix* world) { draw_quads(world, flags, shapes, count); }
constexpr port::Binding kDrawing[] = {
    registers<&copy_line, At::None, At::Eax, At::Esi>(0x44afb0, "zge::copy_line"),
    registers<&copy_triangle, At::None, At::Eax, At::Esi>(0x44b040, "zge::copy_triangle"),
    port::registers_std<&copy_strip, At::None, At::Stack, At::Edi>(0x44b110, "zge::copy_strip"),
    registers<&copy_quad, At::None, At::Eax, At::Esi>(0x44b1e0, "zge::copy_quad"),
    registers<&use_shape_material, At::None, At::Eax, At::Ecx, At::Stack>(0x44b300, "zge::use_shape_material"),
    function<&triangles_placed>(0x44b430, "zge::draw_triangles_placed"),
    function<&strips_placed>(0x44b450, "zge::draw_strips_placed"),
    function<&quads_placed>(0x44b470, "zge::draw_quads_placed"),
    function<&start_draw_lists>(0x44b490, "zge::start_draw_lists"),
    registers<&draw_lines, At::None, At::Edx, At::Stack, At::Stack, At::Stack>(0x44b4c0, "zge::draw_lines"),
    registers<&draw_triangles, At::None, At::Edx, At::Stack, At::Stack, At::Stack>(0x44b840, "zge::draw_triangles"),
    registers<&draw_strips, At::None, At::Ecx, At::Eax, At::Stack, At::Stack>(0x44bbe0, "zge::draw_strips"),
    registers<&draw_quads, At::None, At::Edx, At::Stack, At::Stack, At::Stack>(0x44bcc0, "zge::draw_quads"),
    function<&end_draw_lists>(0x424f40, "zge::end_draw_lists"),
    registers<&draw_shape, At::None, At::Eax, At::Ecx, At::Edx, At::Stack, At::Stack>(0x424ff0, "zge::draw_shape"),
    function<&set_draw_heap_size>(0x425290, "zge::set_draw_heap_size"),
    function<&start_draw_heap>(0x4252a0, "zge::start_draw_heap"),
    function<&end_draw_heap>(0x425310, "zge::end_draw_heap"),
    function<&create_vertices>(0x425390, "zge::create_vertices"),
    function<pick<void(DrawVertices*)>(&destroy)>(0x425400, "zge::DrawVertices.destroy"),
    function<&set_vertices_number>(0x425410, "zge::set_vertices_number"),
    function<&set_vertex_colour>(0x425420, "zge::set_vertex_colour"),
    only_new_callers(registers<pick<void(const DrawVertices*, uint32_t, const Matrix*)>(&draw), At::None, At::Edx, At::Esi, At::Eax>(0x4251a0, "zge::draw_vertices")),
    registers<&init_commands, At::Eax, At::Esi, At::Edi>(0x424e00, "zge::DrawCommands.init"),
    registers<&init_buffers, At::Eax, At::Eax, At::Ebx>(0x424e50, "zge::DrawListBuffers.init"),
    registers<&release_commands, At::None, At::Ebx>(0x424ee0, "zge::DrawListBuffers.release"),
    function<&create_draw_list>(0x425450, "zge::create_draw_list"),
    function<pick<void(DrawList*)>(&destroy)>(0x425510, "zge::DrawList.destroy"),
    function<&begin>(0x425550, "zge::DrawList.begin"),
    function<&end>(0x4255d0, "zge::DrawList.end"),
    function<&place>(0x425600, "zge::DrawList.place"),
    function<&use_texture>(0x425650, "zge::DrawList.use_texture"),
    function<pick<void(DrawList*, const DrawVertices*)>(&add)>(0x425690, "zge::DrawList.add"),
    function<pick<void(const DrawList*)>(&draw)>(0x4256d0, "zge::DrawList.draw"),
    registers<pick<void(DrawCommands*)>(&draw), At::None, At::Ecx>(0x4b38c0, "zge::draw_commands"),
};
} // namespace
std::vector<std::span<const port::Binding>> engine_bindings() { return {kEffects, kScripts, kEngine, kDrawing}; }
} // namespace xmn::zge
