#include "movement/bindings.h"
#include "movement/containers.h"
#include "movement/proxy.h"
#include "movement/states.h"
#include "zge/bind.h"

namespace xmn::movement {
namespace {
using port::function;
using port::method;
using zge::plain;

constexpr port::Binding kProxy[] = {
    method<&set_defaults>(0x4fcb00, "movement::set_defaults"),
    method<plain<&Proxy::make_surface>>(0x70f850, "movement::Proxy::make_surface"),
    method<plain<&Proxy::move_planes>>(0x70f720, "movement::Proxy::move_planes"),
    method<plain<&Proxy::difference>>(0x70fa70, "movement::Proxy::difference"),
    method<plain<&Proxy::place>>(0x70fb80, "movement::Proxy::place"),
    method<plain<&Proxy::set_place>>(0x70fb90, "movement::Proxy::set_place"),
    method<plain<&Proxy::get_speed>>(0x70fbb0, "movement::Proxy::get_speed"),
    method<plain<&Proxy::set_speed>>(0x70fbc0, "movement::Proxy::set_speed"),
    method<plain<&Proxy::get>>(0x70fbe0, "movement::Proxy::get"),
    method<plain<&Proxy::set>>(0x70fd00, "movement::Proxy::set"),
    port::registers<&Proxy::add_wall, port::At::Eax, port::At::Eax, port::At::Edi>(0x70fef0, "movement::Proxy::add_wall"),
    method<plain<&Proxy::stop_early>>(0x710010, "movement::Proxy::stop_early"),
    method<plain<&Proxy::find_plane>>(0x710100, "movement::Proxy::find_plane"),
    method<plain<&Proxy::push_bodies>>(0x710160, "movement::Proxy::push_bodies"),
    method<plain<&Proxy::remove_listener>>(0x710630, "movement::Proxy::remove_listener"),
    method<plain<&Proxy::add_listener>>(0x710680, "movement::Proxy::add_listener"),
    method<&Proxy::forget_body>(0x7106c0, "movement::Proxy::forget_body"),
    method<&Proxy::forget_phantom>(0x710a10, "movement::Proxy::forget_phantom"),
    method<plain<&Proxy::construct>>(0x710e40, "movement::Proxy::construct"),
    method<plain<&Proxy::destruct>>(0x710ef0, "movement::Proxy::destruct"),
    method<plain<&Proxy::slide>>(0x711090, "movement::Proxy::slide"),
    method<plain<&Proxy::find_touched>>(0x711ac0, "movement::Proxy::find_touched"),
    method<plain<&Proxy::find_support_with>>(0x711b80, "movement::Proxy::find_support_with"),
    method<plain<&Proxy::update_planes>>(0x7123b0, "movement::Proxy::update_planes"),
    method<plain<&Proxy::find_support>>(0x712b10, "movement::Proxy::find_support"),
    function<plain<&Solver::choose_speed>>(0x773ab0, "movement::Solver::choose_speed"),
    function<&solve>(0x773f10, "movement::solve"),
};
constexpr port::Binding kStates[] = {
    function<&mass_of_sphere>(0x712b90, "movement::mass_of_sphere"),
    method<plain<&Context::construct>>(0x7165a0, "movement::Context::construct"),
    method<plain<&Context::change>>(0x7165d0, "movement::Context::change"),
    method<plain<&Context::update>>(0x716620, "movement::Context::update"),
    method<plain<&Context::destroy>>(0x716670, "movement::Context::destroy"),
    method<plain<&JumpingState::construct>>(0x716be0, "movement::JumpingState::construct"),
    method<&set_number>(0x716c00, "movement::set_number"),
    method<plain<&InAirState::construct>>(0x716c10, "movement::InAirState::construct"),
    method<plain<&States::construct>>(0x716e30, "movement::States::construct"),
    method<plain<&States::destruct>>(0x716e70, "movement::States::destruct"),
    method<plain<&States::set>>(0x716ec0, "movement::States::set"),
    method<plain<&States::get>>(0x716f10, "movement::States::get"),
    method<plain<&States::destroy>>(0x716f20, "movement::States::destroy"),
    method<plain<&OnGroundState::construct>>(0x716f50, "movement::OnGroundState::construct"),
};
constexpr port::Binding kContainers[] = {
    method<plain<&NameMap::first>>(0x6d2760, "movement::NameMap::first"),
    method<plain<&NameMap::value>>(0x6d2780, "movement::NameMap::value"),
    method<plain<&NameMap::set>>(0x6d27a0, "movement::NameMap::set"),
    method<plain<&NameMap::find>>(0x6d2850, "movement::NameMap::find"),
    method<plain<&NameMap::remove>>(0x6d28d0, "movement::NameMap::remove"),
    method<plain<&NameMap::construct>>(0x6d29a0, "movement::NameMap::construct"),
    method<plain<&NameMap::free>>(0x6d29e0, "movement::NameMap::free"),
    method<plain<&NameMap::resize>>(0x6d2a00, "movement::NameMap::resize"),
    method<plain<&ObjectMap::first>>(0x6d2aa0, "movement::ObjectMap::first"),
    method<plain<&ObjectMap::value>>(0x6d2ac0, "movement::ObjectMap::value"),
    method<plain<&ObjectMap::next>>(0x6d2ae0, "movement::ObjectMap::next"),
    method<plain<&ObjectMap::has>>(0x6d2b80, "movement::ObjectMap::has"),
    method<plain<&ObjectMap::construct>>(0x6d2ba0, "movement::ObjectMap::construct"),
    method<plain<&ObjectMap::free>>(0x6d2bf0, "movement::ObjectMap::free"),
    method<plain<&ObjectMap::set>>(0x6d2c10, "movement::ObjectMap::set"),
    method<plain<&ObjectMap::find>>(0x6d2c90, "movement::ObjectMap::find"),
    method<plain<&ObjectMap::get>>(0x6d2cd0, "movement::ObjectMap::get"),
    method<plain<&ObjectMap::remove>>(0x6d2d30, "movement::ObjectMap::remove"),
    method<plain<&ObjectMap::resize>>(0x6d2df0, "movement::ObjectMap::resize"),
    method<plain<&LayerFilter::touch>>(0x6d6200, "movement::LayerFilter::touch"),
    method<&ray_touches>(0x6d6270, "movement::ray_touches"),
    method<plain<&LayerFilter::allow>>(0x6d62a0, "movement::LayerFilter::allow"),
    method<plain<&LayerFilter::forbid>>(0x6d62e0, "movement::LayerFilter::forbid"),
    method<plain<&LayerFilter::construct>>(0x6d6330, "movement::LayerFilter::construct"),
};
}
std::vector<std::span<const port::Binding>> bindings() { return {kProxy, kStates, kContainers}; }
} // namespace xmn::movement
