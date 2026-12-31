// Animations and the poses they make.
#include "zge/animation_player.h"
#include "zge/bind.h"
#include "zge/bindings.h"

namespace xmn::zge {
void drop_requests(AnimatedObject*, const AnimationLayer*);
void drop_overlays(AnimatedObject*);
void* level_memory(uint32_t bytes);
void delete_playing(Pose*, Playing*, Playing* newer);
namespace {
using port::At;
using port::function;
using port::method;
using port::registers;

uint32_t sample_rotation(Quaternion* to, RotationCache* cache, const RotationTrack* track, uint32_t from, int32_t time) { return sample(to, cache, track, from, int16_t(time)); }
void identity(Quaternion* to) { *to = {0, 0, 0, 1}; }
int nearly_identity(const Quaternion* q) { return is_identity(*q); }
Quaternion* product(Quaternion* to, const Quaternion* a, const Quaternion* b) { *to = multiply(*a, *b); return to; }
int set_main_speed(SceneObject* o, float speed) { return set_speed(o, speed, Pose::kMain); }
int make_still(SceneObject* o) { return set_still(o, 1); }
int let_move(SceneObject* o) { return set_still(o, 0); }
void rotate_vector(Vector* to, const Quaternion* q, const Vector* from) { rotate(to, *q, *from); }
void around(Quaternion* to, const Vector* axis, int16_t angle) { *to = quaternion_around(*axis, angle); }

constexpr port::Binding kAnimation[] = {
    method<plain<&Entity::remove_component>>(0x413a10, "zge::Entity.remove_component"),
    registers<&tell_hooks, At::None, At::Edi>(0x413a60, "zge::tell_load_hooks"),
    function<&end_loading>(0x413a90, "zge::end_loading"),
    registers<&sample_rotation, At::Eax, At::Ecx, At::Edx, At::Stack, At::Stack, At::Stack>(0x413d60, "zge::sample_rotation"),
    registers<pick<uint32_t(Vector*, const PositionTrack*, uint32_t, float)>(&sample), At::Eax, At::Edi, At::Edx, At::Ecx, At::Stack>(0x414640, "zge::sample_position"),
    function<pick<int(float*, const ChannelTrack*, uint32_t, float)>(&sample)>(0x414ae0, "zge::sample_channel"),
    function<&create_pose>(0x417500, "zge::create_pose"),
    function<&add_pose>(0x417850, "zge::add_pose"),
    function<&restart_poses>(0x4178a0, "zge::restart_poses"),
    only_new_callers(registers<&level_memory, At::Eax, At::Eax>(0x413ba0, "zge::level_memory")),
    only_new_callers(registers<&delete_playing, At::None, At::Stack, At::Esi, At::Ebx>(0x413cc0, "zge::delete_playing")),
    function<&delete_poses>(0x417a20, "zge::delete_poses"),
    function<pick<uint32_t(SceneObject*, Pose*, Animation*, float)>(&play)>(0x417bf0, "zge::play"),
    registers<&play_blended, At::Eax, At::Ecx, At::Eax, At::Stack, At::Stack, At::Stack>(0x417fc0, "zge::play_blended"),
    registers<&stop_all, At::None, At::Edi>(0x4183c0, "zge::stop_all"),
    function<&reset>(0x418400, "zge::Pose.reset"),
    function<&step>(0x418540, "zge::Pose.step"),
    function<pick<void(LoadHook*)>(&add)>(0x41a410, "zge::add_load_hook"),
    function<pick<void(LoadHook*)>(&remove)>(0x41a440, "zge::remove_load_hook"),
    function<&event_set>(0x41a480, "zge::event_set"),
    function<&find_pose>(0x41a490, "zge::find_pose"),
    function<pick<BonePose*(Pose*, uint32_t)>(&find_bone)>(0x41a4b0, "zge::Pose.find_bone"),
    function<&set_turn>(0x41a4e0, "zge::BonePose.set_turn"),
    function<&set_place>(0x41a520, "zge::BonePose.set_place"),
    function<&set_scale>(0x41a550, "zge::BonePose.set_scale"),
    function<pick<void(Animation*)>(&destroy)>(0x41a580, "zge::Animation.destroy"),
    function<&create_bone_pairs>(0x41a7e0, "zge::create_bone_pairs"),
    function<&toggle_event_handler>(0x41ae10, "zge::toggle_event_handler"),
    function<&event_number>(0x41ae30, "zge::event_number"),
    function<&mark_changed>(0x41ae60, "zge::mark_changed"),
    function<&event_field>(0x41aea0, "zge::event_field"),
    function<&event_name>(0x41aee0, "zge::event_name"),
    registers<&set_listener, At::None, At::Ecx, At::Edx, At::Stack>(0x41aef0, "zge::set_listener"),
    function<&duration>(0x41af20, "zge::Animation.duration"),
    registers<pick<float(const Pose*)>(&newest_duration), At::Xmm0, At::Eax>(0x41afb0, "zge::newest_duration"),
    function<&mix>(0x41aff0, "zge::Pose.mix"),
    function<&add_to>(0x41b2d0, "zge::Pose.add_to"),
    function<&mix_poses>(0x41b650, "zge::mix_poses"),
    function<&shift_times>(0x41b6c0, "zge::Pose.shift_times"),
    function<&find_tracks>(0x41b700, "zge::find_tracks"),
    function<&sample_turn>(0x41b780, "zge::sample_turn"),
    function<&sample_place>(0x41b7c0, "zge::sample_place"),
    function<&bone_count>(0x41b7f0, "zge::bone_count"),
    function<&set_mode>(0x41b810, "zge::set_pose_mode"),
    function<&bone_name>(0x41b840, "zge::bone_name"),
    function<pick<BonePose*(SceneObject*, uint32_t)>(&find_bone)>(0x40df60, "zge::find_bone"),
    function<&set_bone_weight>(0x41b870, "zge::set_bone_weight"),
    function<&release_step>(0x41b8c0, "zge::PoseStep.release"),
    function<pick<void(SceneObject*, PoseStep*)>(&run)>(0x41b8e0, "zge::PoseStep.run"),
    function<&add_step>(0x41b920, "zge::add_pose_step"),
    function<&identity>(0x41bb70, "zge::Quaternion.identity"),
    registers<&nearly_identity, At::Eax, At::Eax>(0x41bba0, "zge::Quaternion.is_identity"),
    function<&product>(0x41bc50, "zge::Quaternion.multiply"),
    function<&around>(0x41bd60, "zge::quaternion_around"),
};

int update_visited(AnimatedObject* a, const float* seconds) { return a->outside ? 1 : update(a, *seconds); }
int start_of_main(SceneObject* o, float* to) { return start_of_last(o, to, Pose::kMain); }

constexpr port::Binding kPlayers[] = {
    only_new_callers(function<&drop_requests>(0x402d50, "zge::drop_requests")),
    function<&remove_requests>(0x402e30, "zge::remove_requests"),
    registers<&remove_layers, At::None, At::Esi>(0x402f70, "zge::remove_layers"),
    function<&new_animation>(0x413c30, "zge::new_animation"),
    function<&new_track>(0x413c80, "zge::new_track"),
    registers<&new_playing, At::Eax, At::Esi>(0x417ba0, "zge::new_playing"),
    only_new_callers(registers<&drop_overlays, At::None, At::Ebx>(0x402ef0, "zge::drop_overlays")),
    function<pick<void(AnimatedObject*)>(&remove)>(0x4011e0, "zge::AnimatedObject.remove"),
    function<&end_players>(0x4013d0, "zge::end_players"),
    function<&close_libraries>(0x4014b0, "zge::close_libraries"),
    function<&update_all_animations>(0x4014e0, "zge::update_all_animations"),
    function<&remove_all_animations>(0x401530, "zge::remove_all_animations"),
    function<&close_library>(0x4016d0, "zge::close_library"),
    function<pick<Animation*(const char*)>(&find_animation)>(0x401790, "zge::find_animation_by_name"),
    function<pick<Animation*(uint32_t)>(&find_animation)>(0x4017b0, "zge::find_animation"),
    registers<&set_speed, At::Eax, At::Stack, At::Stack, At::Edi>(0x401800, "zge::set_pose_speed"),
    function<&set_main_speed>(0x401850, "zge::set_speed"),
    function<&speed>(0x401870, "zge::speed"),
    function<pick<int(SceneObject*)>(&has_ended)>(0x4018d0, "zge::has_ended"),
    function<pick<int(SceneObject*, uint32_t)>(&has_ended)>(0x401930, "zge::has_pose_ended"),
    function<&ends_within>(0x401990, "zge::ends_within"),
    function<&play_main>(0x401b10, "zge::play_animation"),
    function<pick<int(SceneObject*, uint32_t, Animation*, float, uint32_t, addr, void*)>(&play)>(0x401b40, "zge::play_animation_on"),
    function<&is_animated>(0x401f30, "zge::is_animated"),
    function<&stop_animations>(0x401f50, "zge::stop_animations"),
    function<&tell_channel>(0x401fd0, "zge::tell_channel_listener"),
    function<&tell_event>(0x401f80, "zge::tell_event_listener"),
    function<&newest_run_of>(0x4033b0, "zge::newest_run_of"),
    function<&time_of>(0x402020, "zge::time_of"),
    function<&set_time>(0x402070, "zge::set_time"),
    function<&start_of_main>(0x4020c0, "zge::start_of_main"),
    registers<&start_of_last, At::Eax, At::Stack, At::Edi, At::Esi>(0x4020e0, "zge::start_of_last"),
    function<&finish_animation>(0x402130, "zge::finish_animation"),
    function<&make_still>(0x402810, "zge::make_still"),
    function<&let_move>(0x402840, "zge::let_move"),
    function<&step_done>(0x402870, "zge::step_done"),
    function<pick<int(AnimatedObject*, float)>(&update)>(0x402ab0, "zge::AnimatedObject.update"),
    function<&update_visited>(0x402cf0, "zge::AnimatedObject.update_visited"),
    function<&update_animations>(0x402d20, "zge::update_animations"),
    function<&request_done>(0x403020, "zge::request_done"),
    function<&add_channel_listener>(0x4030a0, "zge::add_channel_listener"),
    function<&remove_channel_listener>(0x403130, "zge::remove_channel_listener"),
    function<pick<float(SceneObject*)>(&newest_duration)>(0x403290, "zge::newest_duration_of"),
    function<&last_animation>(0x403330, "zge::last_animation"),
    function<&last_run>(0x403370, "zge::last_run"),
    function<&time_left>(0x4033f0, "zge::time_left"),
    function<&start_somewhere>(0x403450, "zge::start_somewhere"),
    function<&nudge>(0x403570, "zge::nudge"),
    function<&create_library>(0x4035f0, "zge::create_library"),
    function<&rotate_vector>(0x41c810, "zge::rotate"),
};
} // namespace
std::vector<std::span<const port::Binding>> animation_bindings() { return {kAnimation, kPlayers}; }
} // namespace xmn::zge
