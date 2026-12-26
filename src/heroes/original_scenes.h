#pragma once
// What scenes call and use of the original.
#include "heroes/original.h"
#include "heroes/scenes.h"

namespace xmn::heroes::original {
inline constexpr addr kSceneTable = 0x7cd734, kSceneListenerTable = 0x7cd728, kFreeSceneTable = 0x7cd7ac, kFreeSceneListenerTable = 0x7cd79c, kReferenceSceneTable = 0x7cd82c, kReferenceSceneListenerTable = 0x7cd81c;
inline constexpr addr kNoListenerTable = 0x7cc8d4, kSceneEventTable = 0x7ab2c8;
inline constexpr addr kSceneCount = 0x8d7fb0, kObjectsMade = 0x8d7fb4, kObjectsPresent = 0x8d7fb8, kNewestScene = 0x8d7fbc, kSceneMode = 0x8bdd3c, kBossKinds = 0x82ef54, kFindBoss = 0x5e5420;
inline constexpr addr kScenePool = 0x8d7fc0, kFreeScenePool = 0x8d7fe4, kReferenceScenePool = 0x8d8008;
inline constexpr addr kAdvanceEventTable = 0x7cd950, kAdvanceEventPool = 0x8d8098, kIdleEventTable = 0x7cd960, kIdleEventPool = 0x8d80bc, kDisableEventTable = 0x7cd970, kDisableEventPool = 0x8d80e0, kEnableEventTable = 0x7cd980, kEnableEventPool = 0x8d8104;
inline constexpr addr kSelectEventTable = 0x7cd9f8, kSelectEventPool = 0x8d8128, kBlurStartTable = 0x7cda74, kBlurStartPool = 0x8d814c, kBlurStopTable = 0x7cda84, kBlurStopPool = 0x8d8170, kShakeEventTable = 0x7cdae0, kShakeEventPool = 0x8d8194, kSplineEventTable = 0x7cdaf0, kSplineEventPool = 0x8d81b8;
inline constexpr addr kApplyDamageTable = 0x7cdbf4, kApplyDamagePool = 0x8d8224, kAddRuleTable = 0x7cdc04, kAddRulePool = 0x8d8248, kResetRulesTable = 0x7cdc24, kResetRulesPool = 0x8d8290, kAddThresholdTable = 0x7cdc34, kAddThresholdPool = 0x8d82b4, kResetThresholdsTable = 0x7cdc44, kResetThresholdsPool = 0x8d82d8;
inline constexpr addr kSoundEventTable = 0x7cdd48, kSoundEventPool = 0x8d82fc;
inline constexpr addr kSelectTexts[] = {0x7fb378, 0x7fb370, 0x7f9460, 0x7fc278, 0x7cda48, 0x7cda3c, 0x7cda30, 0x7cda24, 0x7cda14, 0x7cda04}; // event, frame, library, director to director4, probability to probability3
inline constexpr addr kTypeText = 0x7fa5e4, kSourceText = 0x7cdc58, kStopsText = 0x7cdd54, kEmptyText = 0x7f7c8a, kTextFormat = 0x7f9468, kCloneFormat = 0x7cd704, kAnimObjText = 0x7ad07c, kEngineTextTable = 0x7abf68;

// Elements of one size; the free ones form a list.
inline constexpr auto fill_scene_pool = method<void(addr)>(0x409850);
inline void* take_from_scene_pool(addr pool) {
    addr& free = guest::ref<addr>(pool + 0x20);
    if (!free) fill_scene_pool(pool);
    const addr e = free;
    free = guest::ref<addr>(e);
    return guest::ptr<uint8_t>(e);
}
inline void return_to_scene_pool(addr pool, void* element_) {
    addr& free = guest::ref<addr>(pool + 0x20);
    const addr e = guest::to_guest(element_);
    guest::ref<addr>(e) = free;
    free = e;
}
inline constexpr auto construct_scene = method<void(SceneInstance*, const void*, uint32_t)>(0x43b440);
inline constexpr auto destroy_scene = method<void(SceneInstance*)>(0x43b560), pause_scene = method<void(SceneInstance*)>(0x43dd30), continue_scene = method<void(SceneInstance*)>(0x43dd60);
inline constexpr auto start_scene_track = method<void(SceneInstance*, const SceneTrack*)>(0x43bea0);
inline constexpr auto make_cursor_array = plain<addr(uint32_t)>(0x403b40);
inline constexpr auto remove_at = plain<void(CursorArray*, int32_t)>(0x404050);
inline constexpr auto remove_at_cursor = plain<void(CursorArray*)>(0x4040a0);
inline constexpr auto entity_of_model = plain<addr(uint32_t)>(0x4128c0);
inline constexpr auto find_by_name = plain<Entity*(uint32_t)>(0x505d00);
inline constexpr auto make_empty_model = plain<uint32_t()>(0x466070);
inline constexpr auto destroy_model = plain<void(uint32_t)>(0x40cc90);
inline constexpr auto place_model = plain<void(uint32_t, const Matrix*)>(0x40cf30);
inline constexpr auto find_scene_sound = plain<uint32_t(uint32_t)>(0x44ea60);
inline constexpr auto allocate_scene_sound = plain<void*(uint32_t)>(0x44ddc0);
inline constexpr auto make_scene_sound = method<uint32_t(void*, uint32_t)>(0x43b2a0);
inline constexpr auto find_model = plain<uint32_t(uint32_t, uint32_t, uint32_t)>(0x40d750);
inline constexpr auto find_in_files = plain<uint32_t(uint32_t)>(0x42d580), make_from_files = plain<uint32_t(uint32_t)>(0x4dfa50);
inline constexpr auto combine_figure = plain<addr(addr, addr)>(0x441200);
inline constexpr auto copy_bones = plain<addr(addr)>(0x440c70);
inline constexpr auto release_bones = plain<void(addr)>(0x440c10), release_figure = plain<void(addr)>(0x441340), start_figure = plain<void(addr)>(0x441810);
inline constexpr auto model_of_figure = plain<uint32_t(addr, uint32_t)>(0x4632d0);
inline constexpr auto parts_of_figure = plain<addr(uint32_t)>(0x4dfb50);
inline constexpr auto copy_model = plain<uint32_t(uint32_t, uint32_t)>(0x40ceb0);
inline constexpr auto find_mesh = plain<addr(uint32_t)>(0x4431b0);
inline constexpr auto use_mesh = plain<addr(addr, uint32_t)>(0x42d8f0);
inline constexpr auto model_of_mesh = plain<uint32_t(addr, uint32_t)>(0x458500);
inline constexpr auto find_model_file = plain<uint32_t(uint32_t, uint32_t)>(0x431ab0);
inline constexpr auto unknown_457670 = plain<void(addr, uint32_t, uint32_t)>(0x457670);
inline constexpr auto find_figure = plain<addr(uint32_t)>(0x440d30), skin_of_figure = plain<addr(uint32_t)>(0x440da0), properties_of_figure = plain<addr(uint32_t)>(0x440db0);
inline constexpr auto kind_of_properties = plain<uint32_t(uint32_t)>(0x434930);
inline constexpr auto name_of_model = plain<addr(uint32_t)>(0x40d5d0);
inline constexpr auto copy_part_of_text = plain<void(char*, addr, uint32_t)>(0x407520);
inline constexpr auto find_character = plain<char*(char*, uint32_t)>(0x407590);
inline constexpr auto print_text = plain<void(char*, addr, addr)>(0x4075f0);
inline constexpr auto print_clone = plain<void(char*, addr, uint32_t, uint32_t, uint32_t)>(0x4075f0);
inline constexpr auto add_object = method<uint32_t(addr, uint32_t, const char*, void*, int32_t)>(0x41df40);
inline constexpr auto remove_object = method<void(addr, Entity*)>(0x41dfb0);
inline constexpr auto request_scene_picture = method<void(PictureRequest*, uint32_t, uint32_t)>(0x43b140);

// Events
inline constexpr auto find_scene_library = plain<addr(uint32_t)>(0x409ae0);
inline constexpr auto find_in_library = method<uint32_t(addr, uint32_t)>(0x4790d0);
inline constexpr auto start_blur = plain<void(uint32_t)>(0x5a46b0);
inline constexpr auto stop_blur = plain<void(float)>(0x5a46d0);
inline constexpr auto find_spline = plain<uint32_t(uint32_t)>(0x438f20);
inline constexpr auto switch_splines = plain<void(void*, uint32_t, uint32_t)>(0x4f8c90);
inline constexpr auto health_state_of = plain<HealthState*(uint32_t)>(0x4cf250);
inline constexpr auto make_tracker = method<void(addr)>(0x60b0d0), destroy_tracker = method<void(addr)>(0x60b100);
inline constexpr auto follow_with_sound = method<void(addr, Entity*)>(0x60aed0);
inline constexpr auto play_scene_sound = method<void(addr, Voice*, const Vector*, uint32_t, uint32_t, uint32_t, uint32_t)>(0x4f85d0);
inline constexpr auto is_slot_playing = method<bool(addr)>(0x60a240);
inline constexpr auto stop_stream_with_scene = plain<void(uint32_t, uint32_t)>(0x468790);
inline constexpr auto read_number = plain<void(uint32_t, const char*, float, float*, uint32_t)>(0x40a9c0);
inline constexpr auto read_number_at = plain<void(uint32_t, addr, float, uint32_t*, uint32_t)>(0x40a9c0);
inline constexpr auto read_name = plain<void(uint32_t, const char*, uint32_t, uint32_t*, uint32_t)>(0x40a8c0);
inline constexpr auto read_name_at = plain<void(uint32_t, addr, uint32_t, uint32_t*, uint32_t)>(0x40a8c0);
inline constexpr auto read_whole = plain<void(uint32_t, const char*, int32_t, uint32_t*)>(0x40a670);
template <class T> inline constexpr auto make_text = method<void(T*, addr)>(0x430160);
template <class T> inline constexpr auto set_text = method<void(T*, const T*)>(0x430230);
template <class T> inline constexpr auto attribute_text = method<const T*(uint32_t, T*, addr)>(0x4081e0);
inline constexpr auto damage_source_of_text = plain<uint32_t(const char*)>(0x4cf2c0), damage_kind_of_text = plain<uint32_t(const char*)>(0x4cf280);
} // namespace xmn::heroes::original
