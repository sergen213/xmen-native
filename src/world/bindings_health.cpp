#include "world/bindings.h"
#include "world/health_pools.h"

namespace xmn::world {
namespace {
using port::function;
using port::method;
constexpr port::Binding kHealth[] = {
    method<&make_filter>(0x4ceae0, "world::make_filter"),
    method<&HealthPools::find_like>(0x4cebf0, "world::HealthPools::find_like"),
    method<&HealthPools::remove_filter>(0x4cedf0, "world::HealthPools::remove_filter"),
    method<&HealthPools::find_filter>(0x4ceb60, "world::HealthPools::find_filter"),
    method<&HealthPools::append_filter>(0x4cec70, "world::HealthPools::append_filter"),
    method<&HealthPools::use_pool>(0x4cecb0, "world::HealthPools::use_pool"),
    method<&HealthPools::set_change>(0x4cecf0, "world::HealthPools::set_change"),
    method<&HealthPools::add_filter_for>(0x4ced10, "world::HealthPools::add_filter_for"),
    method<&HealthPools::add_filter>(0x4cedd0, "world::HealthPools::add_filter"),
    method<&HealthPools::clear_filters>(0x4cee90, "world::HealthPools::clear_filters"),
    method<&HealthPools::add_limit>(0x4ceea0, "world::HealthPools::add_limit"),
    method<&HealthPools::clear_limits>(0x4cef50, "world::HealthPools::clear_limits"),
    method<&HealthPools::phase_of>(0x4cef70, "world::HealthPools::phase_of"),
    method<&HealthPools::set_phase>(0x4cef80, "world::HealthPools::set_phase"),
    method<&HealthPools::is_protected>(0x4cf020, "world::HealthPools::is_protected"),
    method<&HealthPools::protect>(0x4cf040, "world::HealthPools::protect"),
    method<&HealthPools::is_active>(0x4cf070, "world::HealthPools::is_active"),
    method<&HealthPools::is_used>(0x4cf090, "world::HealthPools::is_used"),
    method<&HealthPools::update>(0x4cf0c0, "world::HealthPools::update"),
    method<&HealthPools::beaten>(0x4cf190, "world::HealthPools::beaten"),
    method<&HealthPools::listen>(0x4cf1e0, "world::HealthPools::listen"),
    function<&register_pools>(0x4cf220, "world::register_pools"),
    function<&registered_pools>(0x4cf250, "world::registered_pools"),
    function<&damage_type_named>(0x4cf280, "world::damage_type_named"),
    function<&damage_source_named>(0x4cf2c0, "world::damage_source_named"),
    function<&name_hit_effect>(0x4cf300, "world::name_hit_effect"),
    method<&HealthPools::remove_hit_listener>(0x4cf390, "world::HealthPools::remove_hit_listener"),
    method<&HealthPools::tell_hit>(0x4cf3e0, "world::HealthPools::tell_hit"),
    method<&HealthPools::add_filter_of>(0x4cf430, "world::HealthPools::add_filter_of"),
    method<&HealthPools::hurt>(0x4cf4c0, "world::HealthPools::hurt"),
    method<&HealthPools::changed>(0x4cf560, "world::HealthPools::changed"),
    method<&HealthPools::set_now>(0x4cf6a0, "world::HealthPools::set_now"),
    method<&HealthPools::set_most>(0x4cf6f0, "world::HealthPools::set_most"),
    method<&HealthPools::changed_amount>(0x4cf730, "world::HealthPools::changed_amount"),
    function<&create_hit_effect>(0x4cf800, "world::create_hit_effect"),
    function<&read_damage_filter>(0x4cf8f0, "world::read_damage_filter"),
    method<&HealthPools::add_hit_listener>(0x4cfa00, "world::HealthPools::add_hit_listener"),
    method<&HealthPools::set_pool>(0x4cfa70, "world::HealthPools::set_pool"),
    method<&HealthPools::filter>(0x4cfb60, "world::HealthPools::filter"),
    method<&HealthPools::lose>(0x4cfd90, "world::HealthPools::lose"),
    method<&HealthPools::set_kind>(0x4cfde0, "world::HealthPools::set_kind"),
    function<&read_phases>(0x4cff90, "world::read_phases"),
    function<&read_pool_listener>(0x4d0090, "world::read_pool_listener"),
    method<&HealthPools::set_pool_of>(0x4d0160, "world::HealthPools::set_pool_of"),
    method<&HealthPools::change_pool>(0x4d0230, "world::HealthPools::change_pool"),
    function<&read_health_pool>(0x4d02e0, "world::read_health_pool"),
    method<&HealthPools::construct>(0x4d0460, "world::HealthPools::construct"),
    method<&HealthPools::destruct>(0x4d0620, "world::HealthPools::destruct"),
};
}
std::vector<std::span<const port::Binding>> health_bindings() { return {kHealth}; }
} // namespace xmn::world
