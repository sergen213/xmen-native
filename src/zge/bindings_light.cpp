// Lights, attached objects, the grid of the level, start of the renderer.
#include "zge/screen.h"
#include "zge/animation.h"
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/level.h"
#include "zge/level_grid.h"
#include "zge/light.h"
#include "zge/render_list.h"
#include "zge/renderer.h"
#include "zge/scene_view.h"
#include "zge/camera.h"
#include "zge/geometry.h"
#include "zge/geometry_file.h"
#include "zge/xml_loader.h"

namespace xmn::zge {
struct ObjectSearch;
int count_object(GraphicObject*, ObjectSearch*);
struct LightSearch;
int find_zone_of_object(GraphicObject*, void*);
struct SectorContents;
struct Material;
struct Texture;
void measure(LevelGrid*);
int take_out_of_sector(Sector*, SectorContents*);
int put_back_into_sectors(SectorContents*);
void enlarge_level(LevelGrid*, const Box*);
int start_everywhere();
int end_everywhere();
int drawn_before(const Ptr<GraphicObject>*, const Ptr<GraphicObject>*);
void sort_everywhere(Camera*);
// Readers of chunks, which only the table of handlers knows.
void make_room_for_materials(GeometryReading*, uint32_t);
void release_materials_of_level();
int read_level(ChunkReader*, void*);
int release_geometry_of(GraphicObject*, void*);
int read_model(ChunkReader*, addr*);
int read_level_header(ChunkReader*, GeometryReading*);
int read_other_file(ChunkReader*, void*);
int read_material_list(ChunkReader*, GeometryReading*);
int read_material_count(ChunkReader*, GeometryReading*);
int read_material_numbers(ChunkReader*, GeometryReading*);
int note_material(Material*, GeometryReading*);
int read_materials_of_mesh(ChunkReader*, GeometryReading*);
int read_bone_names_of_mesh(ChunkReader*, GeometryReading*);
int note_texture(Texture*, const uint32_t*);
int read_packed(ChunkReader*, void*);
int read_object_values(ChunkReader*, GeometryReading*);
int read_object(ChunkReader*, GeometryReading*);
int start_level_files();
void draw_bucket(RenderBucket*, uint32_t, uint32_t);
void draw_shadowed_bucket(RenderBucket*, uint32_t, uint32_t);
int find_light(Light*, LightSearch*);
int find_lights_in(Sector*, void* search);
void unlist_light(SceneObject*);
int light_object_removed(SceneObject*);
SceneObject* copy_light_object(SceneObject*, uint32_t);
int light_hidden(SceneObject*, uint32_t);
uint32_t light_name(SceneObject*);
void light_bone_names(SceneObject*, uint32_t*);
int light_updated(SceneObject*);
bool may_attach();
void list_attached(SceneObject*);
void unlist_attached(SceneObject*);
int attached_removed(SceneObject*);
SceneObject* copy_attached(SceneObject*, uint32_t);
int attached_moved(SceneObject*, const Vector*);
int attached_turned(SceneObject*, const Quaternion*);
void create_frame_lists();
uint32_t attached_name(SceneObject*);
int attached_updated(SceneObject*);
namespace {
using port::At;
using port::function;
using port::method;
using port::registers;
using port::registers_std;
void remove_scope(XmlScopes*, XmlScope* s) { remove(s); }

int visit_sectors_of(LevelGrid*, void* context, VisitItem visit) { return visit_sectors(context, visit); }
constexpr port::Binding kLights[] = {
    registers<&list_light, At::None, At::Esi>(0x460da0, "zge::list_light"),
    registers<&unlist_light, At::None, At::Edi>(0x460e00, "zge::unlist_light"),
    function<&light_object_removed>(0x460e60, "zge::light_object_removed"),
    function<&copy_light_object>(0x460eb0, "zge::copy_light_object"),
    function<&light_updated>(0x460ed0, "zge::light_updated"),
    function<&light_hidden>(0x461530, "zge::light_hidden"),
    function<&light_name>(0x461560, "zge::light_name"),
    function<&light_bone_names>(0x461570, "zge::light_bone_names"),
    function<&create_light_object>(0x461590, "zge::create_light_object"),
    registers<&attach_light, At::Eax, At::Ebx>(0x461690, "zge::attach_light"),
    function<&light_of>(0x461740, "zge::light_of"),
    function<&set_colour>(0x461750, "zge::set_colour"),
    function<&light_is_new>(0x4617c0, "zge::light_is_new"),
    function<&read_light>(0x4617e0, "zge::read_light"),
    function<&start_lights>(0x461a40, "zge::start_lights"),
    function<&end_lights>(0x461af0, "zge::end_lights"),
    function<&create_light>(0x461b50, "zge::create_light"),
    registers<&copy_light, At::Eax, At::Eax>(0x461c30, "zge::copy_light"),
    function<pick<int(Light*)>(&throw_away)>(0x461d80, "zge::throw_light_away"),
    function<&set_radius>(0x461e50, "zge::Light.set_radius"),
    function<&find_light>(0x461e90, "zge::find_light"),
    function<&find_lights_in>(0x461fa0, "zge::find_lights_in"),
    registers<&lights_everywhere, At::Eax, At::Stack, At::Eax, At::Ecx>(0x461fc0, "zge::lights_everywhere"),
    registers<&lights_near, At::Eax, At::Stack, At::Stack, At::Eax, At::Edx, At::Stack, At::Ecx>(0x4620d0, "zge::lights_near"),
};
constexpr port::Binding kAttached[] = {
    function<&may_attach>(0x465850, "zge::may_attach"),
    registers<&list_attached, At::None, At::Esi>(0x465860, "zge::list_attached"),
    registers<&unlist_attached, At::None, At::Edi>(0x4658c0, "zge::unlist_attached"),
    function<&attached_removed>(0x465920, "zge::attached_removed"),
    function<&copy_attached>(0x465980, "zge::copy_attached"),
    function<&attached_updated>(0x465a60, "zge::attached_updated"),
    function<&attached_moved>(0x465de0, "zge::attached_moved"),
    function<&attached_turned>(0x465e10, "zge::attached_turned"),
    function<&attached_name>(0x465e40, "zge::attached_name"),
    function<&read_attached_object>(0x465e50, "zge::read_attached_object"),
    function<&create_attached_object>(0x466070, "zge::create_attached_object"),
    function<&extra_of>(0x4664e0, "zge::extra_of"),
    function<&extra_name_of>(0x4664f0, "zge::extra_name_of"),
    function<&attach_if_there>(0x4660d0, "zge::attach_if_there"),
};
constexpr port::Binding kGrid[] = {
    registers<&visit_sectors_of, At::Eax, At::Ecx, At::Edi, At::Ebx>(0x443010, "zge::visit_sectors"),
    registers<pick<int(const Quaternion*, const Box*)>(&is_inside), At::Eax, At::Eax, At::Esi>(0x475db0, "zge::is_box_inside"),
    registers<pick<int(const Quaternion*, const Vector*)>(&is_inside), At::Eax, At::Eax, At::Edx>(0x475e50, "zge::is_inside"),
    registers<&create_sector, At::Eax, At::Edi, At::Stack, At::Stack, At::Stack>(0x475ef0, "zge::create_sector"),
    registers<&create_sectors, At::Eax, At::Edi>(0x476120, "zge::create_sectors"),
    registers<&destroy_sector_at, At::None, At::Esi, At::Edi, At::Stack, At::Stack, At::Stack>(0x4760a0, "zge::destroy_sector_at"),
    function<&destroy_sector>(0x476170, "zge::destroy_sector"),
    registers<&sectors_of, At::None, At::Ecx, At::Edx>(0x4761e0, "zge::sectors_of"),
    function<pick<void(GraphicObject*, uint32_t, const SectorRange*)>(&put_into_sectors)>(0x476310, "zge::put_object_into"),
    registers<pick<void(GraphicObject*, uint32_t)>(&put_into_sectors), At::None, At::Esi, At::Stack>(0x476490, "zge::put_object_into_sectors"),
    function<pick<void(Light*, uint32_t)>(&put_into_sectors)>(0x476550, "zge::put_light_into_sectors"),
    function<&visit_sectors_in>(0x4768c0, "zge::visit_sectors_in"),
    registers<&visit_lights, At::Eax, At::Esi, At::Edi, At::Ebx>(0x476980, "zge::visit_lights"),
    function<&find_zones_of_sectors>(0x4769e0, "zge::find_zones_of_sectors"),
    registers<&zone_of, At::Eax, At::Eax, At::Stack>(0x477af0, "zge::zone_of"),
    registers<&set_zone_left_out, At::None, At::Eax, At::Edx, At::Stack>(0x477c50, "zge::set_zone_left_out"),
    registers<&look_from, At::Eax, At::Eax, At::Edx, At::Edi>(0x477ce0, "zge::look_from"),
};
// The four are copies of one function for lists with elements of different sizes.
template <uint32_t Stride> void draw_list_of_sections(uint32_t draw, const void* list, uint32_t argument, Camera* c) { draw_sections(c, draw, list, Stride, argument); }
constexpr port::Binding kPassed[] = {
    registers<&draw_list_of_sections<0x38>, At::None, At::Stack, At::Stack, At::Stack, At::Esi>(0x421e90, "zge::draw_solid_sections"),
    registers<&draw_list_of_sections<0x20>, At::None, At::Stack, At::Stack, At::Stack, At::Esi>(0x4220c0, "zge::draw_sections_58c"),
    registers<&draw_list_of_sections<0x24>, At::None, At::Stack, At::Stack, At::Stack, At::Esi>(0x4222f0, "zge::draw_sections_5ec"),
    registers<&draw_list_of_sections<0x14>, At::None, At::Stack, At::Stack, At::Stack, At::Esi>(0x422520, "zge::draw_sections_550"),
    function<&draw_shadowed_bucket>(0x411060, "zge::draw_shadowed_bucket"),
    function<&draw_bucket>(0x411bf0, "zge::draw_bucket"),
    function<&draw_bucket>(0x411c70, "zge::draw_bucket_ahead"), // the same, with a hint for the cache
    method<plain<&RenderBucket::add>>(0x4a84d0, "zge::RenderBucket.add"),
    method<plain<&RenderBucket::add_last>>(0x4a8540, "zge::RenderBucket.add_last"),
    method<&destroy_list>(0x4a8790, "zge::destroy_list"),
    method<&destroy_bucket>(0x4a87e0, "zge::destroy_bucket"),
    method<plain<&RenderList::add_last>>(0x4a88a0, "zge::RenderList.add_last"),
    method<&destroy_base_bucket>(0x4a89a0, "zge::destroy_base_bucket"),
    method<plain<&RenderBucket::take>>(0x4a85c0, "zge::RenderBucket.take"),
    method<plain<&RenderBucket::clear>>(0x4a8650, "zge::RenderBucket.clear"),
    method<plain<&RenderBucket::size>>(0x4a86d0, "zge::RenderBucket.size"),
    registers_std<plain<&RenderList::create>, At::Eax, At::Esi, At::Stack, At::Stack, At::Stack>(0x4a86e0, "zge::RenderList.create"),
    method<plain<&RenderList::add>>(0x4a8840, "zge::RenderList.add"),
    method<plain<&RenderList::draw>>(0x4a8900, "zge::RenderList.draw"),
    method<plain<&RenderList::clear>>(0x4a8950, "zge::RenderList.clear"),
};
constexpr port::Binding kView[] = {
    registers<&sphere_in_view, At::Eax, At::Stack, At::Stack>(0x45c850, "zge::sphere_in_view"),
    registers<&detail_for_distance, At::Eax, At::Eax, At::Edx, At::Edi, At::Stack, At::Stack>(0x44fbb0, "zge::detail_for_distance"),
    registers<&draw_sector, At::None, At::Stack, At::Stack, At::Stack, At::Eax>(0x4aa430, "zge::draw_sector"),
    function<&draw_sector_in_view>(0x4aa7d0, "zge::draw_sector_in_view"),
    function<&draw_everywhere>(0x4a9f80, "zge::draw_everywhere"),
    function<&draw_level>(0x4aa800, "zge::draw_level"),
};
constexpr port::Binding kTurns[] = {
    function<&angle_of_cosine>(0x410a70, "zge::angle_of_cosine"),
    function<&invert>(0x41c160, "zge::Quaternion.invert"),
    function<&turn_part>(0x41c230, "zge::turn_part"),
    function<&turn_between>(0x41c4a0, "zge::turn_between"),
    function<&turn_towards>(0x41cb50, "zge::turn_towards"),
};
constexpr port::Binding kLoaders[] = {
    method<plain<&XmlLoader::read_all>>(0x422830, "zge::XmlLoader.read_all"),
    method<plain<&XmlScopes::read>>(0x4228c0, "zge::XmlScopes.read"),
    method<plain<&XmlScopes::read>>(0x4e2c10, "zge::XmlScopes.read_thunk"),
    method<plain<&XmlScopes::add>>(0x422910, "zge::XmlScopes.add"),
    method<&remove_scope>(0x422940, "zge::XmlScopes.remove"),
    method<plain<&XmlScopes::find>>(0x422970, "zge::XmlScopes.find"),
};
constexpr port::Binding kLevel[] = {
    method<plain<&TaskList::create>>(0x442210, "zge::TaskList.create"),
    method<plain<&TaskList::destroy>>(0x442260, "zge::TaskList.destroy"),
    method<plain<&TaskList::add>>(0x4422a0, "zge::TaskList.add"),
    method<plain<&TaskList::remove>>(0x4422f0, "zge::TaskList.remove"),
    method<plain<&TaskList::run>>(0x442340, "zge::TaskList.run"),
    function<&find_zone_of_object>(0x442390, "zge::find_zone_of_object"),
    registers<&create_level, At::Eax, At::Eax, At::Stack>(0x442a20, "zge::create_level"),
    registers<&measure, At::None, At::Esi>(0x442690, "zge::measure"),
    function<&take_out_of_sector>(0x4427f0, "zge::take_out_of_sector"),
    registers<&put_back_into_sectors, At::Eax, At::Edi>(0x4428c0, "zge::put_back_into_sectors"),
    registers<&remove_level, At::Eax, At::Eax>(0x442b70, "zge::remove_level"),
    registers<&enlarge_level, At::None, At::Eax, At::Stack>(0x442ca0, "zge::enlarge_level"),
    function<&finish_level>(0x442e70, "zge::finish_level"),
    function<&visit_sectors_in_view>(0x442f00, "zge::visit_sectors_in_view"),
    function<&start_level_parts>(0x442550, "zge::start_level_parts"),
    function<&end_level_parts>(0x4425e0, "zge::end_level_parts"),
    function<&start_everywhere>(0x4aa8c0, "zge::start_everywhere"),
    function<&end_everywhere>(0x4aa920, "zge::end_everywhere"),
    function<&drawn_before>(0x4aa2d0, "zge::drawn_before"),
    registers<&sort_everywhere, At::None, At::Ecx>(0x4aa3d0, "zge::sort_everywhere"),
    registers<&add_everywhere, At::None, At::Esi>(0x4aa220, "zge::add_everywhere"),
    registers<&remove_everywhere, At::None, At::Edi>(0x4aa290, "zge::remove_everywhere"),
    function<&set_sector_size>(0x442e30, "zge::set_sector_size"),
    function<&visit_geometries>(0x443050, "zge::visit_geometries"),
    function<pick<int(VisitItem, void*)>(&visit_objects)>(0x4430d0, "zge::visit_graphic_objects"),
    function<&level_box>(0x443160, "zge::level_box"),
    registers<&remove_geometry, At::None, At::Edx>(0x443170, "zge::remove_geometry"),
    function<&find_geometry>(0x4431b0, "zge::find_geometry"),
    registers<&add_to_level, At::None, At::Eax>(0x443240, "zge::add_to_level"),
    registers<&remove_from_level, At::None, At::Eax>(0x4432b0, "zge::remove_from_level"),
    registers<&find_graphic_object, At::Eax, At::Ecx, At::Edx, At::Stack>(0x443330, "zge::find_graphic_object"),
    function<&count_object>(0x443300, "zge::count_object_of_name"),
};
constexpr port::Binding kLevelFiles[] = {
    registers<&make_room_for_materials, At::None, At::Edi, At::Ebx>(0x446370, "zge::make_room_for_materials"),
    function<&release_materials_of_level>(0x4463f0, "zge::release_materials_of_level"),
    function<&read_level>(0x446600, "zge::read_level"),
    function<&release_geometry_of>(0x446690, "zge::release_geometry_of"),
    function<&read_model>(0x4466b0, "zge::read_model_chunk"),
    function<&read_level_header>(0x446750, "zge::read_level_header"),
    function<&read_other_file>(0x446850, "zge::read_other_file_chunk"),
    function<&read_material_list>(0x446870, "zge::read_material_list"),
    function<&read_material_count>(0x4468c0, "zge::read_material_count"),
    function<&read_material_numbers>(0x446920, "zge::read_material_numbers"),
    function<&note_material>(0x446b70, "zge::note_material"),
    function<&read_materials_of_mesh>(0x446b90, "zge::read_materials_of_mesh"),
    function<&read_bone_names_of_mesh>(0x446ce0, "zge::read_bone_names_of_mesh"),
    function<&note_texture>(0x446f10, "zge::note_texture"),
    function<&read_packed>(0x446f60, "zge::read_packed_chunk"),
    function<&read_object_values>(0x446f80, "zge::read_object_values"),
    function<&read_object>(0x447010, "zge::read_object"),
    function<&start_level_files>(0x4488d0, "zge::start_level_files"),
    registers<&read_buffer, At::Eax, At::Eax>(0x448b80, "zge::read_buffer"),
};
constexpr port::Binding kRenderer[] = {
    function<&release_all_thrown>(0x421e80, "zge::release_all_thrown"),
    function<&release_thrown>(0x4229e0, "zge::release_thrown"),
    only_new_callers(function<&create_frame_lists>(0x4229a0, "zge::create_frame_lists")),
    function<&start_renderer>(0x422b00, "zge::start_renderer"),
    function<&start_device>(0x420430, "zge::start_device"),
    function<&set_screen_mode>(0x420920, "zge::set_screen_mode"),
    function<&end_device>(0x420b80, "zge::end_device"),
    function<&update_listed_materials>(0x420c10, "zge::update_listed_materials"),
    function<&draw_scene_lists>(0x420c50, "zge::draw_scene_lists"),
    registers<&draw_camera_picture, At::Eax, At::Eax, At::Stack, At::Stack, At::Stack, At::Stack>(0x420fc0, "zge::draw_camera_picture"),
    function<&draw_single_picture>(0x421930, "zge::draw_single_picture"),
    function<&draw_everything>(0x421a30, "zge::draw_everything"),
    function<&save_screenshot>(0x4aa970, "zge::save_screenshot"),
    function<&end_renderer>(0x422c80, "zge::end_renderer"),
    function<&clock_time>(0x422ef0, "zge::clock_time"),
    function<&set_picture>(0x422f00, "zge::set_picture"),
    function<&show_frame>(0x422f30, "zge::show_frame"),
};

void watch_light(const guest::Call& c, bool after) {    // see light_updated()
    static thread_local bool turned = false;
    const auto& o = guest::ref<SceneObject>(c.args[0]);
    if (!after) {
        const Pose* const pose = main_pose(&o);
        turned = guest::ref<TargetPlace>(o.own_data).turned || (pose && pose->changed & BonePose::Turned);
    } else if (turned) port::garbage(&light_of(&o)->direction, 12);
}
} // namespace
std::vector<std::span<const port::Binding>> light_bindings() {
    port::watch(0x460ed0, &watch_light);
    return {kLights, kAttached, kGrid, kRenderer, kPassed, kView, kTurns, kLoaders, kLevel, kLevelFiles};
}
} // namespace xmn::zge
