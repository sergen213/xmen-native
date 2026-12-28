// Property sets and scene points.
#include "zge/bindings.h"
#include "zge/properties.h"

namespace xmn::zge {
namespace {
using port::function;

constexpr port::Binding kPropertySets[] = {
    function<&property>(0x434910, "zge::property"),
    function<&kind_of_properties>(0x434930, "zge::kind_of_properties"),
    function<&properties_numbered>(0x434940, "zge::properties_numbered"),
    function<&has_property>(0x434990, "zge::has_property"),
    function<&set_flag_byte>(0x4349b0, "zge::set_flag_byte"),
    function<&flag_property>(0x4349d0, "zge::flag_property"),
    function<&whole_property>(0x4349e0, "zge::whole_property"),
    function<&set_number_property>(0x4349f0, "zge::set_number_property"),
    function<&number_property>(0x434a00, "zge::number_property"),
    function<&color_property>(0x434a20, "zge::color_property"),
    function<&place_property>(0x434a40, "zge::place_property"),
    function<&text_property>(0x434a70, "zge::text_property"),
};
constexpr port::Binding kScenePoints[] = {
    function<&create_scene_point_pools>(0x434aa0, "zge::create_scene_point_pools"),
    function<&read_scene_point>(0x434af0, "zge::read_scene_point"),
    function<&read_scene_data>(0x434ca0, "zge::read_scene_data"),
    function<&start_scene_points>(0x434d90, "zge::start_scene_points"),
    function<&end_scene_points>(0x434e40, "zge::end_scene_points"),
    function<&forget_scene_points>(0x434f20, "zge::forget_scene_points"),
    function<&find_place>(0x435070, "zge::find_place"),
    function<&place_of_name>(0x4350d0, "zge::place_of_name"),
    function<&collect_objects>(0x435160, "zge::collect_objects"),
    function<&forget_objects>(0x435230, "zge::forget_objects"),
};
} // namespace

std::vector<std::span<const port::Binding>> property_bindings() { return {kPropertySets, kScenePoints}; }
} // namespace xmn::zge
