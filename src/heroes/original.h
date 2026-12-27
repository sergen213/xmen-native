#pragma once
// Functions and data of the original that are not rewritten yet.
#include "heroes/levels.h"
#include "heroes/hero_body.h"
#include "heroes/iceman.h"
#include "heroes/nightcrawler.h"
#include "heroes/projectiles.h"
#include "heroes/character_effects.h"
#include "heroes/color_effects.h"
#include "heroes/command_line.h"
#include "heroes/effect_bolts.h"
#include "heroes/effect_definitions.h"
#include "heroes/effect_elements.h"
#include "heroes/effect_functions.h"
#include "heroes/effects.h"
#include "heroes/electricity.h"
#include "heroes/hero_fade.h"
#include "heroes/ice_trail.h"
#include "heroes/lightning_strip.h"
#include "heroes/nav_marker.h"
#include "heroes/noise.h"
#include "heroes/sprite_strip.h"
#include "heroes/wall_pictures.h"
#include "heroes/lightning.h"
#include "heroes/teleport_smoke.h"
#include "heroes/tracers.h"
#include "zge/containers.h"
#include "zge/memory.h"

namespace xmn::heroes::original {
// Mission
inline constexpr auto provide_function = method<void(Mission*, const char*, uint32_t)>(0x5640a0);
inline constexpr auto withdraw_function = method<void(Mission*, const char*)>(0x564100);
inline constexpr auto listen_to_group = method<void(Mission*, uint32_t)>(0x563e80), ignore_group = method<void(Mission*, uint32_t)>(0x563ed0);
inline constexpr auto listen_to_spawn = method<void(Mission*, uint32_t)>(0x563f10), ignore_spawn = method<void(Mission*, uint32_t)>(0x563f60);
inline constexpr auto listen_to_damage = method<void(Mission*, uint32_t)>(0x563fb0), ignore_damage = method<void(Mission*, uint32_t)>(0x564050);
inline constexpr auto listen_to_damage_of = method<void(Mission*, uint32_t)>(0x563ff0);

inline constexpr auto start_mission = method<void(Mission*)>(0x5646e0), reset_mission = method<void(Mission*)>(0x563d70);
inline constexpr auto update_mission = method<void(Mission*, addr)>(0x563d50);
inline constexpr auto send_event = method<void(Mission*, uint32_t, uint32_t, addr)>(0x563ca0);
inline constexpr auto provide_update = method<void(Mission*, addr)>(0x563c40), provide_reset = method<void(Mission*, addr)>(0x563c70);
inline constexpr auto set_code = method<void(void*, addr)>(0x6243f0);

// Directors, scripts, clock
inline constexpr auto play_director = plain<Director*(uint32_t, uint32_t, uint32_t)>(0x505d50);
inline constexpr auto end_director = plain<uint32_t(Director*)>(0x40a3b0);
inline constexpr auto play_later = plain<uint32_t(float, uint32_t, uint32_t)>(0x505c80);
inline constexpr auto call = plain<uint32_t(uint32_t, uint32_t)>(0x505e10);
inline constexpr auto call_later = plain<uint32_t(float, uint32_t, uint32_t, uint32_t)>(0x505bf0);
inline constexpr auto clock = plain<Clock*()>(0x508d80);
inline constexpr auto cancel = method<uint32_t(Clock*, uint32_t)>(0x508ef0);
inline constexpr auto start_countdown = method<uint32_t(Clock*, float, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t)>(0x508e40);
inline constexpr auto restart_countdown = method<void(Clock*)>(0x508d30);
inline constexpr auto after = method<uint32_t(Clock*, float, uint32_t, uint32_t, uint32_t)>(0x508dd0);
inline constexpr auto listen_to_button = method<void(Mission*, uint32_t)>(0x563e00), ignore_button = method<void(Mission*, uint32_t)>(0x563e40);
inline constexpr auto blast = plain<void(const Vector*, float, BlastDamage*, float, uint32_t, uint32_t, uint32_t)>(0x4e2260);
inline constexpr auto set_objective = plain<void(uint32_t, uint32_t)>(0x505e90);
inline constexpr auto show_hint = plain<void(uint32_t, uint32_t)>(0x505eb0);
inline constexpr auto keep_collected_items = plain<void()>(0x505ef0), drop_collected_items = plain<void()>(0x505f20);
inline constexpr auto difficulty = plain<int32_t()>(0x505cc0);

// Display
inline constexpr auto show_ally = plain<void(uint32_t)>(0x617450), show_boss = plain<void(uint32_t)>(0x6173a0);
inline constexpr auto ally_picture = plain<void(const char*)>(0x61a4b0), boss_picture = plain<void(const char*)>(0x61a470);
inline constexpr auto ally_bars = plain<void(uint32_t, uint32_t)>(0x61a4d0), boss_bars = plain<void(uint32_t, uint32_t)>(0x61a490);
inline constexpr auto ally_health = plain<void(float)>(0x6174a0);
inline constexpr auto boss_health = plain<void(float, float)>(0x6173f0);
inline constexpr addr kHeroPanel = 0x8ddb28, kBossPanel = 0x8ddb2c, kGaugePanel = 0x8ddb34;

// Objects
inline constexpr auto find_entity = plain<Entity*(uint32_t, uint32_t)>(0x505cd0);
inline constexpr auto require_group = plain<Group*(uint32_t, uint32_t)>(0x537290);
inline constexpr auto group_slot = method<Fighter*(Group*, uint32_t)>(0x5370b0);
inline constexpr auto living_member = method<Fighter*(Group*, uint32_t)>(0x5370d0);
inline constexpr auto healthy = method<uint32_t(Hero*)>(0x567fc0);
inline constexpr auto dynamic_cast_ = plain<void*(void*, uint32_t, addr, addr, uint32_t)>(0x7759f8);
inline constexpr addr kEntityType = 0x8bafd0, kDamageableType = 0x82512c;
constexpr addr type_of(Kind k) {
    switch (k) {
    case Kind::Group: return 0x8250c8;
    case Kind::Fighter: return 0x823058;
    case Kind::Spawn: return 0x825310;
    case Kind::Character: return 0x82303c;
    case Kind::Wolverine: return 0x823218;
    case Kind::Trigger: return 0x825154;
    case Kind::Sabretooth: return 0x827c54;
    case Kind::Button: return 0x8250f0;
    case Kind::SpawnManager: return 0x8252f0;
    case Kind::Animated: return 0x825460;
    case Kind::Destructible: return 0x82510c;
    case Kind::Target: return 0x826c30;
    }
    return 0;
}
inline constexpr auto load_voice = method<void(Voice*, uint32_t, uint32_t, uint32_t)>(0x60abf0);
inline constexpr auto play_voice = method<uint32_t(Voice*, uint32_t, uint32_t, uint32_t, float)>(0x60ab80);

inline constexpr auto format = plain<const char*(const char*, uint32_t, uint32_t)>(0x407610);
inline constexpr auto complain = plain<void(const char*, uint32_t)>(0x505ed0);
inline constexpr auto make_marker = method<Marker*(Marker*, uint32_t)>(0x501900);
inline constexpr addr kCamera = 0x8bdd48;
inline constexpr auto camera_follows = method<void(void*, Entity*, float)>(0x5c0d50);
inline constexpr auto camera_leaves = method<void(void*, Entity*)>(0x5c1b10);
inline constexpr auto make_damage = method<void(Damage*, float, uint32_t, uint32_t)>(0x4f6400);
inline constexpr auto let_damage_pass = method<uint32_t(uint32_t*, uint32_t, uint32_t)>(0x4cf040);
inline constexpr auto choose_damage_rule = method<void(HealthState*, uint32_t)>(0x4cecb0);
inline constexpr auto set_damage_rule = method<void(HealthState*, uint32_t, float, float, uint32_t, float, uint32_t, uint32_t, uint32_t)>(0x4cfa70);
inline constexpr auto put_hero = method<void(Hero*, const Vector*)>(0x5ce220);
inline constexpr auto turn_hero = method<void(Hero*, const Matrix*)>(0x5cd380);
inline constexpr auto look_at = method<void(Hero*, Entity*, uint32_t)>(0x5cd660);
inline constexpr auto stop_action = method<uint32_t(uint32_t*)>(0x50e200);
inline constexpr auto fade_panel = method<void(uint32_t*, float)>(0x616ef0);
inline constexpr addr kSabretoothListener = 0x7c3994;   // table
inline uint32_t* new_sabretooth_listener() {
    auto* const listener = static_cast<uint32_t*>(zge::operator_new(4));
    if (listener) *listener = kSabretoothListener;
    return listener;
}
inline constexpr auto make_damage_rule = method<void(DamageRule*, int32_t, int32_t, float, int32_t, int32_t)>(0x4ceae0);
inline constexpr auto add_damage_rule = method<void(HealthState*, const DamageRule*)>(0x4cec70);
inline constexpr auto make_relay = plain<Relay*(const char*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t)>(0x505dc0);
inline constexpr auto find_director = plain<const void*(uint32_t)>(0x4df9b0);
inline constexpr auto allocate_director = plain<void*(uint32_t)>(0x5e5b50);
inline constexpr auto make_director = method<Director*(Director*, const void*, uint32_t)>(0x5e5a80);
inline constexpr auto animation = plain<uint32_t(const char*)>(0x401790);
inline constexpr auto animation_length = plain<zge::x87(uint32_t)>(0x41af20);
inline constexpr auto play_animation = plain<void(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t)>(0x401b10);
inline constexpr auto set_animation_speed = plain<void(uint32_t, float)>(0x401850);
inline constexpr auto animation_finished = plain<uint32_t(uint32_t)>(0x4018d0);
inline constexpr auto stop_animation = plain<void(uint32_t)>(0x401f50);
inline constexpr auto skeleton = plain<uint32_t(uint32_t)>(0x40cf20);
inline constexpr auto find_bone = plain<uint32_t(uint32_t, uint32_t)>(0x45b180);
inline constexpr auto bone_matrix = plain<Matrix*(uint32_t, uint32_t, Matrix*, uint32_t)>(0x45b370);
inline constexpr auto the_level = plain<uint8_t*()>(0x4cde30);
inline constexpr auto object_of_level = method<Entity*(uint8_t*, uint32_t)>(0x43abd0);
inline Entity* scene_object(uint32_t name) { return object_of_level(guest::ref<Ptr<uint8_t>>(guest::to_guest(the_level()) + 0xc).get() + 0x38, name); }
inline constexpr auto tell_behaviour = method<uint32_t(Behaviour*, uint32_t, const void*)>(0x51c620);
inline constexpr auto for_all = method<void(uint8_t*, uint32_t, addr, uint32_t)>(0x43ac50);
inline constexpr addr kLookForMultipleMan = 0x572150;
inline void for_all_of_kind(uint32_t kind, addr visitor, addr argument = 0) { for_all(guest::ref<Ptr<uint8_t>>(guest::to_guest(the_level()) + 0xc).get() + 0x38, kind, visitor, argument); }
inline constexpr addr kAddDrone = 0x56a0b0, kListenToMobSpawn = 0x56a070, kIgnoreMobSpawn = 0x56a090;
inline constexpr addr kDroneTrackerTable = 0x7c1b30, kDroneTrackerEntityTable = 0x7c1b24, kEntityListenerTable = 0x7b9848;
inline constexpr auto add_entity_listener = method<void(Entity*, addr)>(0x4139b0), remove_entity_listener = method<void(Entity*, addr)>(0x413a10);
inline constexpr auto bone_place = method<const Vector*(Fighter*, uint32_t)>(0x4ef5d0);
inline constexpr auto speak = plain<void(Fighter*, uint32_t, const Vector*, uint32_t, float, uint32_t, uint32_t)>(0x60b850);
inline constexpr addr kObjectives = 0x8cad90;
inline constexpr auto find_objective = method<Objective*(void*, uint32_t)>(0x500cd0);
inline constexpr auto make_vortex = method<Vortex*(Vortex*, const Vector*, float, float, float, float, float, float, float)>(0x56eb30);
inline constexpr auto update_vortex = method<void(Vortex*, float)>(0x56eec0);

// Heroes
struct Profile { uint8_t costumes[3], upgrades[3][5]; };   // both: Wolverine, Iceman, Nightcrawler
inline constexpr auto profile = plain<const Profile*()>(0x611c40);
inline constexpr addr kCostumes = 0x82e558;            // texts, three for each Who
inline constexpr addr kOrigin = 0x4aaf480;
inline constexpr auto bone_point = plain<void(uint32_t, uint32_t, addr, Vector*, uint32_t)>(0x45b1b0);
inline constexpr auto send_to_all = method<void(uint8_t*, uint32_t, Hero*)>(0x43ae50);
inline uint8_t* scene_objects() { return guest::ref<Ptr<uint8_t>>(guest::to_guest(the_level()) + 0xc).get() + 0x38; }
inline constexpr addr kBelowTheWorld = 0x7ab394;
struct LevelObjects { uint8_t unknown_00[0xb0]; float lowest_place; uint32_t respawns_below; uint8_t has_lowest_place; };
struct Camera { uint8_t unknown_000[0x11c]; float unknown_11c; };
inline Camera* the_camera() { return guest::ref<Ptr<Camera>>(kCamera).get(); }
inline constexpr auto place_mover = method<void(Mover*, const Vector*, const Matrix*)>(0x4cbf10);
inline constexpr auto set_mover_state = plain<void(Hero*, uint32_t)>(0x4cc1f0);
inline constexpr auto face = method<void(Mover*, const Vector*)>(0x4cbef0);
inline constexpr auto element = plain<uint32_t(uint8_t*, uint32_t)>(0x403e80);
inline constexpr auto reset_cloth = method<void(uint32_t)>(0x4e4de0), reset_view = method<void(uint32_t)>(0x5c2cf0);
inline constexpr addr kPhantomOffset = 0x8c4648;
inline constexpr auto set_length_of_health_bar = plain<void(float)>(0x61a450);
inline constexpr auto show_health = plain<void(uint32_t, float, float, uint32_t, uint32_t)>(0x61a990);
inline constexpr auto find_layer = plain<uint32_t(uint32_t, uint32_t)>(0x41a490);
inline constexpr auto add_layer = plain<void(uint32_t, uint32_t)>(0x417850);
inline constexpr auto running_animation = plain<const uint32_t*(uint32_t)>(0x403330);
struct Transition { uint8_t unknown_00[0x18]; float seconds; };
inline constexpr auto find_transition = method<const Transition*(uint8_t*, uint32_t, uint32_t)>(0x4cab70);
inline constexpr auto start_animation = plain<uint32_t(uint32_t, uint32_t, const uint32_t*, float, uint32_t, uint32_t, uint32_t)>(0x401b40);
inline constexpr auto track_of_layer = plain<uint32_t(uint32_t, uint32_t)>(0x4033b0);
inline constexpr auto skip_animation = plain<void(uint32_t, uint32_t, uint32_t, float)>(0x41b6c0);
inline constexpr auto advance_animation = plain<uint32_t(uint32_t, float)>(0x402d20);
inline constexpr auto pair_bones = plain<uint32_t(uint32_t, addr)>(0x41a7e0);
inline constexpr addr kBonePairs = 0x82e4a0;
inline constexpr auto unknown_4eb2e0 = plain<void(Hero*)>(0x4eb2e0);
inline constexpr auto unknown_403570 = plain<void(uint32_t)>(0x403570);

inline constexpr auto allocate_free_director = plain<void*(uint32_t)>(0x5e5440);
inline constexpr auto make_free_director = method<Director*(void*, const void*, uint32_t)>(0x5e5480);
inline constexpr auto field = plain<const uint8_t*(addr, uint32_t, uint32_t)>(0x41aea0);   // of the arguments of a message
struct Options { uint8_t unknown_00[0x24]; uint32_t difficulty; };
inline constexpr auto options = plain<const Options*()>(0x611c70);
inline constexpr addr kScore = 0x8dde6c;
inline constexpr auto count_victim = method<void(addr)>(0x61ca20);
inline constexpr auto add_points = method<void(addr, uint32_t)>(0x61c9c0);
inline uint8_t* hero_panel() { return guest::ref<Ptr<uint8_t>>(kHeroPanel).get(); }
inline constexpr auto show_healing = method<void(uint8_t*)>(0x616fa0), hide_healing = method<void(uint8_t*)>(0x6181c0);

// How heroes are made and end
inline constexpr addr kSoundReaderTable = 0x7b8dec, kSoundBaseTable = 0x7b8e00, kSoundGroupTable = 0x7ac244, kSoundSetTable = 0x7cb228, kSoundSetGroupTable = 0x7cb220;
inline constexpr addr kLongSetTable = 0x7cc998, kLongGroupTable = 0x7cc9ac, kBamfSetTable = 0x7ccaf4, kBamfGroupTable = 0x7ccb08;
inline constexpr addr kWolverineSoundsTable = 0x7cce2c, kNightcrawlerSoundsTable = 0x7ccb1c, kIcemanSoundsTable = 0x7cc558;
inline constexpr addr kScopeTable = 0x7ab6a0, kTargetScopeTable = 0x7b8e54, kCharacterScopeTable = 0x7cb310;
inline constexpr addr kEverything = 0x7cce4c, kCriticalTimes = 0x7cd0dc, kObjText = 0x7cb570, kTotalPoints = 0x7cb32c, kCasterText = 0x7c7054;
inline constexpr addr kWolverineText = 0x7ab260, kNightcrawlerText = 0x7ab250, kIcemanText = 0x8007bc, kDestructibleText = 0x7ad050, kBlockText = 0x7cce18;
inline constexpr addr kReticuleText = 0x7cca2c, kTiredReticuleText = 0x7cca10;
inline constexpr addr kHeroTables[] = {0x7cb3dc, 0x7cb3a8, 0x7cb398, 0x7cb390, 0x7cb374, 0x7cb360, 0x7cb34c, 0x7cb344, 0x7cb558};
inline constexpr addr kWolverineTables[] = {0x7ccf5c, 0x7ccf28, 0x7ccf18, 0x7ccf10, 0x7ccef4, 0x7ccee0, 0x7ccecc, 0x7ccec4, 0x7ccea8, 0x7cce94, 0x7cce8c};
inline constexpr addr kNightcrawlerTables[] = {0x7ccc14, 0x7ccbe0, 0x7ccbd0, 0x7ccbc8, 0x7ccbac, 0x7ccb98, 0x7ccb84, 0x7ccb7c, 0x7ccb60, 0x7ccb4c, 0x7ccb44};
inline constexpr addr kIcemanTables[] = {0x7cc6cc, 0x7cc694, 0x7cc684, 0x7cc67c, 0x7cc660, 0x7cc64c, 0x7cc638, 0x7cc630, 0x7cc614, 0x7cc600, 0x7cc5f8};
inline constexpr addr kEntityTable = 0x7ab5bc, kListenerTable = 0x7b7fd0, kTargetableTable = 0x7b8674, kContactListenerTable = 0x7ab5a0, kLimbListTable = 0x7cb31c, kOverlapListenerTable = 0x7b87c4;
inline constexpr addr kWolverineCameraTable = 0x7ca914, kCameraBehaviourTable = 0x7c7358;
inline constexpr addr kTargetPicturesTable = 0x7cca44, kNightcrawlerChoiceTable = 0x7cca7c, kMeleeChoiceTable = 0x7cc86c, kLedgeListener = 0x82e718, kTargetableType = 0x825694;
inline void* readers() { return guest::ref<Ptr<uint8_t>>(0x4aaf3c8).get(); }
inline constexpr auto enter_scope = method<void(void*, void*)>(0x422910), leave_scope = method<void(void*, void*)>(0x422940);
inline constexpr auto make_reader_scope = method<void(void*, addr, uint32_t, uint32_t, uint32_t)>(0x4ff280);
inline constexpr auto read_sound = plain<uint32_t(uint32_t, const char*, uint32_t, Voice*, uint32_t)>(0x607710);
inline constexpr auto load_sound_base = method<bool(addr, uint32_t, uint32_t)>(0x607c70), load_long_group = method<bool(addr, uint32_t, uint32_t)>(0x50e970);
inline constexpr auto make_sound_base = method<void(addr, uint32_t, uint32_t)>(0x606f90);
inline constexpr auto make_slot = method<void(addr)>(0x60a1c0), destroy_slot = method<void(addr)>(0x60a6e0);
inline constexpr auto update_loop = method<void(addr, addr, float, const Vector*, uint32_t, float, uint32_t, uint32_t, uint32_t, uint32_t)>(0x608460);
inline constexpr auto update_pair = method<void(addr, addr, float, const Vector*, uint32_t)>(0x4ef570);
inline constexpr auto open_file = plain<uint32_t(addr, uint32_t*, uint32_t)>(0x406670);
inline constexpr auto load_critical_times = method<void*(void*, addr)>(0x59e540);
inline constexpr auto construct_entity = method<void(Hero*)>(0x411fc0), destroy_entity = method<void(Hero*)>(0x4121d0);
inline constexpr auto listeners = plain<void*()>(0x61b5c0);
inline constexpr auto add_listener = method<void(void*, addr*)>(0x4f44e0), remove_listener = method<void(void*, addr*)>(0x4f4540);
inline constexpr auto find_statistic = plain<uint32_t(addr)>(0x5fecb0);
inline constexpr auto make_damage_filter = method<void(addr, Health*)>(0x4d0460);
inline constexpr auto destroy_damage_filter = method<void(addr)>(0x4d0620);
inline constexpr auto end_cloth = method<void(Hero*)>(0x5cd9a0);
inline constexpr auto unload_file = plain<void(uint32_t)>(0x4016d0);
inline constexpr auto destroy_mover = method<void(Mover*)>(0x4cbee0);
inline constexpr auto remove_from_scene = method<void(uint8_t*, Hero*)>(0x43a550);
inline constexpr auto free_block = plain<void(uint32_t)>(0x405ca0);
inline constexpr auto destroy_array = plain<void(uint32_t)>(0x403db0);
inline constexpr auto find_material = plain<uint32_t(uint32_t, uint32_t)>(0x46c830);
inline constexpr addr kHitSphereRadii = 0x8c6d44;
inline constexpr auto destroy_camera_behaviour = method<void(addr)>(0x4cb9b0);
inline constexpr auto destroy_caster = method<void(addr)>(0x5c2c80);
inline constexpr auto destroy_figure = plain<void(uint32_t)>(0x429260);
inline constexpr auto allocate_named = plain<addr(uint32_t, uint32_t, addr)>(0x405ba0);
inline constexpr auto make_figure = plain<Cloth*(uint32_t, uint32_t, uint32_t)>(0x42bfe0);
inline constexpr auto prepare_figure = plain<void(Cloth*)>(0x42b0c0);
inline constexpr auto set_figure_time = plain<void(Cloth*, float)>(0x42cb90);
inline constexpr auto make_ball = plain<uint32_t(uint32_t, uint32_t, const Vector*, float)>(0x458890);
inline constexpr auto add_to_figure = plain<void(Cloth*, uint32_t)>(0x429430);
inline constexpr auto make_unknown_f64 = method<uint8_t*(void*)>(0x492bf0);
inline constexpr auto make_iceman_sounds = method<void(addr, uint32_t, uint32_t)>(0x607e10);
inline constexpr auto make_iceman_playing = method<void(addr)>(0x609370);
inline constexpr auto leave_mover_state = plain<void(Hero*)>(0x4cc260);
inline constexpr auto add_weighted_layer = plain<Weight*(uint32_t, uint32_t)>(0x417850);
inline constexpr auto set_layer_order = plain<void(uint32_t, uint32_t, uint32_t)>(0x41b810);
inline constexpr auto count_bones = plain<int32_t(uint32_t)>(0x41b7f0);
inline constexpr auto name_of_bone = plain<uint32_t(uint32_t, uint32_t)>(0x41b840);
inline constexpr auto find_animation_by_hash = plain<uint32_t(uint32_t)>(0x4017b0);
inline constexpr addr kIcemanHealth = 0x8c52f0;
inline constexpr auto refresh_layers = plain<void(uint32_t)>(0x41b650);

// What heroes see and touch
inline constexpr auto properties_of_group = plain<uint32_t(uint32_t)>(0x4dc6c0), properties_of_shape = plain<uint32_t(uint32_t)>(0x4dc4e0);
inline constexpr auto has_property = plain<bool(uint32_t, uint32_t, uint32_t)>(0x434990);
inline constexpr auto property = plain<uint32_t(uint32_t, uint32_t)>(0x434910);
inline constexpr auto set_held = method<void(Entity*, uint32_t)>(0x524f80);
inline constexpr addr kTargetRegister = 0x82ee88, kTargetListTable = 0x7cd59c, kEnemyListTable = 0x7cd2ec, kIcemanListTable = 0x7cd414, kTeleportListTable = 0x7cd12c, kEdgeTable = 0x7cd104;
inline constexpr addr kLockingListTable = 0x7cd4dc, kLockingListTable17 = 0x7cd544, kPlainListTable = 0x7cc9c4;
inline constexpr addr kGrabTargetTable = 0x7cd5f0, kGrabListenerTable = 0x7cd5e4, kGrabSpawnListenerTable = 0x7cd604, kGrabPool = 0x8c1838, kGrabSpawnListener = 0x8c183c;
inline constexpr addr kFindGrabPlace = 0x5e3730, kAddGrabPlace = 0x5e3770, kAddGrabPlaces = 0x5e3860;
inline constexpr addr kEdgePool = 0x8d7f18, kEdgeListener = 0x8d7f1c, kDeleteEdge = 0x5dff50, kLevelChanged = 0x5e0ba0, kCollect = 0x5e0770, kCollectOfLevel = 0x5e0a00, kTeleportFile = 0x7cd170, kNoSector = 0x4bdf168;
inline constexpr auto name_of_node = plain<uint32_t(const uint32_t*)>(0x4664f0);
inline constexpr auto frame_of_node = plain<const Matrix*(uint32_t)>(0x40cfa0);
inline constexpr auto for_all_nodes_of = plain<void(uint32_t, addr, void*)>(0x40daf0);
inline constexpr auto make_pool = plain<uint32_t(uint32_t, uint32_t, uint32_t, uint32_t, addr)>(0x462560);
inline constexpr auto destroy_pool = plain<void(uint32_t)>(0x4627e0);
inline constexpr auto take_from_pool = plain<void*(uint32_t)>(0x462910);
inline constexpr auto return_to_pool = plain<void(uint32_t, void*)>(0x462990);
inline addr* chooser_of_targets() { return plain<addr*()>(0x519c20)(); }
inline constexpr auto relation_between = method<addr(uint8_t*, Entity*, Entity*)>(0x5172b0);
inline constexpr auto read_direction_between = method<void(uint8_t*, Vector*, Entity*, Entity*)>(0x518ee0);
inline constexpr auto angle_of_cosine = cleaning<uint32_t(float)>(0x410a70);
inline constexpr auto closest_points = plain<bool(const Vector*, const Vector*, const Vector*, const Vector*, Vector*, uint32_t, float*, float*)>(0x4ec260);
inline constexpr auto nearest_on_line = plain<void(const Vector*, const Vector*, const Vector*, const Vector*, Vector*)>(0x44cc00);
inline constexpr auto sector_at = plain<addr(const Vector*)>(0x4779f0);
inline constexpr auto sectors_of = plain<uint32_t(uint32_t)>(0x40f7a0);
inline constexpr auto add_level_listener = plain<uint32_t(uint32_t, addr, void*, uint32_t, addr, uint32_t)>(0x422e50);
inline constexpr auto remove_level_listener = plain<void(uint32_t)>(0x422ea0);
inline constexpr auto construct_tree = method<uint8_t*(void*)>(0x477d90);
inline constexpr auto destroy_tree = method<void(uint8_t*)>(0x477de0);
inline constexpr auto start_tree = method<void(uint8_t*, float, float, float, uint32_t, uint32_t)>(0x477e00);
inline constexpr auto add_to_tree = method<void(uint8_t*, const void*, uint32_t, void*)>(0x478120);
inline constexpr auto find_in_tree = method<uint32_t(uint8_t*, const zge::Box*, void*, void*, uint32_t)>(0x477f00);
inline constexpr auto size_of_level = plain<const float*()>(0x443160);
inline constexpr auto for_all_scenes = plain<void(addr, addr, uint32_t)>(0x4430d0);
inline constexpr auto for_all_nodes = plain<void(uint32_t, addr, void*)>(0x42e790);
inline constexpr auto is_mesh_node = plain<uint32_t(uint8_t*)>(0x42f1c0);
inline constexpr auto update_node = plain<void(uint8_t*)>(0x42f010);
inline constexpr auto mesh_has = plain<uint32_t(uint32_t, uint32_t)>(0x451e10);
inline constexpr auto lock_points = method<void(addr, uint32_t)>(0x454fd0), unlock_points = method<void(addr, uint32_t)>(0x455070);
inline constexpr auto find_line = plain<void(uint32_t, uint32_t, addr*)>(0x451bc0);
inline constexpr auto read_point = plain<void(uint32_t, uint32_t, Vector*)>(0x451f00);
inline constexpr auto start_box = plain<void(zge::Box*, const Vector*)>(0x4759d0), widen_box = plain<void(zge::Box*, const Vector*)>(0x475a00);
inline constexpr auto material_of = plain<uint32_t(Collidable*)>(0x4575d0);
inline constexpr auto lets_teleport = plain<uint32_t(uint32_t)>(0x4de8f0);
inline constexpr addr kAttackListTable = 0x7cd644, kTargetCameraTable = 0x7cd60c, kUnknownTargetType1 = 0x825650, kUnknownTargetType2 = 0x82c95c;
inline constexpr auto find_damage_rule = method<const uint8_t*(HealthState*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t)>(0x4ceb60);
inline constexpr auto is_held_down = plain<bool(uint32_t, uint32_t)>(0x4cdb30), is_pressed_now = plain<bool(uint32_t, uint32_t)>(0x4cdb50);
inline constexpr auto seconds_of_step = plain<zge::x87()>(0x4d7ef0);
inline constexpr auto make_camera_behaviour = method<void(uint8_t*, void*, uint32_t)>(0x5c5500);
inline constexpr auto destroy_target_camera = method<void(uint8_t*)>(0x5c5850);
inline constexpr auto add_camera = method<void(uint8_t*, uint8_t*)>(0x5c1330);
inline constexpr auto remove_camera = method<void(uint8_t*, uint8_t*)>(0x5c1410);
inline constexpr addr kPlowText = 0x7cc854, kHailUpgrades = 0x8c5410;
inline constexpr auto make_hit_place = method<void(HitPlace*)>(0x4dfa30);
inline constexpr auto make_attack_info = method<void(AttackInfo*)>(0x50b820);
inline constexpr auto lead_target = plain<void(const void*, Vector*)>(0x4e0d90);
inline constexpr auto limit_direction = plain<void(Vector*, const Vector*, const Vector*, float)>(0x4e07e0);
inline constexpr auto invert_matrix = plain<void(Matrix*, const Matrix*)>(0x410280);
inline constexpr port::OriginalAt<zge::x87(zge::x87), port::At::St0, port::At::St0> arc_sine{0x7759fe};
struct PadSettings { uint32_t device; uint8_t unknown_04[0xc0]; uint8_t flags, unknown_c5[7]; }; // one for each controller
static_assert(sizeof(PadSettings) == 0xcc);
inline const PadSettings* pads() { return guest::ptr<const PadSettings>(0x8bda10); }
inline constexpr auto vibrate = plain<void(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t)>(0x41f960);

// The physics around a hero
inline constexpr addr kFeelsContactsType = 0x825370, kAttackStateTable = 0x7cd224, kIdentity = 0x85cee0;
inline constexpr auto after_move = plain<void(Hero*, Capsule*)>(0x4cc7e0);

// A new hero
struct HeroFiles { addr name; addr transitions; addr sounds; uint32_t loaded, used; };
inline constexpr auto load_transitions = method<uint8_t*(void*, addr)>(0x4cabe0);
inline constexpr auto load_model = plain<uint32_t(uint32_t, uint32_t)>(0x432c00);
inline constexpr auto load_file = plain<uint32_t(addr)>(0x401580);
inline constexpr auto set_model = method<void(Hero*, uint32_t)>(0x412760);
inline constexpr auto set_unknown_4122f0 = method<void(Hero*, uint32_t)>(0x4122f0);
inline constexpr auto unknown_4dfb20 = plain<uint32_t(uint32_t)>(0x4dfb20);
inline constexpr auto set_name = method<void(Hero*, const char*)>(0x4122d0);
inline constexpr auto make_mover = method<Mover*(void*, Hero*)>(0x4cca10);
inline constexpr auto find_place = plain<const Vector*(uint32_t, uint32_t, uint32_t)>(0x435070);
inline constexpr auto nearest_place = plain<Entity*(const Vector*, uint32_t)>(0x4da7d0);
inline constexpr auto add_to_scene = method<void(uint8_t*, Hero*)>(0x43a440);
inline constexpr auto collision_groups = plain<addr()>(0x41d840);
inline constexpr auto add_to_senses = method<void(uint8_t*, Hero*, uint32_t, uint32_t, uint32_t, uint32_t)>(0x518aa0);
inline constexpr auto make_shadow = plain<uint32_t*(uint32_t)>(0x5ff5d0);
inline constexpr auto turn_of = plain<const Quaternion*(uint32_t)>(0x40d510);
inline constexpr auto set_model_turn = plain<void(uint32_t, const Quaternion*)>(0x40d490);
inline constexpr auto refresh_bones = plain<void(uint32_t, uint32_t)>(0x418400);
inline constexpr auto count_cloths = plain<uint32_t(uint32_t, uint32_t)>(0x4e4e20);
inline constexpr auto make_array = plain<addr(uint32_t)>(0x403c20);
inline constexpr auto make_cloth = method<void*(void*)>(0x4e4cc0);
inline constexpr auto load_cloth = method<void(void*, const char*, uint32_t, uint32_t)>(0x4e4ce0);
inline constexpr auto add_to_array = plain<void(addr, void*)>(0x403ee0);

// Messages to a hero
inline constexpr auto name_field = plain<uint32_t(addr, uint32_t)>(0x41ae30);
inline constexpr auto move_sound = method<void(Voice*, const Vector*, uint32_t, uint32_t)>(0x60a8d0);
inline constexpr auto play_step = plain<uint32_t(const addr*, const Vector*, uint32_t, uint32_t, uint32_t, Voice*)>(0x4f0e10);
inline constexpr auto play_footfall = plain<uint32_t(const addr*, const Vector*, uint32_t, uint32_t, uint32_t, Voice*)>(0x4f14e0);
inline constexpr auto shoot_beam = plain<void(const void*)>(0x5a97d0);
inline constexpr auto hide_model = plain<void(uint32_t, uint32_t)>(0x40d580);
inline constexpr auto unknown_4202e0 = plain<void(uint32_t, uint32_t)>(0x4202e0);
inline constexpr auto unknown_402020 = plain<void(uint32_t, uint32_t*)>(0x402020);
inline constexpr auto whole_property = plain<int32_t(uint32_t, uint32_t, uint32_t)>(0x4349e0);
inline constexpr auto flag_property = plain<uint8_t(uint32_t, uint32_t, uint32_t)>(0x4349d0);
inline constexpr auto number_property = plain<zge::x87(uint32_t, uint32_t, uint32_t)>(0x434a00);

// Wolverine
inline constexpr addr kLimbs = 0x82eac0;               // names of bones: hands, feet, head, pelvis
inline constexpr auto remember_limb = method<void(uint8_t*, const uint32_t*)>(0x5a21c0);
inline constexpr auto unknown_595450 = method<void(WolverineCommands*, addr*)>(0x595450);
inline constexpr auto unknown_5953f0 = method<void(WolverineCommands*)>(0x5953f0);
inline constexpr auto unknown_595420 = method<void(WolverineCommands*)>(0x595420);
inline constexpr auto move_limb = method<void(uint8_t*, const void*)>(0x5a2220);
inline constexpr addr kCommandsTable = 0x7c3a4c;
inline constexpr auto axis_of = plain<zge::x87(uint32_t, uint32_t)>(0x4cdb90);
inline constexpr addr kIcemanCommandsTable = 0x7c3c04, kTargetSelectedText = 0x7c3cf8, kIcemanReticuleText = 0x7c3be4, kShowAim = 0x589560, kIcemanCommandsFile = 0x7c3d18;
inline constexpr addr kCameraType = 0x822470, kFollowingCameraType = 0x82c814, kFreezableType = 0x828938;
inline constexpr auto end_iceman_list = method<void(void*)>(0x5e2850);
inline constexpr auto nearest_victim = method<zge::x87(Commands*)>(0x586830);
inline constexpr auto make_turn_camera = method<uint8_t*(void*, uint8_t*, Hero*)>(0x5c6830), make_back_camera = method<uint8_t*(void*, uint8_t*, Hero*)>(0x5c6cd0);
inline constexpr auto make_hit_camera = method<uint8_t*(void*, uint8_t*, const Vector*)>(0x5c7970);
inline constexpr auto is_on_screen = plain<uint32_t(const Vector*)>(0x4e11f0);
inline constexpr auto line_of_group = plain<uint32_t(uint32_t)>(0x606cb0);
inline constexpr auto playing_length = plain<zge::x87(uint32_t)>(0x403290);
inline constexpr auto rotate_about_x = plain<void(Matrix*, const Matrix*, int32_t)>(0x40feb0), rotate_about_y = plain<void(Matrix*, const Matrix*, int32_t)>(0x410000);
inline constexpr auto unknown_5d0500 = method<void(Iceman*)>(0x5d0500);
inline constexpr auto entity_of_group = plain<Entity*(uint32_t)>(0x4128b0);
inline constexpr auto show_hit = plain<void(uint32_t, uint32_t, Fighter*, uint32_t, const Vector*, const Vector*, uint32_t)>(0x5a5640);
inline constexpr auto evades = method<uint32_t(Fighter*)>(0x522d30);
inline constexpr auto unknown_51f5d0 = method<bool(Fighter*)>(0x51f5d0);
inline constexpr auto blocked_sides = method<uint32_t(uint32_t*, uint32_t)>(0x4cf020);
inline constexpr auto side_between = plain<uint32_t(const Vector*, const Matrix*, const Vector*)>(0x52b6e0);
inline constexpr auto turn_towards = plain<void(Entity*, const Vector*, uint32_t)>(0x4e06e0);
inline constexpr auto allocate_behaviour = plain<void*(uint32_t)>(0x50da60);
inline constexpr auto make_throw = method<void*(void*, const void*, uint32_t)>(0x522e50);
inline constexpr auto start_behaviour = method<void(uint32_t*, uint32_t, void*)>(0x50dcc0);
inline constexpr auto release_behaviour = method<uint32_t(void*)>(0x4eec10);
inline constexpr auto view_of = method<void*(uint32_t)>(0x4d0ef0);
inline constexpr auto make_shake = method<void*(void*, float, float, float, float, float, float, float, float)>(0x5c74c0);
inline constexpr auto unknown_4033f0 = plain<zge::x87(uint32_t)>(0x4033f0);
inline constexpr addr kFuryLoss = 0x8c6fe8, kFuryDifficulty = 0x8c6248, kWolverineHealing = 0x8c6f58, kFuryHealingDifficulty = 0x8c6be8, kHealingDifficulty = 0x8c6ba0;

inline constexpr auto show_fury = plain<void(uint32_t)>(0x61a410), show_mood = plain<void(uint32_t)>(0x61a3f0);
inline constexpr auto cry = method<void(uint8_t*, float, const Vector*, uint32_t)>(0x607080);
inline constexpr addr kHintPanel = 0x8ddb40;
inline constexpr auto show_hint_panel = method<void(uint8_t*, uint32_t)>(0x4f8c00);
inline constexpr auto fighters = plain<uint8_t*()>(0x52a330);
inline constexpr auto enemies_of = method<uint8_t*(uint8_t*, Hero*)>(0x52a360);
inline constexpr auto enemy = method<Fighter*(uint8_t*, uint32_t)>(0x52a9c0);
inline constexpr auto senses = plain<uint8_t*()>(0x519250);
inline constexpr auto distance_between = method<zge::x87(uint8_t*, Entity*, Entity*)>(0x517030);
inline constexpr auto side_of = plain<uint32_t(const Vector*, const Matrix*, const Vector*, float)>(0x4ec510);
inline constexpr auto forget_limb = method<void(uint8_t*, const uint32_t*)>(0x5a21f0);
inline constexpr auto mesh_of_skeleton = plain<uint32_t(uint32_t)>(0x45b8f0);
inline constexpr auto mesh_data = plain<uint32_t(uint32_t, uint32_t)>(0x450030), first_part = plain<uint32_t(uint32_t, uint32_t)>(0x44fcc0);
inline constexpr auto parts_of_mesh = plain<uint32_t(uint32_t)>(0x46cd60);
inline constexpr auto materials = plain<uint32_t(uint32_t, uint32_t)>(0x451750);
inline constexpr auto has_colour = plain<uint32_t(uint32_t, uint32_t, uint32_t)>(0x46ce00);
inline constexpr auto set_colour = plain<void(uint32_t, uint32_t, uint32_t, int32_t)>(0x46cd70);

// Nightcrawler
inline constexpr auto model_of = method<uint32_t(Entity*)>(0x4128d0);
inline constexpr auto set_drawing = plain<void(uint32_t, uint32_t)>(0x42d890);         // 0: not at all
inline constexpr auto set_light = plain<void(uint32_t, const Vector*)>(0x475740);       // red, green, blue
inline constexpr addr kImpactLight = 0x7bbb64, kDeathLight = 0x7bbb54;
inline constexpr auto unknown_457550 = plain<addr(uint32_t)>(0x457550);
inline constexpr auto settle_cloth = plain<void(Cloth*)>(0x42af90);
inline constexpr auto finish_cloth = plain<void(Cloth*)>(0x4287a0);
inline constexpr auto simulate_cloth = plain<void(Cloth*, float, uint32_t, uint32_t)>(0x42a5c0);
inline constexpr auto restart_parts = plain<void(Cloth*, addr)>(0x4285b0);
inline constexpr auto point_on_bone = plain<void(uint32_t, uint32_t, const Vector*, Vector*, uint32_t)>(0x4588d0);
inline constexpr auto refresh_pose = plain<void(uint32_t)>(0x40c7f0);
inline constexpr auto identity = plain<void(Quaternion*)>(0x41bb70);
inline constexpr auto set_turn = plain<void(uint32_t, const Quaternion*)>(0x41a4e0);
inline constexpr auto mark_changed = plain<void(uint32_t)>(0x41ae60);
inline constexpr auto update_places = plain<void(uint32_t)>(0x4589d0);
inline constexpr auto is_picture_shown = method<uint32_t(uint8_t*)>(0x53bf50);
inline constexpr auto make_nightcrawler_commands = method<Commands*(void*, Hero*)>(0x5899a0);
inline constexpr auto reset_nightcrawler_commands = method<void(Commands*)>(0x5896d0);
inline constexpr auto choose_teleport_direction = method<void(Commands*, Vector*)>(0x58bd70);
inline constexpr auto numbered_animation = plain<const uint32_t*(uint32_t)>(0x4caa40);
inline constexpr addr kUnknown4cbb80 = 0x4cbb80;
inline constexpr auto start_root_motion = plain<void(Hero*, const uint32_t*, uint32_t)>(0x4cbac0);
inline constexpr auto play_animation_of_kind = plain<uint32_t(Hero*, uint32_t, float, uint32_t, uint32_t, uint32_t, uint32_t)>(0x4cba30);
inline constexpr addr kHairBones = 0x82e7e8, kHandBones = 0x82e6f0, kUp = 0x825290, kComboTable = 0x7cd2e0;
inline constexpr auto type_of_text = plain<uint32_t(uint32_t, const char*)>(0x407690);
inline constexpr auto step_mover = plain<void(Hero*, float)>(0x4cc350);
inline constexpr auto speed_of_time = plain<zge::x87()>(0x424bd0);
inline constexpr auto unknown_41d460 = plain<uint32_t()>(0x41d460);
inline constexpr auto is_seen = method<uint32_t(uint8_t*, Hero*)>(0x519140);
inline constexpr auto shown_hint = method<bool(uint8_t*, uint32_t*)>(0x617330);
inline constexpr auto show_teleport_ready = method<void(uint8_t*, uint32_t)>(0x618300);
inline constexpr auto stop_sound = method<void(addr)>(0x60a1e0);
inline constexpr auto update_steps = method<void(addr, addr, uint32_t, const Vector*, uint32_t, uint32_t, uint32_t, addr, addr, addr, uint32_t, uint32_t, uint32_t)>(0x607a20);
inline constexpr auto play_teleport = method<void(uint8_t*, uint8_t*, uint32_t, const Vector*, uint32_t)>(0x6089e0);
inline constexpr auto play_shadow = method<void(uint8_t*, uint8_t*, uint32_t, const Vector*, uint32_t)>(0x608b40);
inline constexpr auto play_healing = method<void(uint8_t*, uint8_t*, float, const Vector*, uint32_t)>(0x608930);
inline constexpr auto play_climbing = method<void(uint8_t*, uint8_t*, uint32_t, const Vector*, uint32_t, uint32_t)>(0x5d7100);
inline constexpr auto sound_of_ground = plain<uint32_t(uint32_t, uint32_t)>(0x4f0eb0);
inline constexpr auto make_voice = method<void(Voice*, uint32_t)>(0x60a150);
inline constexpr auto forget_voice = method<void(Voice*)>(0x60ae30);
inline constexpr auto set_voice = method<void(addr, const Voice*)>(0x60ac20);
inline constexpr auto turn_around = plain<void(Vector*, const Vector*, int32_t)>(0x40f8f0);
inline constexpr auto across = plain<void(Vector*, addr, const Vector*)>(0x4ec200);    // the part at a right angle to the first direction
inline constexpr auto look_along = plain<void(Matrix*, const Vector*)>(0x4dfec0);

// Iceman
inline constexpr addr kPictureRequestTable = 0x7bb1a4;
inline constexpr auto request_free_picture = method<void(PictureRequest*, addr, uint32_t)>(0x53b910);
inline constexpr addr kIceBreath = 0x7cc46c;         // name of the picture
inline constexpr auto make_picture = plain<uint8_t*(PictureRequest*)>(0x420200);
inline constexpr auto keep_picture = method<void(Ptr<uint8_t>*, uint8_t*)>(0x44f7b0);
inline constexpr auto picture_number = method<uint32_t(uint8_t*, uint32_t)>(0x44e530);
inline constexpr auto clear_trail = method<void(IceTrail*)>(0x5ab040);
inline constexpr auto bone_of_layer = plain<uint32_t(uint32_t, uint32_t)>(0x41a4b0);
inline constexpr auto place_of_bone = plain<const Vector*(uint32_t)>(0x4cde00);
inline constexpr auto turn_between = plain<void(Quaternion*, const Vector*, const Vector*)>(0x41c4a0);
inline constexpr auto turn_of_matrix = plain<void(Quaternion*, const Matrix*)>(0x41bf40);
inline constexpr auto turn_back = plain<void(Quaternion*, const Quaternion*)>(0x41c160);
inline constexpr auto combine_turns = plain<void(Quaternion*, const Quaternion*, const Quaternion*)>(0x41bc50);
inline constexpr auto blend_turns = plain<void(Quaternion*, const Quaternion*, const Quaternion*, float)>(0x41c230);
inline constexpr addr kArmDown = 0x85cf00;
inline constexpr auto end_series = method<void(addr)>(0x61ca40);
inline constexpr auto unknown_4cc4a0 = plain<void(Hero*, float, uint32_t)>(0x4cc4a0);
inline constexpr auto read_view = method<void(uint32_t, Matrix*)>(0x5c1500);
inline constexpr auto update_ice_sound = method<void(addr, uint8_t*, float, const Vector*, const Matrix*, uint32_t, uint32_t)>(0x6095c0);

inline constexpr auto make_iceman_commands = method<Commands*(void*, Player*, Hero*)>(0x589290);
inline constexpr auto power = plain<zge::x87(float, float)>(0x410a60);
inline constexpr addr kIceTrailType = 0x828ad0;
inline constexpr auto forget_picture = method<void(Ptr<uint8_t>*)>(0x44f790);
inline constexpr auto show_picture = method<void(uint8_t*, uint32_t)>(0x44e8d0);
inline constexpr auto move_picture = method<void(uint8_t*, const Matrix*)>(0x43b1f0);

// Values of tuning variables that were registered one after the other.
template <class T> T tuning_array(addr first, uint32_t i) { return guest::ref<T>(first + i * 0x18); }
inline constexpr addr kPointsOfClass = 0x8d7878;       // from 1
inline constexpr addr kRankScores[] = {0x8d7cc8, 0x8d7d88, 0x8d7e48}, kDifficultyFactors = 0x8d7bf0, kHealthBarLengths = 0x8c8198, kMasses = 0x8bd9a0;
inline constexpr addr kWolverineUpgrades = 0x8c6da8, kFortitude = 0x8c6ec8;      // the first one: six levels for each upgrade
inline constexpr addr kIceBeamUpgrades = 0x8c5380, kStabilityUpgrades = 0x8c5530, kHealingUpgrades = 0x8c54a0, kIcemanHealing = 0x8c52a8;
inline constexpr addr kNightcrawlerUpgrades = 0x8c74c8;     // six levels for each upgrade
inline constexpr addr kComboDamage[] = {0x8c7d08, 0x8c7d50, 0x8c7d98, 0x8c7de0, 0x8c7e28, 0x8c7e58};

// Mission data outside the objects
template <class T> struct Global {
    addr at;
    T& operator*() const { return guest::ref<T>(at); }
    T* operator->() const { return &guest::ref<T>(at); }
};
inline constexpr Global<AlkWOB::Progress> alk_wob{0x8cef58};
inline constexpr Global<AlkWOB::Settings> alk_wob_settings{0x82b700};
inline constexpr Global<AlkWOC::Progress> alk_woc{0x8cefd4};
inline constexpr Global<uint32_t> alk_woc_ready{0x82b778};
inline constexpr Global<AlkWOD::Progress> alk_wod{0x8cf054};
inline constexpr Global<AlkWOD::Settings> alk_wod_settings{0x82b858};
inline constexpr Global<AlkWOF::Progress> alk_wof{0x8cf0a0};
inline constexpr Global<AlkWOF::Settings> alk_wof_settings{0x82b96c};

inline constexpr Global<Ptr<Entity>[8]> drones{0x8cee50};
inline constexpr Global<Ptr<DroneTracker>> drone_tracker{0x8cee70};
inline constexpr Global<uint8_t> ignores_damage{0x8d768c}, sets_health_to_50{0x8c6a40};
inline constexpr Global<uint32_t> surface_of_fury{0x8d7f14};
inline constexpr Global<uint8_t> invincible{0x8d7680}, raw_animations{0x8c5684};
inline constexpr Global<uint32_t> unknown_8dde7c{0x8dde7c}, effects_made{0x4aaf530};
inline constexpr Global<uint32_t> level_number{0x8bd9fc};
inline constexpr Global<Ptr<Matrix>> ice_forming{0x8d7f04};
inline constexpr Global<StatueB::Lesson> statue_b{0x8cfb78};
inline constexpr Global<SamuraiA::Progress> samurai_a{0x8cf9f8};
inline constexpr Global<SamuraiA::Settings> samurai_a_settings{0x82c3c4};
inline constexpr Global<SamuraiB::Progress> samurai_b{0x8cfa28};
inline constexpr Global<SamuraiB::Settings> samurai_b_settings{0x82c474};
inline constexpr Global<SamuraiC::Progress> samurai_c{0x8cfa60};
inline constexpr Global<SamuraiC::Settings> samurai_c_settings{0x82c4e8};
inline constexpr Global<SamuraiE::Progress> samurai_e{0x8cfaac};
inline constexpr Global<SamuraiF::Progress> samurai_f{0x8cfae8};
inline constexpr Global<uint32_t> samurai_f_ready{0x82c694};
inline constexpr Global<BridgeA::Progress> bridge_a{0x8cf110};
inline constexpr Global<float> bridge_a_health{0x8cf1f0};
inline constexpr Global<BridgeB::Progress> bridge_b{0x8cf1f8};
inline constexpr addr kBombTable = 0x7c2594, kButtonListenerTable = 0x7c0de4;
inline constexpr addr kBombTimes = 0x8c4858;       // tuning values: easy, normal, hard, each for five waves
inline constexpr Global<uint32_t> nuclear_a_test_spawn{0x8cf6d0};
inline constexpr Global<uint32_t[10]> used_flocks{0x8cf900};
inline constexpr Global<uint32_t> flock_tries{0x8cf9f0};
inline constexpr Global<uint32_t> unknown_8c17f8{0x8c17f8};
inline constexpr Global<uint32_t> chase_a_sentinels{0x8cf2e8}, chase_a_near{0x82bb3c};
inline constexpr Global<uint32_t> chase_ab_timer{0x8cf31c};
inline constexpr Global<ChaseAB::Voices> chase_ab_voices{0x8cf320};
inline constexpr Global<ChaseBB::Voices> chase_bb_voices{0x8cf394};
inline constexpr Global<MMoldWOA::Progress> mold_woa{0x8cf634};
inline constexpr Global<MMoldWOA::Settings> mold_woa_settings{0x82c034};

inline constexpr Global<HeroFiles[8]> all_hero_files{0x82e3e8};
inline constexpr Global<uint32_t> index_of_present_hero{0x8dde68};
inline constexpr Global<MeleeCombo::Table[6]> combos{0x82edd0};
inline constexpr Global<Vector> origin{0x4aaf480};

// Nightcrawler's commands
inline constexpr addr kNightcrawlerCommandsTable = 0x7c3d74, kButtonMasks = 0x82c840, kTeleportCameraType = 0x82c938, kPassableType = 0x826b20, kTellTeleported = 0x589800;
inline constexpr addr kRunningSpeeds = 0x8c8958, kRunningAcceleration = 0x8c8aa8, kTeleportPanel = 0x8ddb28, kRayHitTable = 0x7bba20;
inline constexpr auto axes_of_stick = method<void(Hero*, Matrix*)>(0x4e36e0);
inline constexpr auto stands_after = plain<uint32_t(Hero*, float)>(0x4ec690);
inline constexpr auto unknown_4cc010 = method<void(Mover*, uint32_t, uint32_t)>(0x4cc010);
inline constexpr auto unknown_524920 = method<void(Fighter*, Hero*)>(0x524920), unknown_5248a0 = method<void(Fighter*, Hero*)>(0x5248a0);
inline constexpr auto unknown_517a60 = method<void(uint8_t*, Hero*)>(0x517a60);
inline constexpr auto for_all_who_see = method<void(uint8_t*, Hero*, addr)>(0x517890);
inline constexpr auto make_teleport_camera = method<uint8_t*(void*, uint8_t*, uint32_t)>(0x5ca500);
inline constexpr auto followed_camera = plain<void*()>(0x4d1020);
inline constexpr auto speed_of_game = plain<zge::x87()>(0x4d7f40);
inline constexpr auto set_speed_of_game = plain<void(float)>(0x4d7f30);
inline constexpr auto unknown_4eb3a0 = plain<uint32_t(Hero*, float)>(0x4eb3a0);
inline constexpr auto make_blow_query = method<void(void*)>(0x52faa0);
inline constexpr auto unknown_4e4f60 = method<void(Hero*, uint32_t)>(0x4e4f60);
inline constexpr auto set_velocity = method<void(Mover*, const Vector*)>(0x4e4f30);
inline constexpr auto turn_hero_to = method<void(Hero*, const Quaternion*)>(0x5cd3b0);
inline constexpr auto ends_within = plain<uint32_t(uint32_t, float)>(0x401990);
inline constexpr auto quaternion_around = plain<void(Quaternion*, const Vector*, int32_t)>(0x41bd60);
inline constexpr auto rotate = plain<void(Vector*, const Quaternion*, const Vector*)>(0x41c810);
inline constexpr auto time_of_animation = plain<uint32_t(uint32_t, float*)>(0x402020);
inline constexpr auto unknown_4ec6b0 = plain<void(Hero*)>(0x4ec6b0);
inline constexpr addr kUnknown4df9a0 = 0x4df9a0;
// The ice beam
inline constexpr addr kIceBeamTable = 0x7c4210, kIceBeamPhantomTable = 0x7c41c4, kIceMaterials = 0x7c4200, kBeamContactsTable = 0x7c4238;
inline constexpr Global<float> beam_step{0x82d358};
inline constexpr auto join_pictures = method<void(uint8_t*, uint8_t*)>(0x44e750);
inline constexpr auto set_picture_direction = method<void(uint8_t*, uint32_t, const Vector*)>(0x44ebb0);
// Wolverine's commands
inline constexpr addr kFighterBaseType = 0x8256dc;
inline constexpr addr kRememberRun = 0x594f30, kAskForDive = 0x595c10, kWarnOfAttack = 0x595bb0;
inline constexpr addr kWolverineBlows = 0x82c988, kDiveBlows = 0x7c3fe8, kPadButtons = 0x82d228, kUnknown4cc0d0Values = 0x8c8950, kWolverineCommandsTable = 0x7c4044, kWolverineListenerTable = 0x7c4038;
inline constexpr addr kSlowsOnlyOthers = 0x8c6314, kUnknown8dde6c = 0x8dde6c;
inline constexpr Global<Ptr<uint8_t>> unknown_8ddb54{0x8ddb54};
inline constexpr Global<Ptr<uint8_t>> health_panel{0x8ddb28};
inline constexpr auto find_enemy = plain<Fighter*(const Vector*, const Vector*, float, float, uint32_t, uint32_t, uint32_t, Hero*)>(0x4e2800);
inline constexpr auto find_enemy_that = plain<Fighter*(Hero*, const Vector*, float, float, float, addr, void*)>(0x4e1f30);
inline constexpr auto tell_enemies = plain<void(const Vector*, const Vector*, float, float, Hero*, addr, void*)>(0x4e2840);
inline constexpr auto normalize = plain<zge::x87(Vector*, const Vector*)>(0x405020);
inline constexpr auto part_finished = plain<uint32_t(uint32_t, uint32_t)>(0x401930);
inline constexpr auto last_run = plain<uint32_t(uint32_t)>(0x403370);
inline constexpr auto add_named_layer = plain<uint32_t(uint32_t, uint32_t)>(0x417850);
inline constexpr auto add_pose_step = plain<uint32_t(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, float)>(0x41b920);
inline constexpr auto forget_unknown_90 = plain<void(Hero*)>(0x4eb3e0);
inline constexpr auto face_at = plain<void(Hero*, const Vector*)>(0x4ebde0);
inline constexpr auto unknown_4cc0d0 = method<zge::x87(Mover*, uint32_t)>(0x4cc0d0);
inline constexpr auto closest_observer = method<void*(void*, Hero*)>(0x517580);
inline constexpr auto make_say = method<void(void*, uint32_t)>(0x523be0);
inline constexpr auto stop_effect = method<void(uint32_t)>(0x44e950);
inline constexpr auto set_speed_of_player = plain<void(float)>(0x4d7f50);
inline constexpr auto slowed_time = method<zge::x87(WolverineCommands*, float)>(0x595d80);
inline constexpr port::OriginalAt<uint32_t(uint32_t), port::At::Eax, port::At::Eax> is_finisher{0x594ef0};
inline constexpr port::OriginalAt<void(uint32_t, Hero*), port::At::None, port::At::Eax, port::At::Edi> hold_objects{0x59a5d0};
inline constexpr auto release_objects = plain<void(Hero*, void*)>(0x59a660);
inline constexpr auto pop_camera = method<void(uint8_t*)>(0x5c13b0);
inline constexpr auto unknown_5db3d0 = method<void(Hero*)>(0x5db3d0);
inline constexpr auto trigger_of = method<uint32_t(WolverineCommands*, uint32_t)>(0x5954e0);
inline constexpr auto unknown_595190 = method<uint32_t(WolverineCommands*, float)>(0x595190), unknown_596f30 = method<uint32_t(WolverineCommands*, float)>(0x596f30);
inline constexpr auto unknown_5969a0 = method<uint32_t(WolverineCommands*, float)>(0x5969a0), unknown_599080 = method<uint32_t(WolverineCommands*, float)>(0x599080);
inline constexpr auto unknown_59b8a0 = method<uint32_t(WolverineCommands*, float)>(0x59b8a0);
inline constexpr auto unknown_58b580 = method<uint32_t(Commands*)>(0x58b580);
inline constexpr auto has_arrived = plain<uint32_t(Mover*)>(0x4ee3a0);
inline constexpr auto grabs_next_wall = method<uint32_t(Commands*)>(0x58ce30);
inline constexpr auto begin_way = plain<uint32_t(Hero*, const Vector*, float, uint32_t)>(0x4ee660);
inline constexpr auto can_go = plain<uint32_t(Hero*, const Vector*, float)>(0x4ee230);
inline constexpr auto stop_ignoring = method<void(Capsule*, addr)>(0x522ef0);
inline constexpr auto turn_about_y = plain<void(Vector*, const Vector*, int32_t)>(0x40f8f0);
inline constexpr auto properties_of_place = plain<uint32_t(uint32_t, uint32_t)>(0x4dc650);
inline constexpr auto find_next_wall = plain<uint32_t(Hero*, Vector*, uint32_t, uint32_t, float, uint32_t)>(0x4dec20);
inline constexpr auto find_wall = plain<uint32_t(Hero*, Vector*, Vector*, uint8_t*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t)>(0x4de9c0);
inline constexpr Global<uint32_t> unknown_8bd9fc{0x8bd9fc};

// Projectiles
inline constexpr addr kProjectileDefinitions = 0x82d360, kStraightFlightTable = 0x7c45a4, kGuidedFlightTable = 0x7c45c0, kProjectileFilterType = 0x8256b4;
inline constexpr addr kProjectileKindTables = 0x7c45dc, kProjectileKindTableSize = 0x30;
inline constexpr Global<Ptr<ProjectileFlight>> straight_flight{0x8cfe38}, guided_flight{0x8cfe3c};
inline constexpr Global<Ptr<ProjectilePool>> projectile_pools{0x8cfe40};
inline constexpr Global<zge::List> flying_projectiles{0x8c3ba4}, free_projectiles{0x8c3bb0};
inline constexpr Global<Ptr<FlyingProjectile>> all_projectiles{0x8c3bbc};
inline constexpr Global<uint32_t> projectile_updates{0x8c3bc0};
inline constexpr Global<uint8_t> projectiles_end{0x8c3bc4};
inline constexpr auto weapon_definitions = plain<void*()>(0x50fa30);
inline constexpr auto weapon_definition = method<addr(void*, addr name)>(0x511fc0);
inline constexpr auto replace_object = method<void(SceneInstance*, uint32_t name, uint32_t object)>(0x43d560);
inline constexpr auto first_moved_object = plain<uint32_t(SceneInstance*, uint32_t)>(0x4df9c0);
inline constexpr auto make_flying_sounds = method<void(uint8_t*)>(0x4daa20), destroy_flying_sounds = method<void(uint8_t*)>(0x4daa80);
inline constexpr auto start_flying_sound = method<void(uint8_t*, uint8_t*, const Vector* from, const Vector* velocity)>(0x609a80);
inline constexpr auto move_flying_sound = method<void(uint8_t*, uint8_t*, float, const Vector*, uint32_t)>(0x609b70);
inline constexpr auto end_flying_sound = method<void(uint8_t*, uint8_t*, const Vector*, uint32_t, uint32_t material, uint32_t, uint32_t)>(0x607190);
inline constexpr auto set_sound_strength = method<void(uint8_t*, uint8_t*, float)>(0x53b890);
inline constexpr auto material_of_kind = plain<uint32_t(uint32_t)>(0x5ff5e0);
inline constexpr auto material_number = plain<uint32_t(Collidable*, uint32_t part)>(0x4578d0);
inline constexpr auto body_of = plain<addr(Collidable*)>(0x41e3d0);
inline constexpr auto meeting_place = plain<uint32_t(Vector*, const Vector* from, float speed, const Vector* target, const Vector* its_velocity)>(0x4e1260);
inline constexpr auto turn_about = plain<void(Vector*, const Vector*, const Vector* axis, float degrees)>(0x4e1720);
inline constexpr auto matrix_along = plain<void(Matrix*, const Vector*)>(0x5b2700);
inline constexpr auto reset_figure = plain<void(uint32_t)>(0x4dfb70);
inline constexpr auto move_model = plain<void(uint32_t, const Vector*)>(0x40cf30);
inline constexpr auto trail_of_projectile = plain<uint8_t*(uint32_t name, uint32_t figure)>(0x51fd50);
// Particles, marks of hits, boulders of ice
inline constexpr addr kParticleEffectTable = 0x7c5ad4, kIceBoulderTable = 0x7c578c, kIceBoulderHealthTable = 0x7c5754, kIceBoulderParticles = 0x8d086c, kArmedIceBoulders = 0x8d0858;
inline constexpr auto release_particles = plain<void(uint32_t)>(0x441340), start_particles = plain<void(uint32_t)>(0x441810);
inline constexpr auto set_particle_count = plain<void(uint32_t definition, uint32_t)>(0x440de0);
inline constexpr auto find_particles = plain<uint32_t(uint32_t)>(0x440d30), copy_particles = plain<uint32_t(uint32_t)>(0x440c70), skin_of_particles = plain<uint32_t(uint32_t)>(0x440da0), load_particles = plain<uint32_t(uint32_t)>(0x4415a0);
inline constexpr auto make_particles = plain<uint32_t(uint32_t definition, uint32_t skin)>(0x441200);
inline constexpr auto move_particles = plain<void(uint32_t, const Matrix*)>(0x4416f0);
inline constexpr Global<int32_t> bullet_mark_count{0x8d0758}, scratch_count{0x8d075c};
inline constexpr Global<Ptr<BulletMark>> bullet_marks{0x8d0760};
inline constexpr Global<Ptr<Scratch>> scratches{0x8d0764};
inline constexpr auto matrix_away = plain<void(Matrix*, const Vector*)>(0x5b24d0);
inline constexpr Global<uint32_t> ice_boulders_made{0x8d08ac}, next_ice_boulder{0x8d08b0}, ice_boulder_listener{0x8d08b4}, ice_boulder_group{0x8d08b8}, ice_boulder_layer{0x82d8e0};
inline constexpr auto construct_destructible = method<void(Destructible*, uint32_t, uint32_t)>(0x4f71c0);
inline constexpr auto destroy_destructible = method<void(Destructible*)>(0x4f6440);
inline constexpr auto destructible_message = method<uint32_t(Destructible*, uint32_t, uint32_t)>(0x4f62e0);
inline constexpr auto show_node = plain<void(uint32_t, uint32_t on, uint32_t)>(0x42f180), enable_node = plain<void(uint32_t, uint32_t on, uint32_t)>(0x457670);
inline constexpr auto make_orthogonal = plain<void(Matrix*, const Matrix*)>(0x434460);
inline constexpr auto scale_model = plain<void(uint32_t, const Vector*)>(0x40d430);
inline constexpr auto set_model_opacity = plain<void(uint32_t, uint32_t)>(0x411f40);
inline constexpr auto update_node_figure = plain<void(uint32_t, uint32_t, uint32_t)>(0x457130);
inline void tell_ice_boulder_listener(addr function, uint32_t argument) { port::Original<void(uint32_t)>{"xmen", function, port::Convention::Cdecl}(argument); }
// Where Nightcrawler vanishes
inline constexpr Global<Ptr<TeleportSmoke>> teleport_smokes{0x8d06a0}, current_smoke{0x8d0698};
inline constexpr Global<uint32_t> current_smoke_index{0x8d06a4}, smoke_uses_voice{0x8d069c};
inline constexpr Global<uint32_t[4]> nightcrawler_materials{0x8d0684};
inline constexpr Global<float> time_since_appearing{0x8d0694}, nightcrawler_opacity{0x82d8ac};
inline constexpr auto start_smoke_particles = method<void(TeleportSmoke*, Hero*)>(0x5a2d30);
inline constexpr auto end_smoke_particles = method<void(TeleportSmoke*, Hero*)>(0x5a29f0);
inline constexpr auto make_mesh_node = plain<uint32_t(uint32_t, uint32_t)>(0x42d8f0);
inline constexpr auto destroy_node = plain<void(uint32_t, uint32_t)>(0x42de60);
inline constexpr auto colour_of_material = plain<uint32_t(uint32_t, uint32_t name)>(0x46cc00);
inline constexpr auto set_node_matrix = plain<void(uint32_t, const Matrix*)>(0x42e860);
// Sounds and pictures of characters
inline constexpr addr kModelHolderTable = 0x7bb16c, kNoText = 0x7f7c8a, kStepPools = 0x82d8b0;
inline constexpr Global<Ptr<zge::HashTable>> events_being_read{0x8d0744};
inline constexpr Global<zge::HashTable> character_effects{0x8d073c};
inline constexpr Global<uint32_t> effect_files{0x8c1850}, chosen_hero{0x8bda00};
inline constexpr Global<Ptr<Blur>> blur{0x8d0738};
inline constexpr Global<Ptr<uint8_t>> screen_effects{0x8bdd48};
inline constexpr auto take_holder = [] { return plain<uint32_t*(uint32_t)>(0x44ddf0)(40); };
inline constexpr auto make_holder = method<void(uint32_t*, uint32_t model, uint32_t, uint32_t)>(0x46b830);
inline constexpr auto set_scope_library = plain<void(uint32_t)>(0x409fa0);
inline constexpr auto read_effects_file = method<void(uint32_t, const char*, uint32_t, uint32_t)>(0x4d6d60);
inline constexpr auto add_library = method<void(uint8_t*, uint32_t, addr)>(0x4d45b0);
inline constexpr auto scene_of_library = plain<const void*(uint32_t library, uint32_t name)>(0x4313d0);
inline constexpr auto sounds_of_attack = plain<uint32_t(uint32_t name, uint32_t library)>(0x6014c0);
inline constexpr auto sounds_of_surface = method<const void*(uint32_t, uint32_t surface, uint32_t otherwise)>(0x601480);
inline constexpr auto stand_on = plain<void(Matrix*, const Vector* up)>(0x4e00d0);
inline constexpr auto animation_banks = plain<uint32_t()>(0x432540);
inline constexpr auto load_animations = plain<uint32_t(uint32_t banks, uint32_t name)>(0x432820);
inline constexpr auto end_screen_blur = method<void(uint8_t*)>(0x5c0e40);
inline constexpr auto set_screen_blur = method<void(uint8_t*, uint32_t)>(0x5c0e70);
inline constexpr auto begin_screen_blur = method<void(uint8_t*, uint32_t)>(0x5c1240);
// Strips
inline constexpr addr kStripPools = 0x82da00, kDrawStretched = 0x5b4790, kDrawTiled = 0x5b47b0, kSpriteStripSource = 0x7c5f1c, kSpriteStripText = 0x7c5f54;
inline constexpr Global<zge::ClassPool> sprite_strips{0x8d5a08};
inline constexpr auto allocate_draw_memory = plain<uint32_t(uint32_t bytes, uint32_t line, addr text)>(0x46bce0);
inline constexpr auto free_draw_memory = plain<void(uint32_t)>(0x46bd00);
inline constexpr auto matrix_of_camera = plain<const Matrix*(uint32_t camera, uint32_t kind)>(0x40ef90);
inline constexpr Global<zge::ClassPool> lightning_strips{0x8d0714};
// The marker of a target
struct MarkerTriangle { uint32_t unknown_00; Ptr<ScreenPoint> corners[3]; };
inline constexpr addr kNavMarkerTable = 0x7c5e1c, kDrawMarker = 0x5acd60, kNavMarkerSource = 0x7c5e24;
inline constexpr Global<uint32_t> screen_width{0x85cd9c}, screen_height{0x85cda0}, marker_color{0x82d9bc}, visible_marker_color{0x82d9c0};
inline constexpr Global<MarkerTriangle> marker_triangle{0x8d1110};
inline constexpr Global<ScreenPoint[3]> marker_corners{0x8d10b0};
inline constexpr auto angle_of_camera = plain<uint32_t(uint32_t)>(0x40eda0);
inline constexpr auto place_on_screen = plain<void(uint32_t camera, const Vector*, Vector* to, uint32_t)>(0x45de30);
inline constexpr auto draw_triangles = plain<void(uint32_t, const void*, uint32_t, uint32_t)>(0x44b430);
// Small effects
inline constexpr Global<PhysicsArray<Ptr<PictureFade>>> picture_fades{0x82d990};
inline constexpr Global<PhysicsArray<Ptr<uint8_t>>> all_beams{0x82d950};
inline constexpr Global<float> added_meshes{0x85d224}, subtracted_meshes{0x85d228};
inline constexpr auto update_beam = method<void(void*, float)>(0x5a95c0);
inline constexpr auto find_picture = plain<const void*(uint32_t name)>(0x45e2e0);
inline constexpr auto show_empty_picture = plain<void(uint32_t, uint32_t)>(0x421930);
inline constexpr auto set_bloom_strength = plain<void(float)>(0x4743c0), set_bloom_extreme = plain<void(float)>(0x4743d0), set_bloom_light = plain<void(float)>(0x4743e0);
inline constexpr auto set_saturation_color = plain<void(float)>(0x473690), set_saturation_alpha = plain<void(float)>(0x4736a0), set_saturation_added = plain<void(float)>(0x4736b0);
inline constexpr auto set_added_particles = plain<void(float)>(0x46d6c0), set_merged_particles = plain<void(float)>(0x46d6d0), set_subtracted_particles = plain<void(float)>(0x46d6e0);
inline constexpr auto set_picture_curve = plain<void(float brightness, float contrast, float gamma)>(0x46cfe0);
// Pictures on walls
inline constexpr addr kDrawWallPictures = 0x5ae240, kWallPictureSource = 0x7c5ed0;
inline constexpr Global<Ptr<PatchPool>> patch_pool{0x8d5990};
inline constexpr Global<Ptr<CornerRing>> corner_ring{0x8d5994};
inline constexpr Global<uint32_t> wall_picture_listener{0x8d5998};
inline constexpr auto matrix_from_physics = plain<void(Matrix* to, const Matrix* from)>(0x4577d0);
inline constexpr auto take_patch_over = method<void(void*, Patch*)>(0x5adce0);
// Iceman's trail
inline constexpr auto count_skeleton_bones = plain<uint32_t(uint32_t)>(0x45b170);
inline constexpr addr kIceBoulderKind = 0x7acddc, kBreakPiece = 0x5aab20, kDropBroken = 0x5ab1f0;
inline constexpr Global<uint32_t> checked_part{0x8d10ac};
inline constexpr auto make_component = method<uint32_t(uint8_t*, const char* kind, const char* name, uint32_t node)>(0x41dd60);
inline constexpr auto find_skeleton = plain<uint32_t(uint32_t name, uint32_t)>(0x45acd0);
inline constexpr auto find_camera = plain<uint32_t(uint32_t)>(0x40f5f0), select_geometry = plain<uint32_t(uint32_t name)>(0x4500a0);
inline constexpr auto bone_names = plain<void(uint32_t skeleton, uint32_t*)>(0x45b7c0);
inline constexpr auto set_bone_place = plain<void(uint32_t, const Vector*)>(0x41a520);
inline constexpr auto look_of_node = plain<uint8_t*(uint32_t)>(0x42f340);
inline constexpr auto count_materials = plain<uint32_t(uint8_t*)>(0x46cbf0);
inline constexpr auto first_material = plain<uint32_t(uint32_t, uint32_t)>(0x43df30);
inline constexpr auto run_of_material = plain<float*(uint32_t)>(0x43df50);
inline constexpr auto put_anchor = method<void(IceAnchor*, const Vector*, float)>(0x5aa870);
inline constexpr auto update_anchor = method<void(IceAnchor*, float)>(0x5ab2a0);
// Elements of effects and their functions
struct JointSearches { float average; uint32_t steps, searches; };
inline constexpr addr kDirectorElementTable = 0x7c649c, kTargetElementTable = 0x7c6c84, kSoundElementTable = 0x7c6bfc, kElementSoundsTable = 0x7c6bf4;
inline constexpr addr kMarkElementTable = 0x7c6b6c, kLightElementTable = 0x7c67c4, kModelElementTable = 0x7c69d4, kTransformElementTable = 0x7c6e1c, kEmitterElementTable = 0x7c668c;
struct Prefix { addr text; uint32_t length; };
struct GroupStarts { float time, pause; };         // while a group starts
inline constexpr addr kEmitterDefinitionTable = 0x7c62a0, kModelDefinitionTable = 0x7c626c, kEmitterText = 0x7c6260, kModelText = 0x7c6294, kAnyOptionText = 0x7c6fb4;
inline constexpr addr kTurnOnIfNamed = 0x5c0760, kStartPartOfGroup = 0x5c0790, kCollectChildren = 0x44df80;
inline constexpr Prefix kParticlesPrefix{0x7c62f4, 7}, kModelPrefixes[] = {{0x7c62e8, 8}, {0x7c62d8, 15}, {0x7c62c8, 15}}; // ZPEdef_; PropDef_, AnimObjPropDef_, dynamicPropDef_
inline constexpr Global<GroupStarts> group_starts{0x8d60d4};
inline constexpr auto compare_some = plain<int32_t(const char*, const char*, uint32_t)>(0x407670);
inline constexpr auto compare_text = plain<int32_t(const char*, const char*)>(0x407650);
inline constexpr auto create_definition = method<void(void*, uint32_t name)>(0x45e190);
inline constexpr auto end_definition = method<void(void*)>(0x45e220);
inline constexpr auto hold_definition = method<void(void*)>(0x45e2c0);
inline constexpr auto create_model_definition = method<void(void*, uint32_t shape, uint32_t name)>(0x5b8140);
inline constexpr auto allocate_definition = plain<void*(uint32_t bytes, uint32_t line, addr text)>(0x46bd10);
inline constexpr auto free_definition = plain<void(void*)>(0x46bd30);
inline constexpr auto time_of_particles = plain<x87(uint32_t)>(0x4417f0);
inline constexpr auto shared_of_effect = plain<addr(void*)>(0x44f6f0);
inline constexpr auto visit_children = method<uint32_t(void*, addr visitor, const void*)>(0x44d3d0);
inline constexpr addr kActionElementTable = 0x7c6304, kBeamElementTable = 0x7c638c, kLightningElementTable = 0x7c68ac;
inline constexpr addr kActOnObject = 0x5b86e0, kAddEffectToBeam = 0x5b9420, kAddEffectToLightning = 0x5bca20, kLightningBones = 0x82dcf8, kLightningBonesText = 0x7c688c;
inline constexpr Global<zge::ClassPool> action_elements{0x8d5b98}, beam_elements{0x8d5bc0}, lightning_elements{0x8d5e68};
inline constexpr Global<uint32_t> lightning_bone_count{0x82dd88}, current_camera{0x4bdf408};
inline constexpr Global<float> beam_mark_pause{0x82db40}, beam_mark_way{0x82db44};
inline constexpr auto get_bone_place = plain<void(uint32_t model, uint32_t bone, Vector*, uint32_t)>(0x4589a0);
inline constexpr auto modifier_of_part = method<addr(void*, uint32_t kind)>(0x44f0a0);
inline constexpr auto unknown_44e890 = method<void(void*)>(0x44e890);
inline constexpr auto unknown_44e8b0 = method<void(void*, uint32_t)>(0x44e8b0);
inline constexpr auto restart_effect = method<void(void*, uint32_t)>(0x44ea10);
inline constexpr auto forget_tracer = plain<void(Ptr<Tracer>*)>(0x5b7880);
inline constexpr auto set_tracer_ends = method<void(Tracer*, const Vector*, const Vector*)>(0x5b5ea0);
inline constexpr addr kAdsrTable = 0x7c6ea4, kCurveTable = 0x7c6ed0, kPerlinTable = 0x7c6efc, kSineTable = 0x7c6f34, kSwitchTable = 0x7c6f5c;
inline constexpr addr kStopEffectOf = 0x5bf800, kPlaceParticle = 0x5ba970, kEmitterBones = 0x82dbb8, kSerpentEmitterBones = 0x82dbe8, kEmitterCloneText = 0x7c66f4;
inline constexpr uint32_t kOpacityName = 0x4614c1;
inline constexpr Global<zge::ClassPool> director_elements{0x8d5c08}, emitter_elements{0x8d5c3c}, light_elements{0x8d5e44}, model_elements{0x8d5eb0}, mark_elements{0x8d5f1c}, sound_elements{0x8d5f40}, target_elements{0x8d5f6c}, transform_elements{0x8d5fd8};
inline constexpr Global<zge::ClassPool> adsr_functions{0x8d5ffc}, curve_functions{0x8d6020}, perlin_functions{0x8d6044}, sine_functions{0x8d6068}, switch_functions{0x8d608c};
inline constexpr Global<uint32_t[3]> targets{0x8d5f64};
inline constexpr Global<JointSearches> joint_searches{0x8d5c2c};
inline constexpr Global<uint32_t> step_number{0x4bdf17c}, emit_rate_name{0x4ab10ac};
inline constexpr Global<float> effect_seconds{0x4aaf4b0};
inline void set_table(void* object, addr table) { guest::ref<uint32_t>(guest::to_guest(object)) = table; }
inline constexpr auto create_effect_function = method<void*(void*, void*, uint32_t, uint32_t)>(0x476ad0);
inline constexpr auto end_effect_function = method<void(void*)>(0x476bb0);
inline constexpr auto step_effect_function = method<uint32_t(void*, float)>(0x476a60);
inline constexpr auto write_effect_number = method<void(void*, float)>(0x476be0);
inline constexpr auto is_part_on = method<uint32_t(void*)>(0x44f540);
inline constexpr auto find_in_table = plain<addr(void*, uint32_t)>(0x404e00);
inline constexpr auto next_in_table = plain<addr(addr)>(0x404e30);
inline constexpr auto clear_entry = plain<void(void*)>(0x404d40);
inline constexpr auto add_entry = plain<void(void*, void*)>(0x404d60), remove_entry = plain<void(void*, void*)>(0x404da0);
inline constexpr auto read_sounds = method<void(void*, uint32_t)>(0x50f200);
template <class T> T* make_light(uint32_t kind) { return plain<T*(uint32_t)>(0x461b50)(kind); }
inline constexpr auto update_modifiers = method<void(void* element, float seconds)>(0x4759a0); // for a frame that has to be exact
inline constexpr auto place_light = plain<void(void*)>(0x4617c0), destroy_light = plain<void(void*)>(0x461d80);
inline constexpr auto mark_light_area = plain<void(void*, uint32_t)>(0x476550);
inline constexpr auto unknown_43ee30 = plain<void(uint32_t)>(0x43ee30);
inline constexpr auto set_draw_phase = plain<void(uint32_t, uint32_t)>(0x42f210);
inline constexpr auto to_physics = plain<void(Vector*, const Vector*)>(0x41d8a0);
inline constexpr auto rotation_to_physics = plain<void(Vector*, const Quaternion*)>(0x46b6b0);
inline constexpr auto place_body = method<void(addr, const Vector*, const Vector*)>(0x6fadd0);
inline constexpr auto make_object_holder = method<void*(void*, void*, addr, void*)>(0x43b0e0);
inline constexpr auto find_object_of_level = plain<addr(uint32_t scene, uint32_t name, uint32_t*, uint32_t*, uint32_t)>(0x5e5660);
inline constexpr auto round_down = plain<x87(double)>(0x775a0a);
inline constexpr auto get_particle_place = plain<void(uint32_t, Vector*)>(0x443480);
inline constexpr auto make_particle = plain<uint32_t(uint32_t, const void* place_and_velocity)>(0x444e50);
inline constexpr auto choose_particle_velocity = plain<void(uint32_t, Vector*)>(0x4437c0);
inline constexpr auto set_particle_placer = plain<void(uint32_t, addr)>(0x443e90);
inline constexpr auto set_particle_owner = plain<void(uint32_t, void*)>(0x443ea0);
inline constexpr auto particle_owner = plain<addr(uint32_t)>(0x443eb0);
inline constexpr auto restart_particles = plain<void(uint32_t, uint32_t)>(0x445050);
inline constexpr auto unknown_441800 = plain<uint32_t(uint32_t)>(0x441800);
inline constexpr auto count_of_particles = plain<uint32_t(uint32_t)>(0x440dc0);
inline constexpr auto rate_of_particles = plain<x87(uint32_t)>(0x440dd0);
inline constexpr auto are_particles_endless = plain<uint32_t(uint32_t)>(0x440e00), name_of_particles = plain<uint32_t(uint32_t)>(0x440e10);
inline constexpr auto name_particles = plain<void(uint32_t, uint32_t)>(0x440e20);
inline constexpr auto set_particle_number = plain<void(uint32_t, uint32_t which, float)>(0x440e30);
inline constexpr auto destroy_particles = plain<void(uint32_t)>(0x441340), destroy_particle_definition = plain<void(uint32_t)>(0x440c10);
// Tracers, pictures, the fading hero and the Silver Samurai
struct TracerCorner { Vector place; float u, v; uint8_t color[4]; uint32_t unknown_1c; };
struct CornerStrip { uint32_t material; Ptr<Ptr<TracerCorner>> corners; uint32_t count; };
struct HeroFadeState { uint32_t phase; Ptr<HeroFade> particles; uint32_t comes_back, active; float speed, to, now; }; // phase: 1 gone, 2 on the way, 3 on the way back
struct SilverSamurai { uint8_t unknown_00[0x70]; float time, vanish_seconds; uint32_t materials[4]; };
inline constexpr addr kDrawTracers = 0x5b7840, kTracerSource = 0x7c6230, kTracerObjectTable = 0x7c61dc, kLocatorTable = 0x7c618c, kTracerObjectType = 0x82da9c;
inline constexpr Global<Ptr<Tracers>> tracers{0x8d5b90};
inline constexpr Global<uint32_t> tracer_type{0x8d5b94}, unknown_8d5b88{0x8d5b88};
inline constexpr Global<TracerCorner[0x200]> tracer_corners{0x8d1190};
inline constexpr Global<Ptr<TracerCorner>[0x200]> tracer_corner_list{0x8d5190};
inline constexpr Global<HeroFadeState> hero_fade_state{0x8d5a2c};
inline constexpr Global<Vector> usual_light{0x82da20};
inline constexpr Global<Ptr<SilverSamurai>> silver_samurai{0x8d5a48};
inline constexpr Global<PhysicsArray<Ptr<SamuraiTeleport>>> samurai_teleports{0x82da34};
inline constexpr Global<PhysicsArray<uint32_t>> unknown_82da68{0x82da68};
inline constexpr auto draw_strips = plain<void(uint32_t, const void*, uint32_t, uint32_t)>(0x44b450);
inline constexpr auto allocate_block = plain<void*(uint32_t)>(0x4096e0);
inline constexpr auto free_block_of = plain<void(void*, uint32_t)>(0x405ca0);
inline constexpr auto color_property = plain<void(uint32_t, uint32_t, uint32_t, void*)>(0x434a20);
inline constexpr auto text_property = plain<void(uint32_t, uint32_t, uint32_t, char*)>(0x434a70);
inline constexpr auto find_child = plain<uint32_t(uint32_t, uint32_t)>(0x40db80);
inline constexpr auto name_entity = method<void(void*, const char*)>(0x412020);
inline constexpr auto create_entity_from = method<void(void*, const char*, const void*)>(0x412070);
inline constexpr auto set_model_flag_18 = plain<void(uint32_t, uint32_t)>(0x42e840), set_node_kind = plain<void(uint32_t, uint32_t)>(0x42f1d0);
inline constexpr auto set_size = plain<void(uint32_t, const Vector*)>(0x41a550);
// Electricity, noise and colours
inline constexpr uint32_t kCurves = 8, kCurveSteps = 32;
inline constexpr addr kElectricityAgain = 0x5a6490, kElectricitySource = 0x7c58a0, kLocatorText = 0x7c58d8, kColorEffectTable = 0x7c5f10;
inline constexpr Global<uint32_t> electricity_listener{0x8d0dd0}, bolt_count{0x8d0dcc};
inline constexpr Global<PhysicsArray<Ptr<uint8_t>>> bolts{0x82d924};
inline constexpr Global<Ptr<Noise>> noise{0x8d0dc4};
inline constexpr Global<Ptr<float>[kCurves]> rough_curves{0x8d0da4}, smooth_curves{0x8d0d84};
inline constexpr Global<PhysicsArray<Ptr<ColorSet>>> color_sets{0x82d9e8};
inline constexpr Global<PhysicsArray<Ptr<ColorEffect>>> color_effects{0x82d9f4};
inline constexpr auto destroy_locator = plain<void(Entity*)>(0x50d270);
inline constexpr auto end_bolt = method<void(uint8_t*)>(0x5a63c0);
inline constexpr auto update_bolt = method<uint32_t(uint8_t*, float*)>(0x5a8190);
inline constexpr auto make_screen_effect = plain<uint32_t(uint32_t name, const void*)>(0x423310);
inline constexpr auto change_screen_effect = plain<void(uint32_t, const void*)>(0x4233d0);
inline constexpr auto remove_screen_effect = plain<void(uint32_t)>(0x423410);
inline constexpr auto unknown_45df70 = plain<void(uint32_t camera, uint32_t)>(0x45df70), unknown_45df80 = plain<void(uint32_t camera, uint32_t)>(0x45df80);
inline constexpr auto unknown_475500 = plain<void()>(0x475500), unknown_4cb480 = plain<void()>(0x4cb480), unknown_4cb4e0 = plain<void()>(0x4cb4e0), unknown_4cb470 = plain<void()>(0x4cb470), unknown_4cb4d0 = plain<void()>(0x4cb4d0);
inline constexpr auto unknown_4cb550 = plain<void(float)>(0x4cb550), unknown_4cb780 = plain<void(float)>(0x4cb780);
// Lightning
inline constexpr addr kStormLightningTable = 0x7c5824, kIdleText = 0x7bb5c4, kSoundLibrary = 0x82f5b8, kSoundsType = 0x82d904, kArcSoundsType = 0x8231b8;
inline constexpr Global<uint32_t> storm_mode{0x8ce6a4}, electric_arc_count{0x8d0ddc};
inline constexpr Global<float> storm_mode_time{0x8ce6a0}, storm_mode_part{0x8ce69c};
inline constexpr Global<uint8_t> storm_is_ready{0x82d900};
inline constexpr Global<Ptr<Entity>> storm_locator{0x8d0dc8};
inline constexpr Global<Ptr<StormLightning>> storm_lightning{0x8d0dd4};
inline constexpr Global<Ptr<uint8_t>> arc_sounds{0x8d0dd8};
inline constexpr Global<Ptr<ElectricArc>[305]> electric_arcs{0x8d08c0};
inline constexpr auto random_place_around = plain<void(Vector*, const Vector*, float)>(0x4e0500);
inline constexpr auto middle_of = method<void(Entity*, Vector*)>(0x45e380);
inline constexpr auto fill_target_list = method<void(addr*)>(0x519c70);
inline constexpr auto show_storm_power = plain<void(float)>(0x6174e0);
inline constexpr auto is_out_of_view = plain<uint32_t(const void* view, const Vector* sphere)>(0x45c850);
inline constexpr auto find_sounds = plain<uint32_t(addr library, uint32_t name)>(0x5ea660);
inline constexpr auto find_node = plain<uint32_t(uint32_t name)>(0x42d580);
inline constexpr auto owner_of_body = plain<void*(addr)>(0x41e450);
// The times of finishing moves
inline constexpr addr kCriticalSectionTable = 0x7c4154, kCriticalSetTable = 0x7c415c, kCriticalTimesTable = 0x7c41b0;
// Tuning values
template <class T> struct Tuning {
    addr at;
    operator T() const { return guest::ref<T>(at); }
};
// How fast Iceman loses speed when he falls: set once, at the first use.
inline constexpr Global<uint32_t> slowing_known{0x8cfc9c};
inline constexpr Global<float> slowing{0x8cfc98};
inline constexpr Global<int32_t> steps_until_landed{0x82c83c};
inline constexpr Tuning<float> grind_radius{0x8c7078}, usual_flight_speed{0x8c8554}, iceman_reach{0x8d7f70}, iceman_angle_weight{0x8d7f88}, iceman_distance_weight{0x8d7fa0}, blow_push{0x82e710}, eye_height{0x7c3e64}, hail_angle{0x8c7ed0};
} // namespace xmn::heroes::original
