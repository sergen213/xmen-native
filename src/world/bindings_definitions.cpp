// The files that describe the kinds of enemies and weapons.
#include "world/bindings.h"
#include "world/definitions.h"

namespace xmn::world {
namespace {
using port::function;
using port::method;
bool enter_section_of(Definitions*, zge::XmlDocument* xml, const char* root, const char* section) { return enter_section(xml, root, section); }
uint32_t projectile_number_of(Definitions*, const char* name) { return projectile_number(name); }
constexpr port::Binding kDefinitions[] = {
    method<&director_named>(0x50ee30, "world::director_named"),
    method<&first_director>(0x50ee70, "world::first_director"),
    method<&next_director>(0x50ee90, "world::next_director"),
    method<&setting_named>(0x50ef10, "world::setting_named"),
    method<&enter_section_of>(0x50ef50, "world::enter_section"),
    method<&projectile_number_of>(0x50efc0, "world::projectile_number"),
    method<&add_asset>(0x50f0f0, "world::add_asset"),
    method<&construct_definitions>(0x50f9a0, "world::construct_definitions"),
    function<&create_definitions>(0x50fa30, "world::create_definitions"),
    method<&load_animations>(0x50fa60, "world::load_animations"),
    method<&load_weapon>(0x50fc20, "world::load_weapon"),
    method<&destruct_weapon>(0x511be0, "world::destruct_weapon"),
    method<&add_weapon>(0x511c80, "world::add_weapon"),
    method<&construct_definition>(0x511ce0, "world::construct_definition"),
    method<&destruct_definition>(0x511ec0, "world::destruct_definition"),
    method<&weapon_named>(0x511fc0, "world::weapon_named"),
    method<&add_definition>(0x512090, "world::add_definition"),
    method<&definition_named>(0x5120f0, "world::definition_named"),
    method<&load_definition>(0x512340, "world::load_definition"),
    method<&destruct_definitions>(0x516740, "world::destruct_definitions"),
    method<&find_definition>(0x516950, "world::find_definition"),
    function<&destroy_definitions>(0x516960, "world::destroy_definitions"),
    function<&target_choice>(0x519a60, "world::target_choice"),
    function<&target_order>(0x519be0, "world::target_order"),
};
} // namespace
std::vector<std::span<const port::Binding>> definition_bindings() { return {kDefinitions}; }
} // namespace xmn::world
