// Drawing the objects of a scene.
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/scene_objects.h"

namespace xmn::zge {
namespace {
using port::function;
constexpr port::Binding kObjects[] = {
    function<&draw_ice>(0x470aa0, "zge::draw_ice"),
    function<&draw_iceman>(0x471270, "zge::draw_iceman"),
    function<&draw_shadow_of>(0x471300, "zge::draw_shadow_of"),
    function<&draw_waving_object>(0x471630, "zge::draw_waving_object"),
    function<&draw_mixed_object>(0x471a10, "zge::draw_mixed_object"),
    function<&draw_object>(0x472090, "zge::draw_object"),
    function<&by_material>(0x472870, "zge::by_material"),
    function<&sort_groups>(0x472ab0, "zge::sort_groups"),
    function<&draw_sorted_kinds>(0x4730b0, "zge::draw_sorted_kinds"),
    function<&draw_sorted_groups>(0x4733c0, "zge::draw_sorted_groups"),
    function<&add_lights_to_key>(0x475610, "zge::add_lights_to_key"),
    function<&add_material_to_key>(0x475720, "zge::add_material_to_key"),
};
} // namespace
std::vector<std::span<const port::Binding>> scene_bindings() { return {kObjects}; }
} // namespace xmn::zge
