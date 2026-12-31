// Vertices, indices and groups of triangles as the graphics card has them.
#include "zge/bind.h"
#include "zge/runtime_types.h"
#include "zge/bindings.h"
#include "zge/drawable.h"
#include "zge/original.h"
#include "zge/memory.h"

namespace xmn::zge {
namespace {
using port::At;
using port::function;
using port::function_std;
using port::method;
using port::registers;
using port::registers_std;
void* create(uint32_t form, Drawable* d, const Mesh* m) { return d->create(form, m); }
void* create_shadow(Drawable* d, const Mesh* m) { return d->create_shadow(m); }
void* create_copy(Drawable* d, const Drawable* from, uint32_t own) { return d->create_copy(from, own); }
void copy_group(DrawGroup* to, const DrawGroup* from) { to->copy(from); }
void skin(Drawable* d, const DrawGroup* g) { d->skin(g); }

constexpr port::Binding kBuffers[] = {
    function<&bits_of>(0x6206e0, "zge::bits_of"),
    function<&start_render_buffers>(0x620780, "zge::start_render_buffers"),
    function<&end_render_buffers>(0x6207c0, "zge::end_render_buffers"),
    function<&release_all_buffers>(0x620940, "zge::release_all_buffers"),
    function<&create_all_buffers>(0x620a70, "zge::create_all_buffers"),
    function_std<&keep_copy>(0x6207d0, "zge::keep_copy"),
    function<&ResourceList::create_head>(0x620820, "zge::ResourceList.create_head"),
    method<plain<&ResourceList::create_node>>(0x6208b0, "zge::ResourceList.create_node"),
    method<plain<&ResourceList::remove>>(0x620c40, "zge::ResourceList.remove"),
    method<plain<&ResourceList::grow>>(0x620dd0, "zge::ResourceList.grow"),
    function<&release_picture>(0x620c90, "zge::release_picture"),
    function<&release_depth>(0x620cd0, "zge::release_depth"),
    function<&release_indices>(0x620d10, "zge::release_indices"),
    function<&release_vertices>(0x620d70, "zge::release_vertices"),
    function<&create_picture>(0x620e60, "zge::create_picture"),
    function<&create_depth>(0x620f40, "zge::create_depth"),
    function<&create_indices>(0x620ff0, "zge::create_indices"),
    function<&create_vertices>(0x621090, "zge::create_vertices"),
    function<&copy_simple_mesh>(0x621130, "zge::copy_simple_mesh"),
    function_std<&stride_of>(0x486740, "zge::stride_of"),
};
constexpr port::Binding kDrawable[] = {
    registers_std<&create, At::Eax, At::Eax>(0x4528c0, "zge::Drawable.create"),
    registers<&create_shadow, At::Eax, At::Ebx, At::Eax>(0x451f70, "zge::Drawable.create_shadow"),
    registers_std<&create_copy, At::Eax>(0x4537e0, "zge::Drawable.create_copy"),
    method<plain<&Drawable::destroy>>(0x451f50, "zge::Drawable.destroy"),
    method<plain<&Drawable::clear>>(0x453cb0, "zge::Drawable.clear"),
    registers_std<&copy_group, At::None, At::Ebx>(0x453bd0, "zge::DrawGroup.copy"),
    method<plain<&Drawable::fill>>(0x4550f0, "zge::Drawable.fill"),
    method<plain<&Drawable::set_form>>(0x453ee0, "zge::Drawable.set_form"),
    method<plain<&Drawable::lock_all>>(0x454fd0, "zge::Drawable.lock"),
    method<plain<&Drawable::unlock_all>>(0x455070, "zge::Drawable.unlock"),
    method<plain<&Drawable::place>>(0x455720, "zge::Drawable.place"),
    function_std<plain<&Drawable::find_tangents>>(0x454040, "zge::Drawable.find_tangents"),
    method<plain<&Drawable::normal>>(0x455600, "zge::Drawable.normal"),
    method<plain<&Drawable::tangent>>(0x455660, "zge::Drawable.tangent"),
    method<plain<&Drawable::binormal>>(0x4556c0, "zge::Drawable.binormal"),
    method<plain<&Drawable::colour>>(0x455820, "zge::Drawable.colour"),
    method<plain<&Drawable::colour_parts>>(0x455880, "zge::Drawable.colour_parts"),
    method<plain<&Drawable::texture_place_of>>(0x4558f0, "zge::Drawable.texture_place_of"),
    method<plain<&Drawable::set_tangent>>(0x455a60, "zge::Drawable.set_tangent"),
    method<plain<&Drawable::set_colour_parts>>(0x455bf0, "zge::Drawable.set_colour_parts"),
    method<plain<&Drawable::group>>(0x455fd0, "zge::Drawable.group"),
    method<plain<&Drawable::draw_group>>(0x455ff0, "zge::Drawable.draw_group"),
    method<plain<&Drawable::set_normal>>(0x4559c0, "zge::Drawable.set_normal"),
    method<plain<&Drawable::set_place>>(0x455ad0, "zge::Drawable.set_place"),
    method<plain<&Drawable::set_colour>>(0x455ba0, "zge::Drawable.set_colour"),
    method<plain<&Drawable::set_texture_place>>(0x455c60, "zge::Drawable.set_texture_place"),
    method<plain<&Drawable::set_bones>>(0x455d10, "zge::Drawable.set_bones"),
    method<plain<&Drawable::draw>>(0x456010, "zge::Drawable.draw"),
    registers_std<&skin, At::None>(0x4561a0, "zge::Drawable.skin"),
    function<&insert_two>(0x621190, "zge::insert_two"),
    method<plain<&DrawGroup::forget_parts>>(0x452860, "zge::DrawGroup.forget_parts"),
    method<plain<&Drawable::lock_vertex_copy>>(0x454ef0, "zge::Drawable.lock_vertex_copy"),
    method<plain<&Drawable::unlock_vertex_copy>>(0x454f10, "zge::Drawable.unlock_vertex_copy"),
    method<plain<&Drawable::lock_vertices>>(0x454f20, "zge::Drawable.lock_vertices"),
    method<plain<&Drawable::unlock_vertices>>(0x454f60, "zge::Drawable.unlock_vertices"),
    method<plain<&Drawable::lock_index_copy>>(0x454fa0, "zge::Drawable.lock_index_copy"),
    method<plain<&Drawable::unlock_index_copy>>(0x454fc0, "zge::Drawable.unlock_index_copy"),
    method<+[](void*, uint32_t, uint32_t) { return uint32_t(1); }>(0x456120, "zge::says_yes"), // the answer of many classes in their tables
    method<plain<&Drawable::bone>>(0x456130, "zge::Drawable.bone"),
    method<plain<&Drawable::bone_of_constant>>(0x456160, "zge::Drawable.bone_of_constant"),
    registers_std<+[](SkinParts* to, const SkinParts* from) { return to->assign(from); }, At::Eax, At::Eax, At::Stack>(0x456740, "zge::SkinParts.assign"),
    registers<+[](const SkinParts* v) { return v->count(); }, At::Eax, At::Ecx>(0x4568b0, "zge::SkinParts.count"),
    function_std<&SkinParts::copy_to_new>(0x4569b0, "zge::SkinParts.copy_to_new"),
    function<&SkinParts::copy_to_new>(0x4569d0, "zge::SkinParts.copy_to_new_alone"),
    function_std<&SkinParts::construct>(0x456a50, "zge::SkinParts.construct"),
    function<&SkinParts::construct_copies>(0x621360, "zge::SkinParts.construct_copies"),
    method<&SkinParts::fill>(0x6213e0, "zge::SkinParts.fill"),
    method<&SkinParts::insert_copies>(0x621410, "zge::SkinParts.insert_copies"),
    method<&SkinParts::insert>(0x6216e0, "zge::SkinParts.insert"),
    method<plain<&SkinParts::add>>(0x621750, "zge::SkinParts.add"),
    port::bind_library<&type_name, port::Convention::Thiscall>("xmen", 0x775a16, "zge::type_name"), // a jump to type_info::name()
    port::bind_library<&c_free, port::Convention::Cdecl>("xmen", 0x62e960, "zge::free_memory"), // a jump to free(); 0x4816e0 and the unwinding of the two above lead here
    function<plain<&Drawable::draw_part>>(0x621280, "zge::Drawable.draw_part"),
    function<plain<&Drawable::split_shadow>>(0x6217e0, "zge::Drawable.split_shadow"),
    function<plain<&Drawable::draw_shadow>>(0x621b20, "zge::Drawable.draw_shadow"),
    function<plain<&Drawable::draw_skinned>>(0x621e40, "zge::Drawable.draw_skinned"),
    function<&draw_mask_of_group>(0x622490, "zge::draw_mask_of_group"),
    function<&draw_skinned_mesh>(0x622610, "zge::draw_skinned_mesh"),
};
constexpr port::Binding kMesh[] = {
    function<&material_set>(0x451750, "zge::Mesh.material_set"),
    function<&add_material_set>(0x451770, "zge::Mesh.add_material_set"),
    function<&material_set_count>(0x451850, "zge::Mesh.material_set_count"),
    function<&mesh_of>(0x46cd60, "zge::MeshUse.mesh"),
    function<&normal_of_face>(0x4519b0, "zge::Mesh.normal_of_face"),
    function<&edge_of>(0x451bc0, "zge::Mesh.edge"),
    function<&edge_number>(0x451c20, "zge::Mesh.edge_number"),
    registers<+[](Vector* to, const Mesh* m, uint32_t i) { texture_place(m, i, to); }, At::None, At::Eax, At::Ecx, At::Esi>(0x451c30, "zge::Mesh.texture_place"),
    function<&place_of_vertex>(0x451f00, "zge::Mesh.place"),
};
} // namespace
std::vector<std::span<const port::Binding>> drawable_bindings() { return {kBuffers, kDrawable, kMesh}; }
} // namespace xmn::zge
