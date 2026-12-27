#pragma once
// The sound library of the engine, from 0x463000 to 0x47f000: banks of samples, cues in them, voices that play, and buses that mix them.
#include "world/original.h"
#include "zge/containers.h"
#include "zge/xml_loader.h"

namespace xmn::world { struct SoundDefaults; struct TaskName; }
namespace xmn::world::original {
// ---- the library as a whole
inline constexpr auto open_sound_library = plain<int(void* settings)>(0x47a000);
inline constexpr auto start_mixer = plain<int()>(0x47b380);
inline constexpr auto start_voices = plain<int()>(0x463c40);
inline constexpr auto start_banks = plain<void()>(0x47cc20);
inline constexpr auto end_banks = plain<void()>(0x47ccb0);
inline constexpr auto end_voices = plain<void()>(0x463cd0);
inline constexpr auto end_mixer = plain<void()>(0x47b3c0);
inline constexpr auto close_sound_library = plain<void()>(0x47a320);
inline constexpr auto reset_sound_library = plain<void()>(0x47a4c0);
inline constexpr auto set_voice_memory = plain<void(addr take, addr give)>(0x466a80);
inline constexpr auto forget_voice_memory = plain<void()>(0x466bd0);
inline constexpr auto stop_all_voices = plain<void(int)>(0x464540);
inline constexpr auto update_buses = plain<void(float dt)>(0x479db0);
inline constexpr auto update_voices = plain<void(float dt)>(0x463ee0);
inline constexpr auto update_cues = plain<void(float dt)>(0x466bf0);
inline constexpr auto update_banks = plain<void()>(0x47cd20);
inline constexpr auto update_mixer = plain<void()>(0x47b3f0);
inline constexpr auto update_sound_library = plain<void()>(0x47a400);
inline constexpr auto sound_is_active = plain<uint8_t()>(0x465850);
inline constexpr auto doppler_factor = plain<x87()>(0x4653f0);

// ---- buses
struct Bus { float level; uint32_t unknown_04[4]; float fade_from, fade_to, fade_seconds, fade_time; };
static_assert(offsetof(Bus, fade_from) == 0x14);
inline constexpr auto master_bus = plain<addr()>(0x479c30);
inline constexpr auto find_bus = plain<Bus*(uint32_t name, addr within)>(0x479be0);
inline constexpr auto level_during_fade = plain<x87(const float* fade)>(0x479c40);
inline constexpr auto connect_buses = plain<void()>(0x479650);
inline constexpr auto forget_buses = plain<void()>(0x4799f0);
inline constexpr auto strength_of_buses = plain<x87(Ptr<Bus>* buses, uint32_t count)>(0x5ffb70);

// ---- banks and cues
inline constexpr auto open_bank = plain<int(const char* path, uint32_t with_samples, void* to)>(0x47e160);
inline constexpr auto close_bank = plain<void(uint32_t bank)>(0x47daf0);
inline constexpr auto start_cue = plain<uint32_t(uint32_t bank, uint32_t, uint32_t, uint32_t name, uint32_t flags)>(0x467aa0);
inline constexpr auto on_cue_change = plain<void(uint32_t cue, addr call, void* context)>(0x467f30);
inline constexpr auto visit_voices_of_cue = plain<void(uint32_t cue, addr visit, uint32_t argument)>(0x467f60);
inline constexpr auto number_in_bank = plain<uint32_t(uint32_t cue)>(0x467c20);
inline constexpr auto name_in_bank = plain<uint32_t(uint32_t number, uint32_t bank)>(0x47dc00);
inline constexpr auto set_voice_state = plain<void(uint32_t voice, uint32_t state)>(0x467fc0);
inline constexpr auto voice_has_ended = plain<int(uint32_t voice)>(0x4684e0);
inline constexpr auto voice_is_stopping = plain<int(uint32_t voice)>(0x4687b0);
inline constexpr auto fade_voice_out = plain<void(uint32_t voice, float seconds)>(0x4686d0);
inline constexpr auto stop_voice = plain<void(uint32_t voice)>(0x468460);
inline constexpr addr kCueChanged = 0x600640, kResumeVoice = 0x600680, kStopVoice = 0x6006d0;

// ---- parts of the game's own sound that are still original code

// ---- the game's own variables
inline constexpr addr kSoundHeap = 0x8d99c8;
inline constexpr auto create_heap = method<void(addr heap, addr from, addr to, addr name, uint32_t, uint32_t)>(0x40bd20);
inline constexpr auto end_heap = method<void(addr heap)>(0x40bd90);
inline constexpr port::Original<addr(addr heap, uint32_t bytes, uint32_t kind, addr name, uint32_t, uint32_t)> allocate_in_heap{"xmen", 0x40bdd0, port::Convention::Thiscall};
inline constexpr auto release_in_heap = method<void(addr heap, void*)>(0x40bf30);
inline addr& sound_memory() { return guest::ref<addr>(0x8d9a48); }
inline constexpr addr kAudioHeap = 0x7cfbb0, kSoundNew = 0x7cfbbc, kSoundAlloc = 0x7cfbd4;
inline constexpr addr kAllocateVoice = 0x5ff110, kReleaseVoice = 0x5ff120;
inline Ptr<zge::XmlScope>& sounds_scope() { return guest::ref<Ptr<zge::XmlScope>>(0x8d9c74); }
inline uint32_t& volumes_changed() { return guest::ref<uint32_t>(0x8d9c78); }
inline uint32_t& sounds_were_faded_in() { return guest::ref<uint32_t>(0x8d9c7c); }
inline float& sound_time() { return guest::ref<float>(0x8d9cd8); }
inline uint8_t& has_sound_library() { return guest::ref<uint8_t>(0x8d9cdc); }
inline float& audition_volume() { return guest::ref<float>(0x8d9cd4); }
inline float& audition_time() { return guest::ref<float>(0x82fd28); }
inline constexpr addr kAuditionSlot = 0x8d9d18, kAuditionSound = 0x8d9d20, kAcceptSound = 0x8d9d28, kBackSound = 0x8d9d30, kThirdSound = 0x8d9d38;
inline float& movie_level() { return guest::ref<float>(0x82fd20); }
inline uint8_t& plays_auditions() { return guest::ref<uint8_t>(0x82fd24); }
inline uint32_t material_name(uint8_t kind) { return guest::ref<uint32_t>(0x82fcc8 + kind * 4); }
inline constexpr addr kSoundsScopeTable = 0x7cfbf0, kBusScopeTable = 0x7cfbfc;
inline zge::Link& sound_files() { return guest::ref<zge::Link>(0x82fd9c); }
inline addr* sound_loaders() { return guest::ptr<addr>(0x8d9d40); }
inline addr& find_file_hook() { return guest::ref<addr>(0x4aaf5b4); }   // and its context behind it
inline constexpr addr kFindSoundFile = 0x600450;
inline constexpr addr kSoundLoaderTables[] = {0x7cfcb4, 0x7cfcc0, 0x7cfccc};
inline const char* language_directory(uint32_t language) { return guest::ref<Ptr<const char>>(0x82fd6c + language * 4).get(); }
inline zge::Link& all_ears() { return guest::ref<zge::Link>(0x82fe1c); }
// ---- ears
inline constexpr auto place_of_camera = plain<const Vec*(addr camera)>(0x40e410);
inline constexpr auto set_ears_velocity = plain<void(uint32_t ears, const Vec*)>(0x465770);
inline constexpr auto set_ears_place = plain<void(uint32_t ears, const Vec*)>(0x465600);
inline constexpr auto set_ears_axes = plain<void(uint32_t ears, const Matrix*)>(0x465750);
inline constexpr auto place_of_ears = plain<const Vec*(uint32_t ears)>(0x465740);
inline constexpr auto switch_ears = plain<void(uint32_t ears, uint32_t on)>(0x4657b0);
inline constexpr auto set_doppler_factor = plain<void(float)>(0x4653e0);
inline constexpr auto pause_all_voices = plain<void()>(0x463cf0);
inline uint32_t& phase_of_ears() { return guest::ref<uint32_t>(0x8d9d4c); }
inline uint32_t& steps_of_ears() { return guest::ref<uint32_t>(0x8d9d50); }
inline uint8_t& ears_fade_effects() { return guest::ref<uint8_t>(0x8d9d54); }
inline float& doppler_before_jump() { return guest::ref<float>(0x82fe24); }

// ---- music
inline constexpr uint32_t kMusics = 32;
inline constexpr addr kMusic = 0x8d9d98;
inline zge::Link& listed_music() { return guest::ref<zge::Link>(0x82fe68); }
inline zge::Link& free_music() { return guest::ref<zge::Link>(0x82fe70); }
inline uint32_t& playing_music() { return guest::ref<uint32_t>(0x8d9d6c); }
inline uint32_t& unknown_8d9d68() { return guest::ref<uint32_t>(0x8d9d68); }
inline uint32_t most_music() { return guest::ref<uint32_t>(0x82fe90); }
inline uint8_t music_returns() { return guest::ref<uint8_t>(0x82fe94); }

// ---- props and sources
inline zge::Link& found_props() { return guest::ref<zge::Link>(0x82fe98); }
inline zge::Link& waiting_props() { return guest::ref<zge::Link>(0x82fea0); }
inline zge::Link& playing_sources() { return guest::ref<zge::Link>(0x830644); }
inline zge::Link& resting_sources() { return guest::ref<zge::Link>(0x83064c); }
inline addr& current_source() { return guest::ref<addr>(0x8da7b4); }
inline addr& prop_scope() { return guest::ref<addr>(0x8da798); }
inline constexpr addr kPropScopeTable = 0x7cfd80, kPropLinkLabel = 0x7cfd60, kAllocatePropLink = 0x602c00, kReleaseHook = 0x4d7d00, kNoteGeometry = 0x602f20, kCreationCall = 0x82fea8;
inline constexpr auto name_of_sound = method<uint32_t(addr sound)>(0x60a260);
inline constexpr auto find_any_object = plain<addr(uint32_t name)>(0x42d580);
inline constexpr auto exchange_geometry_call = plain<addr(addr call)>(0x447660);
inline constexpr auto set_creation_call = plain<void(addr)>(0x42d8c0);
// ---- names, slots
inline Ptr<zge::PointerArray>& waiting_sounds() { return guest::ref<Ptr<zge::PointerArray>>(0x8da7a8); }
inline uint32_t& waiting_sound_count() { return guest::ref<uint32_t>(0x8da7ac); }
inline uint8_t& all_sounds_wait() { return guest::ref<uint8_t>(0x8da7b0); }
inline constexpr addr kSetupLabel = 0x7d016c, kLookUpAgain = 0x60ace0, kVoiceEnded = 0x60a2e0;
inline constexpr auto visit_waiting_sounds = plain<void(void* list, addr visit, uint32_t context)>(0x403ea0);
inline constexpr auto loaded_cue = plain<uint32_t(uint32_t bank, uint32_t name)>(0x47dc40);
inline constexpr auto any_cue = plain<uint32_t(uint32_t bank, uint32_t name)>(0x47dcf0);
inline constexpr auto loaded_sample = plain<uint32_t(uint32_t bank, uint32_t name)>(0x47dba0);
inline constexpr auto any_sample = plain<uint32_t(uint32_t bank, uint32_t name)>(0x47dca0);
inline constexpr auto loaded_stream = plain<uint32_t(uint32_t bank, uint32_t name)>(0x47db40);
inline constexpr auto any_stream = plain<uint32_t(uint32_t bank, uint32_t name)>(0x47dd30);
inline constexpr auto sound_in_bank = plain<uint32_t(uint32_t)>(0x47e6f0);
inline constexpr auto voice_in_table = method<addr(void* table, uint32_t name, uint32_t otherwise)>(0x4f0f20);
inline constexpr auto play_sample = plain<uint32_t(uint32_t sound, const Vec* where, uint32_t flags, addr ended, void* slot)>(0x464610);
inline constexpr auto play_cue = plain<uint32_t(uint32_t sound, const Vec* where, uint32_t flags, addr ended, void* slot)>(0x464620);
inline constexpr auto play_stream = plain<uint32_t(uint32_t sound, const Vec* where, const Vec* velocity, uint32_t, uint32_t held, uint32_t, addr ended, void* slot)>(0x467c80);
inline constexpr auto on_stream_end = plain<void(uint32_t voice, addr call, void* context)>(0x467f10);
inline constexpr auto on_sample_end = plain<void(uint32_t voice, addr call, void* context)>(0x464b90);
inline constexpr auto stream_plays = plain<int(uint32_t voice)>(0x468010);
inline constexpr auto sample_plays = plain<int(uint32_t voice)>(0x464d60);
inline constexpr auto stop_sample = plain<void(uint32_t voice)>(0x464c80);
inline uint32_t streams_are_held() { return guest::ref<uint32_t>(0x49cf32c); }
inline constexpr auto set_stream_volume = plain<void(uint32_t voice, float)>(0x4686b0);
inline constexpr auto set_sample_volume = plain<void(uint32_t voice, float)>(0x464d40);
inline constexpr auto set_sample_pitch = plain<void(uint32_t voice, int32_t steps)>(0x464d20);
inline constexpr auto logarithm = plain<x87(float)>(0x464d80);
inline constexpr auto set_stream_place = plain<void(uint32_t voice, const Vec*)>(0x468500);
inline constexpr auto set_stream_speed = plain<void(uint32_t voice, const Vec*)>(0x468560);
inline constexpr auto set_sample_place = plain<void(uint32_t voice, const Vec*)>(0x464ca0);
inline constexpr auto set_sample_speed = plain<void(uint32_t voice, const Vec*)>(0x464ce0);
inline constexpr auto stream_is_silent = plain<int(uint32_t sound)>(0x467260);

// ---- attached sources and speeches
inline constexpr addr kAttachedSourceTable = 0x7d018c, kNoComponentTable = 0x7b9848;
inline constexpr auto add_component = method<void(void* entity, void* component)>(0x4139b0);
inline constexpr auto remove_component = method<void(void* entity, void* component)>(0x413a10);
inline zge::Link& attached_sources() { return guest::ref<zge::Link>(0x8305d0); }
inline zge::Link& speeches() { return guest::ref<zge::Link>(0x830654); }
inline zge::Link& free_speeches() { return guest::ref<zge::Link>(0x83065c); }
inline constexpr addr kSpeechMemory = 0x8da8c0;
inline constexpr uint32_t kSpeeches = 0x100;
inline uint8_t* noted_variants() { return guest::ptr<uint8_t>(0x8da7b8); }
inline uint8_t& noted_variant_count() { return guest::ref<uint8_t>(0x8da8b8); }
inline uint8_t& notes_variants() { return guest::ref<uint8_t>(0x8da8b9); }
// ---- sets of sounds
inline constexpr auto update_loops = method<void(void* player, const void* set, float dt, const Vec* where, const Vec* velocity)>(0x4ef570);
inline zge::Link& ending_sounds() { return guest::ref<zge::Link>(0x830570); }
inline constexpr addr kCriesTable = 0x7b8e00;
struct CryName { uint32_t hash; Ptr<const char> text; };
inline const CryName* cry_names() { return guest::ptr<const CryName>(0x7d0038); }
inline const float* cry_limits() { return guest::ptr<const float>(0x7d0050); }
// ---- events
inline zge::Link& switches_for_all() { return guest::ref<zge::Link>(0x82f5b8); }
inline zge::Link& switches() { return guest::ref<zge::Link>(0x82f5c0); }
inline zge::Link& switches_without_target() { return guest::ref<zge::Link>(0x82f5c8); }
inline constexpr addr kSoundSwitchTable = 0x7ce288, kSoundSetTable = 0x7ac244, kPlacedSoundSetTable = 0x7b8e08, kCollisionSoundsTable = 0x7ba8e4, kGiveSoundsOfKind = 0x5eb0f0;
inline constexpr auto switch_for_kind = plain<addr(uint32_t kind)>(0x5a63a0);
inline constexpr auto figure_of = method<addr(void* entity)>(0x4128d0);
inline constexpr auto emitter_of = method<addr(void* entity)>(0x412900);
inline constexpr auto light_of = method<addr(void* entity)>(0x412910);
inline constexpr auto name_of_emitter_kind = plain<uint32_t(addr kind)>(0x440e10);
inline constexpr auto start_emitter_sounds = method<void(void* emitter)>(0x4f8760);
inline constexpr auto voice_place = method<const Vec*(void* anim, uint32_t part)>(0x4ef5d0);
inline constexpr auto hub_listens = method<int(addr hub, void* entity)>(0x43a750);
inline constexpr auto hub_listen = method<void(addr hub, void* entity)>(0x43a6c0);
inline constexpr addr kAnimObjectType = 0x825460, kSoundPartType = 0x825438, kSoundSetOfEntityType = 0x8231b8, kSoundPlayerType = 0x825418, kTurretType = 0x828894, kCurtainType = 0x825804;
inline constexpr auto play_trigger_sound = method<void(void* trigger, const void* sound)>(0x50a4d0);
inline constexpr auto switch_trigger_sound = method<void(void* trigger, uint32_t on)>(0x50a640);
inline constexpr auto speak_at = plain<addr(void* entity, uint32_t sound, const Vec* where, const Vec* velocity, float lasts, uint32_t, uint32_t)>(0x60b850);
inline constexpr auto keep_voice_after_scene = plain<void(uint32_t voice, uint32_t on)>(0x468790);
inline constexpr auto change_source = method<void(void* source, const void* sound, uint32_t)>(0x60b210);
inline SoundDefaults& sound_defaults() { return guest::ref<SoundDefaults>(0x82fe78); }
inline constexpr auto set_distance_factor = plain<void(float)>(0x465400);
inline constexpr auto set_side_pan = plain<void(float)>(0x465420);
inline constexpr auto set_front_pan = plain<void(float)>(0x465430);
inline constexpr auto fade_hero_to = plain<void(float goal, float seconds)>(0x5b4ef0);
inline constexpr addr kAnimObjSoundTable = 0x7ce2ac, kAnimObjSetSoundTable = 0x7ce2a4, kCollidableSoundTable = 0x7ce2d8, kCollidableSetSoundTable = 0x7ce2d0, kCollidableCollisionsSoundTable = 0x7ce2c8, kDestructibleSoundTable = 0x7ce304, kDestructibleSetSoundTable = 0x7ce2fc, kDestructibleCollisionsSoundTable = 0x7ce2f4, kDestructibleCriesSoundTable = 0x7ce320, kTurretSoundTable = 0x7ce338, kTurretSetSoundTable = 0x7ce330, kTurretCollisionsSoundTable = 0x7ce328, kTurretCriesSoundTable = 0x7ce354, kClothSoundTable = 0x7ce3a8, kClothSetSoundTable = 0x7ce3a0, kClothCollisionsSoundTable = 0x7ce398, kClothCriesSoundTable = 0x7ce3c4, kTriggerSoundTable = 0x7ce3dc, kSpeakSoundTable = 0x7ce3f8;
// ---- attributes
inline constexpr auto format_name = plain<const char*(const char* format, const char* prefix, int32_t first, const char* rest)>(0x407610); // in one of four places
inline constexpr auto format_one_name = plain<const char*(const char* format, addr name)>(0x407610);
inline constexpr addr kPrefixFormat = 0x7d00b4, kSpeedFormat = 0x7d00dc, kGainFormat = 0x7d00d4, kMostFormat = 0x7d00bc;
inline Ptr<const char>& speed_name(uint32_t i) { return guest::ptr<Ptr<const char>>(0x830564)[i]; } // Slow, Medium, Fast
inline constexpr addr kAllElements = 0x7cce4c;             // "..."
inline constexpr addr kCryLevels = 0x7d0050, kFadingReaderTable = 0x7cc998, kFadingSetTable = 0x7cc9ac, kSlideReaderTable = 0x7d009c, kSlideSetTable = 0x7d00b0;
inline constexpr addr kSlideCriesTable = 0x7d0094, kBareSlideSetTable = 0x7d008c, kBareSlideCriesTable = 0x7d0084, kIcemanCriesTable = 0x7cc558;
inline constexpr auto make_set_reader = method<void*(void*, const char* name, const char* kind)>(0x5cca20);

// ---- voices of tasks
inline const uint32_t& task_count() { return guest::ref<uint32_t>(0x8238d8); }
inline Ptr<TaskName>& task_names() { return guest::ref<Ptr<TaskName>>(0x8da7a4); }
inline const char* name_of_task(uint32_t i) { return guest::ptr<const char>(guest::ref<addr>(0x8237c8 + i * 8)); }
inline constexpr addr kTaskVoiceTable = 0x7cfdcc, kTaskVoicesTable = 0x7cfda8, kTaskVoiceBaseTable = 0x7b8dec, kTaskScopeTable = 0x7cfdbc;
inline constexpr addr kFirstTaskScopeTable = 0x7cfde0;     // of 34 tables, 16 bytes each
inline constexpr addr kSoundSetBaseType = 0x825b34, kTaskVoiceType = 0x82fee0, kTaskVoicesType = 0x82ff00;

// ---- matrices
inline zge::HashTable& matrix_groups() { return guest::ref<zge::HashTable>(0x8d9d58); }
inline addr& matrix_scope() { return guest::ref<addr>(0x8d9d60); }
inline uint32_t& matrix_group() { return guest::ref<uint32_t>(0x82fe34); }
inline uint32_t& matrix_set_mode() { return guest::ref<uint32_t>(0x82fe38); }
inline constexpr addr kMatrixScopeTable = 0x7cfce0, kMatrixLabel = 0x7cfd30;
} // namespace xmn::world::original
