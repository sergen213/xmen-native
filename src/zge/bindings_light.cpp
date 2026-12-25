// Lights, attached objects, the grid of the level, start of the renderer.
#include "zge/animation.h"
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/level_grid.h"
#include "zge/light.h"
#include "zge/renderer.h"

namespace xmn::zge {
struct LightSearch;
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
uint32_t attached_name(SceneObject*);
int attached_updated(SceneObject*);
namespace {
using port::At;
using port::function;
using port::registers;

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
    function<&attach_if_there>(0x4660d0, "zge::attach_if_there"),
};
constexpr port::Binding kGrid[] = {
    registers<&visit_sectors_of, At::Eax, At::Ecx, At::Edi, At::Ebx>(0x443010, "zge::visit_sectors"),
    registers<pick<int(const Quaternion*, const Box*)>(&is_inside), At::Eax, At::Eax, At::Esi>(0x475db0, "zge::is_box_inside"),
    registers<pick<int(const Quaternion*, const Vector*)>(&is_inside), At::Eax, At::Eax, At::Edx>(0x475e50, "zge::is_inside"),
    registers<&create_sector, At::Eax, At::Edi, At::Stack, At::Stack, At::Stack>(0x475ef0, "zge::create_sector"),
    registers<&create_sectors, At::Eax, At::Edi>(0x476120, "zge::create_sectors"),
    function<&destroy_sector>(0x476170, "zge::destroy_sector"),
    registers<&sectors_of, At::None, At::Ecx, At::Edx>(0x4761e0, "zge::sectors_of"),
    function<pick<void(GraphicObject*, uint32_t, const SectorRange*)>(&put_into_sectors)>(0x476310, "zge::put_object_into"),
    registers<pick<void(GraphicObject*, uint32_t)>(&put_into_sectors), At::None, At::Esi, At::Stack>(0x476490, "zge::put_object_into_sectors"),
    function<pick<void(Light*, uint32_t)>(&put_into_sectors)>(0x476550, "zge::put_light_into_sectors"),
    function<&visit_sectors_in>(0x4768c0, "zge::visit_sectors_in"),
    registers<&visit_lights, At::Eax, At::Esi, At::Edi, At::Ebx>(0x476980, "zge::visit_lights"),
    function<&find_zones_of_sectors>(0x4769e0, "zge::find_zones_of_sectors"),
    registers<&zone_of, At::Eax, At::Eax, At::Stack>(0x477af0, "zge::zone_of"),
    registers<&open_zone, At::None, At::Eax, At::Edx, At::Stack>(0x477c50, "zge::open_zone"),
    registers<&look_from, At::Eax, At::Eax, At::Edx, At::Edi>(0x477ce0, "zge::look_from"),
};
constexpr port::Binding kRenderer[] = {
    function<&release_all_thrown>(0x421e80, "zge::release_all_thrown"),
    function<&release_thrown>(0x4229e0, "zge::release_thrown"),
    function<&start_renderer>(0x422b00, "zge::start_renderer"),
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
        turned = guest::ref<TargetPlace>(o.unknown_44).turned || (pose && pose->changed & BonePose::Turned);
    } else if (turned) port::garbage(&light_of(&o)->direction, 12);
}
} // namespace
std::vector<std::span<const port::Binding>> light_bindings() {
    port::watch(0x460ed0, &watch_light);
    return {kLights, kAttached, kGrid, kRenderer};
}
} // namespace xmn::zge
