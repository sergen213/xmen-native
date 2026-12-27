#include "movement/bindings.h"
#include "movement/proxy.h"
#include "movement/rotations.h"
#include "movement/states.h"
#include "zge/bind.h"

namespace xmn::movement {
namespace {
using port::function;
using port::method;
using zge::pick;
using zge::plain;

constexpr port::Binding kRotations[] = {
    method<&normalize>(0x4f4ee0, "movement::normalize"),
    method<pick<void(Quaternion*, const Quaternion*, const Quaternion*)>(&multiply)>(0x4f4f60, "movement::multiply_turns"),
    method<&axis_of>(0x4f5010, "movement::axis_of"),
    method<&turn_around>(0x70c490, "movement::turn_around"),
    method<&turn_of>(0x70c4d0, "movement::turn_of"),
    method<&turn_between>(0x70c5f0, "movement::turn_between"),
    method<&is_turn>(0x70c750, "movement::is_turn"),
    method<&is_finite>(0x70c7d0, "movement::is_finite"),
    method<pick<void(Vector*, const Matrix*, const Vector*)>(&place)>(0x70c810, "movement::place"),
    method<&place_back>(0x70c880, "movement::place_back"),
    method<pick<void(Vector*, const BonePlace*, const Vector*)>(&place)>(0x70c8f0, "movement::place_with_bone"),
    method<&rotate_back>(0x70ca70, "movement::rotate_back"),
    method<&rotate>(0x70cad0, "movement::rotate"),
    method<&set_turn>(0x70cb30, "movement::set_turn"),
    method<&copy_to>(0x70cc10, "movement::copy_to"),
    method<&copy_from>(0x70cc80, "movement::copy_from"),
    method<&same>(0x70ccf0, "movement::same"),
    method<&invert>(0x70cde0, "movement::invert"),
    method<pick<void(Matrix*, const Matrix*, const Matrix*)>(&multiply)>(0x70ce60, "movement::multiply"),
    method<&multiply_back>(0x70cf10, "movement::multiply_back"),
    method<plain<&BonePlace::set>>(0x70cff0, "movement::BonePlace::set"),
    method<plain<&BonePlace::get>>(0x70d030, "movement::BonePlace::get"),
    method<plain<&BonePlace::same>>(0x70d060, "movement::BonePlace::same"),
    method<plain<&BonePlace::split>>(0x70d300, "movement::BonePlace::split"),
    method<plain<&BonePlace::invert>>(0x70d380, "movement::BonePlace::invert"),
    method<plain<&BonePlace::split_any>>(0x70d4f0, "movement::BonePlace::split_any"),
    method<plain<&BonePlace::multiply>>(0x70d520, "movement::BonePlace::multiply"),
    method<plain<&BonePlace::multiply_back>>(0x70d680, "movement::BonePlace::multiply_back"),
    function<&quick_arc_tangent>(0x70d6b0, "movement::quick_arc_tangent"),
    method<&difference>(0x70d750, "movement::difference"),
    function<&set_time>(0x70d820, "movement::set_time"),
    function<&move_centre>(0x70d840, "movement::move_centre"),
    method<&transpose>(0x70e940, "movement::transpose"),
    method<&set_transposed>(0x70e970, "movement::set_transposed"),
    method<&set_scaled>(0x70e9c0, "movement::set_scaled"),
    method<&same_axes>(0x70ea40, "movement::same_axes"),
    method<&invert_axes>(0x70ec60, "movement::invert_axes"),
    method<&add_axes>(0x70ede0, "movement::add_axes"),
    method<&multiply_axes>(0x70eed0, "movement::multiply_axes"),
    function<&split>(0x70f0f0, "movement::split"),
};
constexpr port::Binding kProxy[] = {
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
    function<&pull_body>(0x716850, "movement::pull_body"),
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
}
std::vector<std::span<const port::Binding>> bindings() { return {kRotations, kProxy, kStates}; }
} // namespace xmn::movement
