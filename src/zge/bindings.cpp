#include "zge/bindings.h"
#include "zge/text.h"

namespace xmn::zge {
namespace {
using port::function;

constexpr port::Binding kText[] = {
    function<&copy_text>(0x4074e0, "zge::copy_text"),
    function<&copy_part>(0x407500, "zge::copy_part"),
    function<&append_text>(0x407530, "zge::append_text"),
    function<&text_length>(0x407570, "zge::text_length"),
    function<&name_hash>(0x407690, "zge::name_hash"),
};
} // namespace
std::vector<std::span<const port::Binding>> bindings() {
    std::vector<std::span<const port::Binding>> all{kText};
    for (const auto& tables : {base_bindings(), entity_bindings(), start_bindings(), xml_bindings(), animation_bindings(), file_bindings(), frame_bindings(), component_bindings(), director_bindings(), light_bindings(), engine_bindings(), physics_bindings(), zone_bindings(), model_bindings(), object_bindings(), geometry_bindings(), emitter_bindings(), material_bindings(), shader_bindings(), xbox_material_bindings(), d3dx_bindings(), texture_bindings(), drawable_bindings(), scene_bindings(), sound_bindings(), effect_order_bindings(), property_bindings(), path_bindings(), library_bindings(), loading_bindings(), token_bindings(), octree_bindings(), cloth_bindings()}) all.insert(all.end(), tables.begin(), tables.end());
    return all;
}
} // namespace xmn::zge
