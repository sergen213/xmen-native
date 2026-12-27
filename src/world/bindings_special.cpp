#include "world/bindings.h"
#include "world/bosses.h"
#include "world/character_states.h"
#include "world/special_enemies.h"
#include "world/turret.h"

namespace xmn::world {
namespace {
using port::function;
using port::method;
constexpr port::Binding kStates[] = {
    method<&CharacterState::move_in_air>(0x52b340, "world::CharacterState::move_in_air"),
    method<&CharacterState::construct_in_air>(0x52b3b0, "world::CharacterState::construct_in_air"),
    method<&CharacterState::destroy>(0x52b3d0, "world::CharacterState::destroy"),
    method<&CharacterState::move_on_ground>(0x52b400, "world::CharacterState::move_on_ground"),
    method<&CharacterState::construct_on_ground>(0x52b570, "world::CharacterState::construct_on_ground"),
};
constexpr port::Binding kEnemies[] = {
    method<&damage_sabretooth>(0x53f6b0, "world::damage_sabretooth"),
    method<&ask_sabretooth>(0x53f700, "world::ask_sabretooth"),
    function<&create_sabretooth>(0x53f840, "world::create_sabretooth"),
    method<&destroy_sabretooth>(0x53f870, "world::destroy_sabretooth"),
    method<&slow_motion_of_sabretooth>(0x53f8e0, "world::slow_motion_of_sabretooth"),
    function<&release_blend>(0x54a480, "world::release_blend"),
    method<&GiantSentinel::update>(0x54a490, "world::GiantSentinel::update"),
    method<&GiantSentinel::hurt>(0x54a540, "world::GiantSentinel::hurt"),
    method<&GiantSentinel::destroy_listener>(0x54a550, "world::GiantSentinel::destroy_listener"),
    method<&GiantSentinel::destruct>(0x54a570, "world::GiantSentinel::destruct"),
    method<&GiantSentinel::type>(0x54a5e0, "world::GiantSentinel::type"),
    method<&GiantSentinel::is_on_radar>(0x54a640, "world::GiantSentinel::is_on_radar"),
    function<&set_body_group>(0x54a670, "world::set_body_group"),
    function<&blend_upper_body>(0x54a6b0, "world::blend_upper_body"),
    function<&blend_hit>(0x54a740, "world::blend_hit"),
    function<&is_sentinel_part>(0x54a7d0, "world::is_sentinel_part"),
    method<&GiantSentinel::part_was_hit>(0x54a820, "world::GiantSentinel::part_was_hit"),
    method<&GiantSentinel::tell_part_was_hit>(0x54aa90, "world::GiantSentinel::tell_part_was_hit"),
    method<&GiantSentinel::destroy>(0x54aaa0, "world::GiantSentinel::destroy"),
    method<&GiantSentinel::arm>(0x54aac0, "world::GiantSentinel::arm"),
    method<&GiantSentinel::set_up>(0x54ab80, "world::GiantSentinel::set_up"),
    method<&GiantSentinel::construct>(0x54ad30, "world::GiantSentinel::construct"),
    function<&GiantSentinel::create>(0x54adc0, "world::GiantSentinel::create"),
    method<&SilverSamurai::type>(0x54ae00, "world::SilverSamurai::type"),
    method<&SilverSamurai::become_untouchable>(0x54ae10, "world::SilverSamurai::become_untouchable"),
    method<&SilverSamurai::construct>(0x54aec0, "world::SilverSamurai::construct"),
    method<&SilverSamurai::destroy>(0x54afb0, "world::SilverSamurai::destroy"),
    method<&SilverSamurai::message>(0x54b020, "world::SilverSamurai::message"),
    method<&SilverSamurai::hurt>(0x54b060, "world::SilverSamurai::hurt"),
    method<&SilverSamurai::react>(0x54b0a0, "world::SilverSamurai::react"),
    method<&SilverSamurai::end_charge>(0x54b130, "world::SilverSamurai::end_charge"),
    function<&SilverSamurai::pool_event>(0x54b190, "world::SilverSamurai::pool_event"),
    function<&SilverSamurai::create>(0x54b250, "world::SilverSamurai::create"),
    method<&SilverSamurai::update>(0x54b280, "world::SilverSamurai::update"),
    method<&SilverSamurai::set_state>(0x54b2b0, "world::SilverSamurai::set_state"),
    method<&FireSerpent::type>(0x54b520, "world::FireSerpent::type"),
    method<&FireSerpent::message>(0x54b530, "world::FireSerpent::message"),
    method<&FireSerpent::set_state>(0x54b5c0, "world::FireSerpent::set_state"),
    method<&FireSerpent::construct>(0x54b640, "world::FireSerpent::construct"),
    method<&FireSerpent::destroy>(0x54b880, "world::FireSerpent::destroy"),
    method<&FireSerpent::update_shake>(0x54b8f0, "world::FireSerpent::update_shake"),
    method<&FireSerpent::update_state>(0x54bbc0, "world::FireSerpent::update_state"),
    function<&FireSerpent::create>(0x54bca0, "world::FireSerpent::create"),
    method<&FireSerpent::update>(0x54bcd0, "world::FireSerpent::update"),
    method<&FireSerpent::react>(0x54bde0, "world::FireSerpent::react"),
};
constexpr port::Binding kTurrets[] = {
    method<&RotationMotionHandler::turn>(0x54be90, "world::RotationMotionHandler::turn"),
    method<&RotationMotionHandler::yaw_by>(0x54c110, "world::RotationMotionHandler::yaw_by"),
    method<&RotationMotionHandler::pitch_by>(0x54c1c0, "world::RotationMotionHandler::pitch_by"),
    method<&RotationMotionHandler::yaw_to>(0x54c8d0, "world::RotationMotionHandler::yaw_to"),
    method<&RotationMotionHandler::pitch_to>(0x54c900, "world::RotationMotionHandler::pitch_to"),
    method<&Turret::kind>(0x54c940, "world::Turret::kind"),
    method<&Turret::next_point>(0x54c970, "world::Turret::next_point"),
    method<&Turret::enable>(0x54caa0, "world::Turret::enable"),
    method<&Turret::rate>(0x54cb40, "world::Turret::rate"),
    method<&Turret::shooting_time>(0x54cb70, "world::Turret::shooting_time"),
    method<&Turret::resting_time>(0x54cba0, "world::Turret::resting_time"),
    method<&Turret::waiting_time>(0x54cbd0, "world::Turret::waiting_time"),
    method<&Turret::aim_point>(0x54cc00, "world::Turret::aim_point"),
    function<&is_turret_part>(0x54cd40, "world::is_turret_part"),
    method<&Turret::step>(0x54cd60, "world::Turret::step"),
    method<&Turret::construct>(0x54d550, "world::Turret::construct"),
    method<&Turret::type>(0x54d970, "world::Turret::type"),
    method<&Turret::destruct>(0x54d9a0, "world::Turret::destruct"),
    function<&Turret::create>(0x54da40, "world::Turret::create"),
    method<&Turret::destroy>(0x54df40, "world::Turret::destroy"),
    method<&Turret::message>(0x54df60, "world::Turret::message"),
    method<&TurretAttack::begin>(0x54e1c0, "world::TurretAttack::begin"),
    method<&TurretAttack::end>(0x54e230, "world::TurretAttack::end"),
    method<&TurretAttack::construct_projectile>(0x54e2f0, "world::TurretAttack::construct_projectile"),
    method<&TurretAttack::shoot>(0x54e360, "world::TurretAttack::shoot"),
    method<&TurretAttack::update_projectile>(0x54e460, "world::TurretAttack::update_projectile"),
};
} // namespace
std::vector<std::span<const port::Binding>> special_bindings() { return {kStates, kEnemies, kTurrets}; }
} // namespace xmn::world
