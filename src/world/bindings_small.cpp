// Small functions: answers of classes, calls that only go on to an object inside, and the rest of the smaller files.
#include "world/bindings.h"
#include "world/actions.h"
#include "world/behavior_tree.h"
#include "world/bosses.h"
#include "world/enemies.h"
#include "world/figure_cloth.h"
#include "zge/memory.h"
#include "world/engine_hooks.h"
#include "world/entity_life.h"
#include "world/figures.h"
#include "world/functions.h"
#include "world/health_pools.h"
#include "world/level_things.h"
#include "world/loaders.h"
#include "world/movement.h"
#include "world/rays.h"
#include "world/scene_events.h"
#include "world/physics_original.h"
#include "world/sound_marks.h"
#include "world/spline_camera.h"
#include "world/target.h"
#include "world/turret.h"
#include "world/view_fades.h"
#include "zge/animation_player.h"
#include "zge/director.h"
#include "zge/memory.h"
#include "zge/runtime_types.h"

namespace xmn::world {
namespace {
using port::function;
using port::method;
namespace old = original;

// The pools of health stand inside of an entity, behind other objects inside of it; `self` is one of those.
addr at(void* self, int32_t offset) { return guest::to_guest(self) + uint32_t(offset); }
template <addr At> uint32_t name_at(void*) { return guest::ref<uint32_t>(At); }
template <uint32_t Value> uint32_t constant(void*) { return Value; }
template <int32_t Offset> addr inside(void* self) { return at(self, Offset); }
template <int32_t Offset> uint32_t word_at(void* self) { return guest::ref<uint32_t>(at(self, Offset)); }
template <int32_t Offset, uint32_t Slot> uint32_t answer_of_owner(void* self) { return port::virtual_call<uint32_t>(guest::ptr(at(self, Offset)), Slot); }
template <int32_t Offset> float number_of_pool(void* self, uint32_t pool) { return guest::ref<float>(at(self, Offset) + pool * sizeof(HealthPools::Pool)); }
template <int32_t Offset> void add_hit_listener_inside(void* self, addr listener) { port::virtual_call<void>(guest::ptr(at(self, Offset)), 13, listener); }
template <int32_t Offset> void remove_hit_listener_inside(void* self, addr listener) { port::virtual_call<void>(guest::ptr(at(self, Offset)), 14, listener); }
bool no_with_parameter(void*, uint32_t) { return false; }
uint8_t byte_at_4(void* self) { return guest::ref<uint8_t>(at(self, 4)); }
uint16_t no_kind(void*) { return 0; }
float zero_for(void*, uint32_t) { return 0; }
void ignore_one(void*, uint32_t) {}
void ignore(void*) {}
uint32_t first_pool_is_empty(void* self) { return guest::ref<uint32_t>(at(self, 0x3c)) >> 31; }
void* as_targetable(void* self) { return zge::dynamic_cast_to(self, old::kTargetableType, old::kEntityType); }
void set_health(void* self, float health) { port::virtual_call<void>(guest::ptr(at(self, 0xa4)), 3, health, 0); }
void set_phase_inside(void* self, int32_t phase, uint32_t pool) { HealthPools::set_phase(guest::ptr<HealthPools>(at(self, 0xc)), phase, pool); }
void middle_of_owner(void* self, Vec* to) { port::virtual_call<void>(guest::ptr(at(self, -0x78)), 24, to); }
uint32_t place_of_owner(void* self, Vec* to) { return port::virtual_call<uint32_t>(guest::ptr(at(self, -0x80)), 31, to); }

uint32_t play_on_entity(AIEntity* e, zge::Animation* animation, float blend, uint32_t flags, addr stepped, void* context, uint32_t pose) {
    if (!e->call<uint32_t>(0)) return 0;
    return uint32_t(zge::play(guest::ptr<zge::SceneObject>(e->model()), pose, animation, blend, flags, stepped, context));
}
void animation_step(addr model, uint32_t unknown, uint32_t run, float time, AIEntity* e) {
    if (e) move_with_animation(e, model, unknown, run, time);
}
AIEntity* destroy_entity(AIEntity* e, uint32_t with_memory) {
    destruct_entity(e);
    if (with_memory & 1) zge::operator_delete(e);
    return e;
}
void destroy_with_director(AnimObject* o) {
    constexpr uint32_t kDirector = 0x94;
    if (addr& director = guest::ref<addr>(at(o, kDirector))) {
        old::release_object(director);
        director = 0;
    }
    port::virtual_call<void>(o, 7, 1);
}
void destroy_radar_mark(addr* mark) {
    *mark = old::kNoRadarMarkTable;
    Local<addr> self;
    *self = guest::to_guest(mark);
    remove_radar_mark(old::radar(), &*self);
}
// INFERENCE: what the hero may have at most now, against what he has at all.
uint32_t is_healthy(void* hero) {
    constexpr uint32_t kPools = 0x28, kWanted = 0xd8;
    void* const pools = guest::ptr(at(hero, kPools));
    const float& wanted = guest::ref<float>(at(hero, kWanted));
    const x87 most = port::virtual_call<x87>(pools, 2, 0);
    if (absolute(float(wanted - most)) < 0.00100000005f) return 1;
    return port::virtual_call<x87>(pools, 2, 0) < wanted;
}
void drop(addr object) {                                   // one reference to an object of the physics
    if (!guest::ref<uint16_t>(object + 4)) return;
    if (--guest::ref<int16_t>(object + 6) == 0) port::virtual_call<void>(guest::ptr(object), 0, 1);
}
void destruct_trigger_shape(addr* shape) {
    *shape = old::kTriggerShapeTable;
    drop(shape[4]);
    drop(shape[3]);
    *shape = old::kCharacterStateTable;                    // the one of the class below all others
}
addr* destroy_trigger_shape(addr* shape, uint32_t with_memory) {
    destruct_trigger_shape(shape);
    if (with_memory & 1) old::release_physics_block(guest::to_guest(shape), guest::ref<uint16_t>(at(shape, 4)), 0x24);
    return shape;
}

// +4 of the object is the list of running behaviours that is asked; the node's number is passed on.
BehaviorSettings* settings_of_member(const Ptr<RunningBehaviors>* member, int32_t node) { return settings_at(member[1].get(), node); }
constexpr port::Binding kSmall[] = {
    method<&ZoomCameraEvent::construct>(0x4cb200, "world::ZoomCameraEvent::construct"),
    function<&ZoomCameraEvent::read>(0x4cb2c0, "world::ZoomCameraEvent::read"),
    method<&destroy_event<ZoomCameraEvent>>(0x4cb420, "world::ZoomCameraEvent::destroy"),
    method<&zoom_camera>(0x4cb1c0, "world::zoom_camera"),
    function<&ViewAngle::zoom>(0x4cb6d0, "world::ViewAngle::zoom"),
    method<&FadeHeroEvent::construct>(0x4cb260, "world::FadeHeroEvent::construct"),
    function<&FadeHeroEvent::read>(0x4cb370, "world::FadeHeroEvent::read"),
    method<&destroy_event<FadeHeroEvent>>(0x4cb440, "world::FadeHeroEvent::destroy"),
    method<&Movement::place_at>(0x4cbf10, "world::Movement::place_at"),
    method<&SoundLoop::change>(0x4d22e0, "world::SoundLoop::change"),
    function<&hook_allocate>(0x4d7cc0, "world::hook_allocate"),
    function<&hook_allocate_aligned>(0x4d7ce0, "world::hook_allocate_aligned"),
    function<&hook_release>(0x4d7d00, "world::hook_release"),
    function<&hook_resize>(0x4d7d10, "world::hook_resize"),
    function<&hook_allocate_zeroed>(0x4d7d30, "world::hook_allocate_zeroed"),
    function<&install_memory_hooks>(0x4d7d50, "world::install_memory_hooks"),
    function<&begin_program>(0x4d7d90, "world::begin_program"),
    function<&choose_first_picture>(0x4d7e10, "world::choose_first_picture"),
    function<&finish_program>(0x4d7ee0, "world::finish_program"),
    function<&StepLog::add>(0x4d7f60, "world::StepLog::add"),
    function<&StepLog::start>(0x4d8100, "world::StepLog::start"),
    function<&StepLog::finish>(0x4d81a0, "world::StepLog::finish"),
    function<&load_marked_sounds>(0x4dc120, "world::load_marked_sounds"),
    function<&load_figure>(0x4df920, "world::load_figure"),
    function<&zge::find_script>(0x4df9b0, "world::find_effect"),
    function<&spawned_object>(0x4df9c0, "world::spawned_object"),
    function<&figure_of_object>(0x4dfa50, "world::figure_of_object"),
    function<&reset_figure>(0x4dfb70, "world::reset_figure"),
    function<&allocate_scope>(0x4e2b10, "world::allocate_scope"),
    method<&name_at<0x8c8e64>>(0x4eeb60, "world::EnemySpawner::class_name"),
    method<&name_at<0x8c8e80>>(0x4f0a60, "world::AnimLight::class_name"),
    method<&name_at<0x8c8e84>>(0x4f1040, "world::AnimObject::class_name"),
    method<&no_with_parameter>(0x4f4100, "world::no_with_parameter"),
    method<&byte_at_4>(0x4f45f0, "world::flag_of_blip"),
    method<&no_kind>(0x4f4600, "world::no_kind_of_blip"),
    method<&destroy_radar_mark>(0x4f4610, "world::destroy_radar_mark"),
    method<&name_at<0x8ca84c>>(0x4f4750, "world::Button::class_name"),
    method<&as_targetable>(0x4f4790, "world::entity_as_targetable"),
    method<&inside<0x90>>(0x4f47d0, "world::velocity_inside"),
    method<&middle_of_owner>(0x4f47f0, "world::middle_of_owner"),
    method<&answer_of_owner<-0x78, 28>>(0x4f4800, "world::is_visible_owner"),
    method<&number_of_pool<0x50>>(0x4f4820, "world::health_inside"),
    method<&number_of_pool<0x4c>>(0x4f4830, "world::most_health_inside"),
    method<&set_health>(0x4f4840, "world::set_health_inside"),
    method<&first_pool_is_empty>(0x4f4880, "world::first_pool_is_empty"),
    method<&add_hit_listener_inside<0x34>>(0x4f48b0, "world::add_hit_listener_inside"),
    method<&remove_hit_listener_inside<0x34>>(0x4f48c0, "world::remove_hit_listener_inside"),
    method<&inside<0x34>>(0x4f48e0, "world::pools_inside"),
    method<&word_at<0xa0>>(0x4f48f0, "world::Button::is_enabled"),
    function<&destroy_with_director>(0x4f4e70, "world::destroy_with_director"),
    method<&name_at<0x8ca854>>(0x4f57b0, "world::Curtain::class_name"),
    method<&zero_for>(0x4f57c0, "world::zero_for"),
    method<&name_at<0x8ca868>>(0x4f6480, "world::Destructible::class_name"),
    method<&name_at<0x8ca908>>(0x4f7b50, "world::DynamicObject::class_name"),
    method<&name_at<0x8ca944>>(0x4f8a70, "world::Emitter::class_name"),
    method<&name_at<0x8ca948>>(0x4f8b60, "world::SplineTrigger::class_name"),
    method<&ignore_one>(0x4f8c00, "world::ignore_one"),
    function<&end_spline_cameras>(0x4f8c10, "world::end_spline_cameras"),
    function<&follow_path_with_camera>(0x4f8c90, "world::follow_path_with_camera"),
    function<&Function::create_memory>(0x4f9380, "world::Function::create_memory"),
    function<&Function::destroy_memory>(0x4f93b0, "world::Function::destroy_memory"),
    method<&Function::receive>(0x4f93e0, "world::Function::receive"),
    method<&name_at<0x8ca958>>(0x4f9430, "world::Function::class_name"),
    function<&Function::create>(0x4f9440, "world::Function::create"),
    method<&Function::destroy>(0x4f94c0, "world::Function::destroy"),
    function<&Globals::destroy>(0x4fa150, "world::Globals::destroy"),
    method<&name_at<0x8ca964>>(0x4fa180, "world::Globals::class_name"),
    function<&Globals::create>(0x4fa190, "world::Globals::create"),
    function<&Globals::read>(0x4fa1d0, "world::Globals::read"),
    method<&name_at<0x8ca96c>>(0x4fa270, "world::Mobile::class_name"),
    method<&place_of_owner>(0x4fa2b0, "world::place_of_mobile"),
    method<&answer_of_owner<0xb4, 2>>(0x4fa770, "world::pools_are_beaten"),
    method<&name_at<0x8ca978>>(0x500410, "world::MobileSpawner::class_name"),
    method<&constant<0x7fb104>>(0x468fc0, "world::BrainEvent::class_name"),
    method<&constant<0x477e034>>(0x468fd0, "world::BrainEvent::class_number"),
    method<&constant<0x8ef8722>>(0x502970, "world::ObjectiveManager::class_name"),
    method<&name_at<0x8cb1f8>>(0x504210, "world::OutOfBoundsTrigger::class_name"),
    method<&name_at<0x8cb1fc>>(0x504a60, "world::Pickup::class_name"),
    method<&name_at<0x8cb200>>(0x504eb0, "world::PointSound::class_name"),
    method<&name_at<0x8cb208>>(0x505b70, "world::Relay::class_name"),
    method<&name_at<0x8cb210>>(0x505f80, "world::Sensor::class_name"),
    method<&name_at<0x8cb214>>(0x505fa0, "world::Alarm::class_name"),
    method<&destroy_trigger_shape>(0x509d10, "world::TriggerShape::destroy"),
    method<&destruct_trigger_shape>(0x509d40, "world::TriggerShape::destruct"),
    method<&name_at<0x8cb248>>(0x50ab80, "world::Trigger::class_name"),
    method<&name_at<0x8cb254>>(0x50b0c0, "world::DeathPlane::class_name"),
    method<&name_at<0x8cb258>>(0x50b2d0, "world::DoorTrigger::class_name"),
    method<&name_at<0x8cb25c>>(0x50bdf0, "world::HurtTrigger::class_name"),
    method<&name_at<0x8cb260>>(0x50bef0, "world::LevelTrigger::class_name"),
    method<&name_at<0x8cb264>>(0x50c0e0, "world::NotifyTrigger::class_name"),
    method<&name_at<0x8cb268>>(0x50c610, "world::TeleportTrigger::class_name"),
    function<&shared_target_list>(0x519c20, "world::shared_target_list"),
    method<&fill_target_list>(0x519c70, "world::fill_target_list"),
    function<&destroy_shared_targets>(0x519c90, "world::destroy_shared_targets"),
    method<&constant<0xeabb562>>(0x519dc0, "world::SeesHeroEvent::name"),
    method<&constant<0xcdafc02>>(0x519de0, "world::LosesHeroEvent::name"),
    method<&destroy_library_memory>(0x51c780, "world::destroy_library_memory"),
    function<&destroy_tree>(0x51f0f0, "world::destroy_tree"),
    method<&forget_behaviors>(0x51f130, "world::forget_behaviors"),
    function<&destroy_behavior_library>(0x51f250, "world::destroy_behavior_library"),
    function<&end_enemy_updates>(0x51f900, "world::end_enemy_updates"),
    method<&play_on_entity>(0x51fa80, "world::play_on_entity"),
    function<&update_enemy_poses>(0x521360, "world::update_enemy_poses"),
    function<&start_enemy_updates>(0x525180, "world::start_enemy_updates"),
    function<&animation_step>(0x529390, "world::animation_step"),
    method<&destroy_entity>(0x529f90, "world::AIEntity::destroy"),
    method<&EnemyArea::construct>(0x52b1f0, "world::EnemyArea::construct"),
    function<&create_enemy_areas>(0x52b280, "world::create_enemy_areas"),
    method<&add_enemy_area>(0x537130, "world::add_enemy_area"),
    method<&RayHits::construct>(0x52c180, "world::RayHits::construct"),
    method<&RayHits::destruct>(0x52c1f0, "world::RayHits::destruct"),
    method<&constant<0x632b485>>(0x5342d0, "world::DamageCompleteEvent::name"),
    method<&constant<0x959d08e>>(0x538900, "world::AttackCollisionEvent::name"),
    method<&may_be_targeted>(0x53e2f0, "world::may_multiman_be_targeted"),
    method<&entity_message>(0x53f5c0, "world::sabretooth_message"),
    method<&constant<0x40>>(0x548d90, "world::answer_40"),
    method<&end_entity>(0x54a470, "world::end_special_entity"),
    method<&entity_message>(0x54a530, "world::sentinel_message"),
    method<&Turret::prepare>(0x54da70, "world::Turret::prepare"),
    method<&add_hit_listener_inside<0xc>>(0x54f810, "world::add_hit_listener_of_destructible"),
    method<&remove_hit_listener_inside<0xc>>(0x54f820, "world::remove_hit_listener_of_destructible"),
    method<&set_phase_inside>(0x550120, "world::set_phase_of_destructible"),
    method<&number_of_pool<0x28>>(0x550150, "world::health_of_destructible"),
    method<&number_of_pool<0x24>>(0x550160, "world::most_health_of_destructible"),
    method<&inside<0xc>>(0x5558c0, "world::pools_inside_destructible"),
    method<&StateMachine::update>(0x561d90, "world::StateMachine::update_drone"),
    method<&ignore>(0x564780, "world::ignore"),
    method<&is_healthy>(0x567fc0, "world::is_healthy"),
};
// A number of an attack's settings that the file may leave out: its value, and behind it its type, 4 while there is one.
template <uint32_t Value> uint32_t number_at(const uint8_t* attack) { return (attack[Value + 4] & 7) == 4 ? *reinterpret_cast<const uint32_t*>(attack + Value) : 0; }
template <uint32_t Bytes> void* cleared(void* object) {
    zge::fill_bytes(object, 0, Bytes);
    return object;
}
template <uint32_t Bytes> void* cleared_with(void* object, uint32_t) { return cleared<Bytes>(object); } // the argument is not read
constexpr port::Binding kLeftovers[] = {
    method<&number_at<0x88>>(0x52fba0, "world::MeleeAttackAction::number_88"),
    method<&number_at<0x90>>(0x52fbc0, "world::MeleeAttackAction::number_90"),
    method<&cleared<0x14>>(0x52faa0, "world::clear_20_bytes"),
    method<&cleared_with<0x50>>(0x4ee640, "world::clear_80_bytes"),
    method<+[](void*) {}>(0x4cbee0, "world::destroy_nothing_of_movement"),
    method<+[](void*) {}>(0x4cad40, "world::destroy_nothing_of_program"),
    function<+[](uint32_t v) { return v; }>(0x4cde00, "world::same_number"),
    method<&settings_of_member>(0x51c080, "world::settings_of_member"),
    method<+[](Cloth* c) { return Cloth::construct(c); }>(0x4cad30, "world::construct_cloth_of_program"),
};
constexpr port::Binding kEvents[] = {
    method<&IceShaderEvent::construct>(0x5e8500, "world::IceShaderEvent::construct"),
    function<&IceShaderEvent::read>(0x5e8720, "world::IceShaderEvent::read"),
    method<&destroy_event<IceShaderEvent>>(0x5e88c0, "world::IceShaderEvent::destroy"),
    method<&FlushObjectivesEvent::construct>(0x5e88e0, "world::FlushObjectivesEvent::construct"),
    method<&FlushObjectivesEvent::fire>(0x5e8930, "world::FlushObjectivesEvent::fire"),
    function<&FlushObjectivesEvent::read>(0x5e8960, "world::FlushObjectivesEvent::read"),
    method<&destroy_event<FlushObjectivesEvent>>(0x5e89f0, "world::FlushObjectivesEvent::destroy"),
    method<&PlayCutSceneEvent::construct>(0x5e8a10, "world::PlayCutSceneEvent::construct"),
    method<&FadeCutSceneEvent::construct>(0x5e8ad0, "world::FadeCutSceneEvent::construct"),
    method<&PlayCutSceneEvent::fire>(0x5e8b30, "world::PlayCutSceneEvent::fire"),
    method<&FadeCutSceneEvent::fire>(0x5e8be0, "world::FadeCutSceneEvent::fire"),
    function<&PlayCutSceneEvent::read>(0x5e8c10, "world::PlayCutSceneEvent::read"),
    function<&FadeCutSceneEvent::read>(0x5e8d80, "world::FadeCutSceneEvent::read"),
    method<&destroy_event<PlayCutSceneEvent>>(0x5e8e20, "world::PlayCutSceneEvent::destroy"),
    method<&destroy_event<FadeCutSceneEvent>>(0x5e8e40, "world::FadeCutSceneEvent::destroy"),
    method<&SetSoundEvent::construct>(0x5e8e60, "world::SetSoundEvent::construct"),
    method<&SetSoundEvent::fire>(0x5e8f10, "world::SetSoundEvent::fire"),
    function<&SetSoundEvent::read>(0x5e9040, "world::SetSoundEvent::read"),
    method<&SetSoundEvent::destroy>(0x5e91a0, "world::SetSoundEvent::destroy"),
    method<&ColorInstructionEvent::fire>(0x5e9870, "world::ColorInstructionEvent::fire"),
    method<&ExecuteColorEvent::fire>(0x5e9880, "world::ExecuteColorEvent::fire"),
    method<&StopColorEvent::fire>(0x5e98a0, "world::StopColorEvent::fire"),
    method<&LockColorEvent::fire>(0x5e98d0, "world::LockColorEvent::fire"),
    method<&ColorSettingEvent::construct>(0x5e98f0, "world::ColorSettingEvent::construct"),
    method<&ColorSettingEvent::fire>(0x5e9960, "world::ColorSettingEvent::fire"),
    method<&ColorInstructionEvent::construct>(0x5e9a80, "world::ColorInstructionEvent::construct"),
    method<&StopColorEvent::construct>(0x5e9af0, "world::StopColorEvent::construct"),
    method<&LockColorEvent::construct>(0x5e9b50, "world::LockColorEvent::construct"),
    function<&ColorSettingEvent::read>(0x5e9bb0, "world::ColorSettingEvent::read"),
    function<&ColorInstructionEvent::read>(0x5e9d00, "world::ColorInstructionEvent::read"),
    function<&ExecuteColorEvent::read>(0x5e9e60, "world::ExecuteColorEvent::read"),
    function<&StopColorEvent::read>(0x5e9f30, "world::StopColorEvent::read"),
    function<&LockColorEvent::read>(0x5ea030, "world::LockColorEvent::read"),
    method<&destroy_event<ColorSettingEvent>>(0x5ea0d0, "world::ColorSettingEvent::destroy"),
    method<&destroy_event<ColorInstructionEvent>>(0x5ea0f0, "world::ColorInstructionEvent::destroy"),
    method<&destroy_event<ExecuteColorEvent>>(0x5ea110, "world::ExecuteColorEvent::destroy"),
    method<&destroy_event<StopColorEvent>>(0x5ea130, "world::StopColorEvent::destroy"),
    method<&destroy_event<LockColorEvent>>(0x5ea150, "world::LockColorEvent::destroy"),
    method<&SendMessageEvent::fire>(0x5ea170, "world::SendMessageEvent::fire"),
    method<&SendMessageEvent::construct>(0x5ea1b0, "world::SendMessageEvent::construct"),
    function<&SendMessageEvent::read>(0x5ea220, "world::SendMessageEvent::read"),
    method<&destroy_event<SendMessageEvent>>(0x5ea2f0, "world::SendMessageEvent::destroy"),
    method<&SetEmitEvent::construct>(0x4790f0, "world::SetEmitEvent::construct"),
    function<&set_emitters_of>(0x479160, "world::set_emitters_of"),
    method<&SetEmitEvent::set_emitters>(0x479270, "world::SetEmitEvent::set_emitters"),
    method<&SetVisibleEvent::construct>(0x4792a0, "world::SetVisibleEvent::construct"),
    function<&hide_part>(0x479310, "world::hide_part"),
    method<&SetVisibleEvent::set_visibility>(0x479420, "world::SetVisibleEvent::set_visibility"),
    method<&SetEmitEvent::fire>(0x5ea310, "world::SetEmitEvent::fire"),
    function<&SetEmitEvent::read>(0x5ea350, "world::SetEmitEvent::read"),
    method<&destroy_event<SetEmitEvent>>(0x5ea3e0, "world::SetEmitEvent::destroy"),
    method<&SetVisibleEvent::fire>(0x5ea400, "world::SetVisibleEvent::fire"),
    function<&SetVisibleEvent::read>(0x5ea450, "world::SetVisibleEvent::read"),
    method<&destroy_event<SetVisibleEvent>>(0x5ea500, "world::SetVisibleEvent::destroy"),
    method<&AnimObject::object_place>(0x4f10c0, "world::AnimObject::object_place"),
    method<&StateMachine::clear>(0x508110, "world::StateMachine::clear"),
};
}
std::vector<std::span<const port::Binding>> small_bindings() { return {kSmall, kEvents, kLeftovers}; }
} // namespace xmn::world
