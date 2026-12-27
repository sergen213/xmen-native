#pragma once
#include <span>
// Functions and variables of the original program that this module still uses. Entries disappear with their rewrite.
#include <array>
#include "world/physics_original.h"
#include "zge/containers.h"

namespace xmn::zge { struct Pack; struct SceneObject; }

namespace xmn::world {
struct AIEntity;
struct Behavior;
struct Action;
struct TaskRunner;
struct ReactionSet;
struct BehaviorKind;
struct BehaviorTree;
struct BehaviorRecord;
struct BehaviorSettings;
struct CoverNode;
struct Team;
struct TeamManager;
struct SightManager;
struct Places;
struct AIPlaces;
struct Ray;
struct RayHits;
struct Gui;
struct CutScene;
struct LevelNames;
struct GameState;
struct PadInput;
struct PadState;
struct ProgramMode;
struct ViewAngle;
struct HeroFade;
struct Loader;
struct LoaderManager;
struct LoadingScreen;
struct SubtitleLine;
struct SubtitleStyle;
struct Player;
struct MissionInfo;
struct TargetInfo;
struct AttackInfo;
struct TaskData;
struct Setting;
struct RunningBehaviors;
struct ActionTimes;
struct BehaviorLibrary;
struct BehaviorRecords;
struct Entity;                                             // anything in the scene
struct MobileDefinitions;
struct Alarm;
struct Clocks;
struct Emitter;
struct StepTimer;
struct StepLog;
struct Globals;
struct ClothFigure;
struct AttackInfo;
struct ReactionSet;

// A text of the program, for original functions that take one.
struct OriginalText {
    addr at;
    operator const char*() const { return guest::ptr<const char>(at); }
};

namespace original {

// ---- engine
inline constexpr auto format_text = plain<const char*(const char* format, uint32_t)>(0x407610);  // one of four buffers in turn
inline constexpr auto dynamic_cast_to = plain<void*(void* object, int, addr from, addr to, int)>(0x7759f8);
inline constexpr auto normalized_ones = plain<float(Vec* to, const Vec* from)>(0x405020);
inline constexpr auto rotate_by = plain<void(Vec* to, const Vec* rotation, const Vec* from)>(0x41c810);
inline constexpr auto rotate_about_y = plain<void(Vec* to, const Vec* from, int32_t steps)>(0x40f8f0);
inline constexpr auto rotate_matrix = plain<void(Matrix* to, const Matrix* from, int32_t steps)>(0x410000);
inline constexpr auto playing_length = plain<x87(addr model)>(0x403290);
inline constexpr auto playing_time = plain<void(addr model, float* to)>(0x402020);
inline constexpr auto set_playing_time = plain<void(addr model, float)>(0x402070);
inline constexpr auto rotate_about_x = plain<void(Vec* to, const Vec* from, int32_t steps)>(0x40f870);
inline constexpr port::OriginalAt<x87(x87), port::At::St0, port::At::St0> arc_sine{0x7759fe}; // of the C library
inline constexpr auto update_figure = plain<void(addr model, int, int)>(0x457130);
inline constexpr auto matrix_along = plain<void(Matrix* to, Vec* direction)>(0x5b2700);
inline constexpr auto rotation_of = plain<void(Vec* quaternion, const Matrix*)>(0x41bf40);
inline constexpr auto matrix_from_physics = plain<void(Matrix* to, const Matrix* from)>(0x4577d0);
inline constexpr auto matrix_to_physics = plain<void(Matrix* to, const Matrix* from)>(0x457840);
inline constexpr auto find_animation = plain<void*(uint32_t name)>(0x4017b0);
inline constexpr auto animation_length = plain<x87(void* animation)>(0x41af20);
inline constexpr auto animation_finished = plain<int(addr model)>(0x4018d0);
inline constexpr auto find_path = plain<void*(uint32_t name)>(0x438f20);

// ---- navigation mesh
inline constexpr auto find_nav_node = plain<addr(addr start, const Vec* place, addr* two_nodes, int)>(0x437890);
inline constexpr auto nearest_nav_node = plain<addr(const Vec* place)>(0x437760);
inline constexpr auto nav_neighbour = plain<addr(addr node, uint32_t)>(0x437e40);

inline constexpr auto closest_point = plain<void(addr node, Vec* to, const Vec* from)>(0x437a30);
inline constexpr auto is_way_free = plain<int(const Vec* from, const Vec* way, float length, float step)>(0x438a00);
inline constexpr auto search_way = plain<void(void* way, uint32_t)>(0x437eb0);
inline constexpr auto stop_way_search = plain<void(void* way)>(0x437f60);
inline constexpr addr kWayCost = 0x437f90, kWalkTable = 0x7bc728;
inline uint32_t& corner_kind() { return guest::ref<uint32_t>(0x827d28); }
inline uint32_t& way_kind() { return guest::ref<uint32_t>(0x827d2c); }
inline Pool& walk_pool() { return guest::ref<Pool>(0x8ccdf0); }
inline float& flying_walk_speed() { return guest::ref<float>(0x827f88); }

// ---- paths of the level
inline constexpr auto path_flags = plain<uint32_t(addr path)>(0x438f40);
inline constexpr auto path_length = plain<x87(addr path)>(0x438f50);
inline constexpr auto nearest_segment = plain<uint32_t(addr path, const Vec* place)>(0x438fa0);
inline constexpr auto path_place = plain<const Vec*(addr path, float at)>(0x4391c0);
inline constexpr auto path_direction = plain<Vec*(addr path, float at)>(0x439390);
inline float& spline_approach_speed() { return guest::ref<float>(0x827b70); }
inline float& spline_braking() { return guest::ref<float>(0x827b74); }
inline float& spline_acceleration() { return guest::ref<float>(0x827b78); }
inline float& spline_speed_part() { return guest::ref<float>(0x8cc848); }     // for developers
inline float& spline_distance_part() { return guest::ref<float>(0x8cc84c); }
inline float& spline_near() { return guest::ref<float>(0x8cc87c); }
inline float& spline_patience() { return guest::ref<float>(0x8cc8c4); }
inline float& spline_vreg_approach_speed() { return guest::ref<float>(0x827ba4); }
inline const Vec& character_velocity(const void* character) { return guest::ref<Vec>(guest::ref<addr>(guest::to_guest(character) + 0xd0) + 0x360); }
inline int32_t& alarm_level() { return guest::ref<int32_t>(0x8cb478); }

// ---- places for the artificial intelligence

inline Places& places() { return guest::ref<Places>(0x8cb2c0); }
inline Ptr<AIPlaces>& ai_places() { return guest::ref<Ptr<AIPlaces>>(0x8cb488); }
inline constexpr auto collect_objects = plain<uint16_t(void* list, uint32_t type, uint32_t name)>(0x435160);
inline constexpr auto forget_objects = plain<void(void* list)>(0x435230);
inline constexpr auto for_each_nav_node = plain<void(addr visit, uint32_t)>(0x437de0);
inline constexpr auto nav_node_near = plain<const Vec*(const Vec* place, uint8_t kind)>(0x4377b0);
inline constexpr auto nav_node_at = plain<const Vec*(const Vec* place)>(0x437760);
inline constexpr addr kCollectPatrolPlace = 0x516a30, kLookOut = 0x519d90;

// ---- targets and teams
inline Ptr<SightManager>& sight_manager() { return guest::ref<Ptr<SightManager>>(0x8cb48c); }
inline Vec& local_result() { return guest::ref<Vec>(0x8cb490); }
inline Vec& local_turned() { return guest::ref<Vec>(0x8cb4a0); }
inline Vec& local_vector() { return guest::ref<Vec>(0x8cb4b0); }
inline Vec& local_inverse() { return guest::ref<Vec>(0x8cb4c0); }
inline constexpr auto conjugate = plain<void(Vec* to, const Vec* quaternion)>(0x41c160);
inline constexpr auto multiply_rotations = plain<void(Vec* to, const Vec* a, const Vec* b)>(0x41bc50);
inline constexpr addr kCalmSight = 0x51a150, kAlertSight = 0x519f60, kSightedEvent = 0x7babf0, kLostSightEvent = 0x7bac10;
inline constexpr auto find_bone = plain<addr(addr skeleton, uint32_t name)>(0x45b180);
inline constexpr auto bone_place = plain<void(addr skeleton, addr bone, const Vec* offset, Vec* to, int)>(0x45b1b0);
inline constexpr auto bone_matrix = plain<Matrix*(addr skeleton, addr bone, Matrix* to, int)>(0x45b370);
inline constexpr auto look_matrix = plain<Matrix*(Matrix* to, const Vec* from, const Vec* at, addr up)>(0x44c830);
inline constexpr auto invert = plain<Matrix*(Matrix* to, const Matrix*)>(0x410280);
inline constexpr auto is_teleporting = method<int(void* nightcrawler)>(0x5d6820);
inline Ptr<TeamManager>& team_manager() { return guest::ref<Ptr<TeamManager>>(0x8cc4fc); }
inline constexpr auto nearest_team = method<Team*(TeamManager*, AIEntity*, float within)>(0x52a9e0);

// ---- physics
inline constexpr addr kRayHitsTable = 0x7bba50, kNoRayHitsTable = 0x7bba20;
inline constexpr auto physics_world = plain<void*()>(0x41d7e0);
inline constexpr auto entity_of_ground = plain<void*(addr body)>(0x41e4f0);
// Havok keeps returned memory for itself. Its contents do not matter any more, but the comparison cannot know that.
inline float& floor_search_height() { return guest::ref<float>(0x8cc6c4); }
inline constexpr auto can_stand = plain<int(const Vec* place)>(0x438990);
inline constexpr auto target_speed_factor = plain<float(AIEntity*)>(0x52c0b0);
inline constexpr auto player_character = plain<void*(uint32_t)>(0x5cd600);
inline constexpr auto player_object = plain<addr(uint32_t)>(0x4da660);

// ---- tasks
inline constexpr auto game_registries = plain<addr()>(0x4cde30);
inline constexpr auto create_task = method<Action*(addr registry, uint32_t name, int)>(0x442340);
inline constexpr auto run_sequence = method<int(TaskRunner*)>(0x50e570);
inline constexpr auto runtime_type = plain<addr(void* object)>(0x775a1c);
inline constexpr auto type_name = method<const char*(addr type)>(0x775a16);
inline constexpr auto set_animation_speed = plain<void(addr model, float)>(0x401850);
inline constexpr auto animation_speed = plain<x87(addr model)>(0x401870);
inline constexpr auto skeleton_point = method<int(void* character, uint32_t bone, Vec* to)>(0x5cc4a0);
inline constexpr auto watch_player = plain<addr()>(0x516c30);
inline constexpr auto tell_alarm = method<void(addr, int)>(0x516bf0);
inline float& startle_distance() { return guest::ref<float>(0x8cc460); }
struct TaskKind { uint32_t priority, unknown_4, name, unknown_0c, next; };
inline TaskKind& task_kind(uint32_t task) { return guest::ref<TaskKind>(0x826fac + task * 20); }

// ---- drawing and effects
inline constexpr auto play_hit_effect = method<int(addr effects, void* hit, uint8_t)>(0x5a4a40);
inline constexpr auto play_blocked_effect = method<int(addr effects, const uint32_t* sound, const Vec* place, int, uint32_t material, int)>(0x5a4ea0);
inline constexpr auto middle_of = method<void(void* entity, Vec* to)>(0x45e380);
inline constexpr auto part_finished = plain<int(addr model, uint32_t part)>(0x401930);
inline constexpr auto set_visible = plain<void(addr model, int)>(0x40d580);
inline constexpr auto hide_parts = plain<void(addr model)>(0x402810);
inline constexpr auto show_parts = plain<void(addr model)>(0x402840);
inline constexpr auto set_opacity = plain<void(addr look, int)>(0x411f40);
inline constexpr auto look_of = method<addr(AIEntity*)>(0x4128d0);
inline constexpr auto name_of_figure = plain<const char*(addr model)>(0x40d5d0);
inline constexpr auto find_effect = plain<addr(uint32_t name)>(0x40bcf0);
inline constexpr auto effect_memory = plain<addr(uint32_t bytes)>(0x5e5440);
inline constexpr auto construct_effect = method<addr(addr memory, addr definition, int)>(0x5e5480);
inline constexpr auto ending_effect_memory = plain<addr(uint32_t bytes)>(0x5e5b50);
inline constexpr auto construct_ending_effect = method<addr(addr memory, addr definition, int)>(0x5e5a80);
inline constexpr auto attach_effect = method<void(addr effect, addr model, int)>(0x43bab0);
inline constexpr auto release_object = plain<void(addr)>(0x40a3b0);
inline constexpr auto start_figure_effect = method<void(addr effects, uint32_t name, addr model, addr* to, int)>(0x5a4bd0);
inline constexpr auto figure_effect = method<addr(addr effects, uint32_t name)>(0x5a4730);
inline constexpr auto effect_of_name = plain<addr(uint32_t name)>(0x44ea60);
inline constexpr auto hold_effect = method<void(addr* reference, addr)>(0x44f7b0);
inline constexpr auto drop_effect = method<void(addr* reference)>(0x44f790);
inline constexpr auto end_effect = method<void(addr)>(0x44e950);
inline constexpr auto pause_effect = method<void(addr, int)>(0x44e8d0);
inline constexpr auto destruct_event = method<void(void*)>(0x468fe0);
inline constexpr addr kDamageDoneEvent = 0x7bc318, kExchangeDoneEvent = 0x7bbf50, kActionTable = 0x7ad5e4;


// ---- effects
}
struct EffectOrder {                                       // VFXInstanceInfo: what shall be shown where
    addr table;
    uint8_t unknown_04[0x1c];
    uint32_t entry[8];                                     // of a table by name
    Matrix matrix;
    uint32_t unknown_80, name, owner;                      // owner: object that says where it is; deleted with the order
    addr definition;
    uint16_t flags;
    uint8_t unknown_92[14];
};
static_assert(offsetof(EffectOrder, owner) == 0x88 && sizeof(EffectOrder) == 0xa0);
namespace original {
inline constexpr addr kEffectOrderTable = 0x7bb1a4;
inline constexpr auto construct_hash_entry = plain<void(void*)>(0x404d40);
inline constexpr auto end_effect_at = method<void(addr effect, addr other)>(0x44e750);
inline constexpr auto set_effect_kind = method<void(addr effect, uint32_t)>(0x44e7f0);
inline constexpr auto tell_effect = method<void(addr effect, uint32_t name, const Vec* place)>(0x44ebb0);
inline uint32_t effect_in_air() { return guest::ref<uint32_t>(0x49c5240); }
inline uint32_t effect_on_wall() { return guest::ref<uint32_t>(0x49c5260); }
inline constexpr auto construct_effect_order = method<EffectOrder*(EffectOrder*, uint32_t name, addr owner)>(0x43b140);
inline constexpr auto figure_owner_memory = plain<addr()>(0x44ddf0);
inline constexpr auto construct_figure_owner = method<void(addr memory, addr model, int, int)>(0x46b830);
inline constexpr addr kFigureOwnerTable = 0x7bb16c;
inline constexpr auto advance_effect = method<void(addr effect, float seconds)>(0x44e570);
inline constexpr auto rotation_between = plain<void(Vec* to, const Vec* from, const Vec* other, float part)>(0x41c230);
inline constexpr auto rotation_towards = plain<Vec*(Vec* to, const Vec* up, const Vec* direction)>(0x41cb50);
inline constexpr auto add_scaled = plain<void(Vec* to, const Vec* from, const Vec* step, float)>(0x410a10);

// ---- weapons
inline constexpr addr kRayWeaponTable = 0x7bcc9c;
inline constexpr auto ground_kind = plain<int(addr ground, uint32_t part, uint32_t* to)>(0x4dc070);
inline constexpr auto material_of_kind = plain<uint32_t(uint32_t)>(0x5ff5e0);
inline constexpr auto set_slot_strength = method<void(addr slot, float)>(0x60a360);
inline constexpr auto start_flying_sound = method<void(void*, addr sound, const Vec* from, int)>(0x609a80);
inline constexpr auto start_flying_sound_at = method<void(void*, addr sound, const Vec* from)>(0x6072b0);
inline constexpr auto move_flying_sound = method<void(void*, addr sound, float dt, const Vec* to, int)>(0x609b70);
inline constexpr auto end_flying_sound = method<void(void*, addr sound, const Vec* at, int, uint32_t material, int, int)>(0x607190);
inline constexpr auto stop_animations = plain<void(addr figure)>(0x401f50);
inline constexpr auto play_animation = plain<void(addr figure, uint32_t name, uint32_t, uint32_t, int, int)>(0x401b10);
inline constexpr auto destroy_figure = plain<void(addr figure, uint32_t)>(0x40cda0);
inline constexpr auto skeleton_of = plain<addr(addr model)>(0x40cf20);
inline constexpr auto find_figure = plain<addr(uint32_t name, int, int)>(0x40d750);
inline constexpr auto copy_figure = plain<addr(addr figure, int)>(0x40ceb0);
inline constexpr auto prepare_instance = plain<void(addr instance, int, int)>(0x457670);
inline constexpr auto show_instance = plain<void(addr instance, uint32_t on, int)>(0x42f180);
inline constexpr auto body_of_instance = plain<addr(addr instance)>(0x457550);
inline constexpr auto attach_figure = plain<void(addr figure, addr to, addr bone)>(0x40d8c0);
inline constexpr auto move_figure = plain<void(addr figure, const Vec*)>(0x40cf30);
inline constexpr auto turn_figure = plain<void(addr figure, const Vec* rotation)>(0x40d490);
inline const Matrix* figure_rotation() { return guest::ptr<const Matrix>(0x85cea0); } // that weapons have in a hand
inline constexpr auto identity_rotation = plain<void(Vec*)>(0x41bb70);
inline constexpr auto end_sound_slot = method<void(addr)>(0x60a1e0);
inline constexpr auto construct_sound_slot = method<void(addr)>(0x60a1c0);
inline constexpr auto destruct_sound_slot = method<void(addr)>(0x60a6e0);
inline const Vec& straight_ahead() { return guest::ref<Vec>(0x85cf00); }
inline constexpr auto projectile_kind = plain<void*(uint32_t number)>(0x4da9d0);
inline constexpr addr kProjectileWeaponTable = 0x7bcc04, kMeleeTable = 0x7bcb00, kMeleeListenerTable = 0x7bcaf0, kPhantomMeleeTable = 0x7bcbd0,
    kPhantomMeleeListenerTable = 0x7bcbc0, kPlainListenerTable = 0x7b87c4, kPairCollectorTable = 0x7af14c, kAttackCollisionTable = 0x7bcb34;
inline uint32_t& most_parts() { return guest::ref<uint32_t>(0x8ccfc8); }
inline float& parts_factor() { return guest::ref<float>(0x8ccfe0); }
inline constexpr auto matrix_away = plain<void(Matrix* to, Vec* direction)>(0x5b24d0);
inline constexpr auto normalize_rotation = method<void(Vec*)>(0x4f4ee0);
inline constexpr auto find_child = plain<addr(addr model, uint32_t name)>(0x40db80);
inline constexpr auto matrix_of_child = plain<const Matrix*(addr child)>(0x40cfa0);
inline constexpr auto start_sound = method<int(void* source, addr sound, int, const Vec* where, int, int, int, int, int, int, int, int, int)>(0x607a20);

// ---- entity
inline addr newest_projectile() { return guest::ref<addr>(0x8c3ba8); }
inline constexpr auto set_melee = method<void(addr component, uint32_t on, float time)>(0x538a40);
inline constexpr auto set_phantom_melee = method<void(addr component, uint32_t on, float time)>(0x539540);
inline constexpr auto show_melee = method<void(addr component, uint32_t on)>(0x5385d0);
inline constexpr auto show_gun = method<void(addr component, uint32_t on)>(0x53a0e0);
inline constexpr auto find_transition = plain<addr(uint32_t name)>(0x40bcf0);
inline constexpr auto construct_transition = method<addr(addr memory, addr definition, uint32_t)>(0x5e5a80);
inline Pool& transition_pool() { return guest::ref<Pool>(0x8d8008); }
inline constexpr auto delete_effect = plain<addr(addr)>(0x40a3b0);
inline uint32_t& scene_runs() { return guest::ref<uint32_t>(0x8c17f8); } // a cut scene of the game's engine
inline uint32_t& scene_hides_enemies() { return guest::ref<uint32_t>(0x8c17f0); }
inline constexpr auto stop_watching = method<void(void* entity, addr* watcher)>(0x413a10);
inline constexpr auto watch = method<void(void* entity, addr* watcher)>(0x4139b0);
inline constexpr auto game_objects = plain<addr()>(0x4cde30);
inline addr named_objects() { return guest::ref<addr>(game_objects() + 0xc) + 0x38; }
inline constexpr auto find_named = method<addr(addr objects, uint32_t name)>(0x43abd0);
struct TargetList { Ptr<AIEntity> chooser; Ptr<Entity> before; uint32_t targets[8]; addr order, choice; };
struct SharedTargetList : TargetList {};
inline constexpr auto first_target = method<void*(void* targets, addr test)>(0x5e2350);
inline constexpr auto set_ragdoll_part = method<void(void*, float)>(0x46b640);
inline uint32_t& name_of_blocking() { return guest::ref<uint32_t>(0x8cc4f4); }
inline uint32_t& names_known() { return guest::ref<uint32_t>(0x8cc4f8); }
inline uint32_t& level_kind() { return guest::ref<uint32_t>(0x8bd9fc); }
inline constexpr auto play_sound = method<int(const void* sound, const Vec* where, int, int, float volume)>(0x60ab80);
inline constexpr addr kAnimationEvent = 0x529390;
// ---- creation, end and physics of an enemy
inline constexpr addr kAIEntityTables[] = {0x7bb3cc, 0x7bb398, 0x7bb390, 0x7bb37c, 0x7bb360, 0x7bb350, 0x7bb344, 0x7bb328};
inline constexpr addr kSpeakerTable = 0x7bb160, kRagdollListenerTable = 0x7bb250, kNoRagdollListenerTable = 0x7b763c, kNoRadarMarkTable = 0x7b7fd0,
    kNoWatcherTable = 0x7b9848, kNoPhantomListenerTable = 0x7b87c4, kNoProxyListenerTable = 0x7ab5a0, kClimbingStateTable = 0x7bb22c, kCollectBone = 0x51fcf0;
struct Radar { zge::AnyPtr marks[0x80]; uint32_t count; uint8_t is_sorted, unknown_205[3]; };
inline constexpr auto radar = plain<Radar*()>(0x61b5c0);
inline constexpr auto construct_speech_sound = method<void(addr, int)>(0x60a150);
inline constexpr auto destruct_speech_sound = method<void(addr)>(0x60ae30);
inline constexpr auto stop_sound_slot = method<void(addr)>(0x60a3c0);
inline constexpr auto create_speech = plain<addr(AIEntity*)>(0x60b6f0);
inline constexpr auto delete_speech = plain<void(addr)>(0x60b4b0);
inline constexpr auto place_of_name = plain<const Vec*(uint32_t type, uint32_t name)>(0x4350d0);
inline constexpr auto collision_groups = plain<addr()>(0x41d840);
inline constexpr auto count_bones = plain<uint32_t(addr skeleton)>(0x45b170);
inline constexpr auto for_each_bone = plain<void(addr skeleton, addr visit, void* context)>(0x45b930);
inline constexpr auto play_pose = plain<uint32_t(addr model, addr pose, void* animation, float)>(0x417bf0);
inline constexpr auto step_pose = plain<void(addr model, addr pose, float, addr)>(0x418540);
inline constexpr auto show_ally_bar = plain<void(int on)>(0x617450);
inline constexpr auto show_boss_bar = plain<void(int on)>(0x6173a0);
inline constexpr auto set_ally_picture = plain<void(const char*)>(0x61a4b0);
inline constexpr auto set_boss_picture = plain<void(const char*)>(0x61a470);
inline addr camera() { return guest::ref<addr>(0x8bdd48); }
inline constexpr auto camera_watches = method<void(addr camera, AIEntity*, float height)>(0x5c0d50);
inline constexpr auto camera_forgets = method<void(addr camera, AIEntity*)>(0x5c1b10);
inline float& camera_angle() { return guest::ref<float>(0x8d7204); }
inline uint32_t& camera_distance() { return guest::ref<uint32_t>(0x8d71ec); }
inline constexpr auto forget_projectiles = plain<void(AIEntity*)>(0x4da9f0);
inline constexpr auto leave_objects = method<void(addr objects, AIEntity*)>(0x43a550);
inline Ptr<List<AIEntity>>& enemies() { return guest::ref<Ptr<List<AIEntity>>>(0x8cc228); }
inline uint32_t& next_turn_number() { return guest::ref<uint32_t>(0x8cc220); }
inline uint32_t& hero_kind() { return guest::ref<uint32_t>(0x8bda00); }
inline float health_factor(uint32_t hero, uint32_t difficulty) { return guest::ref<float>((hero == 2 ? 0x827730 : hero == 7 ? 0x827718 : 0x827724) + difficulty * 4); }
inline constexpr auto turn_of_figure = plain<const Vec*(addr model)>(0x40d510);
inline constexpr auto reset_skeleton = plain<void(addr model)>(0x4589d0);
// bodies of the bones
inline constexpr auto part_of_asset = plain<addr(addr asset, uint32_t index)>(0x450030);
inline constexpr auto count_shapes = method<uint32_t(addr shapes)>(0x460a90);
inline constexpr auto shape_at = method<addr(addr shapes, uint32_t index)>(0x460a70);
inline constexpr auto matrix_of_shape = method<void(addr shape, Matrix* to)>(0x460380);
inline constexpr auto body_info_of_shape = method<void(addr shape, void* info, int)>(0x460240);
inline constexpr auto bone_of_shape = method<int32_t(addr shape)>(0x4604a0);
inline constexpr auto bone_with_number = plain<addr(addr model, int32_t number)>(0x458890);
inline constexpr auto matrix_of_bone = plain<Matrix*(addr model, addr bone, Matrix* to, int)>(0x4589c0);
inline constexpr addr kBodyOwnerPlace = 0x85cee0;
inline constexpr auto delete_body_owner = plain<void(addr object)>(0x41e420);
// the ragdoll
inline constexpr auto construct_ragdoll = method<addr(addr memory, addr model, uint32_t filter)>(0x4690b0);
inline constexpr auto body_of_bone = method<addr(void* ragdoll, addr bone)>(0x46b4f0);
inline constexpr auto pose_ragdoll = method<void(void* ragdoll, const addr* bones, const Matrix*)>(0x46a160);
inline float ragdoll_most_impulse() { return guest::ref<float>(0x8cc4e4); }
inline bool ragdoll_keeps_velocity() { return guest::ref<uint8_t>(0x8cc3f4) != 0; }
// the capsule that walks
inline constexpr auto construct_entity_phantom = method<addr(addr memory, AIEntity*, addr shape, const void* transform, uint32_t filter)>(0x46be40);
inline constexpr auto construct_proxy_info = method<void(void*)>(0x4fcb00);
inline constexpr auto construct_ground_state = method<addr(addr)>(0x52b570);
inline constexpr auto construct_air_state = method<addr(addr)>(0x52b3b0);
inline constexpr auto set_air_speed = method<void(addr, float)>(0x41e410);
inline float gravity_of_enemies() { return guest::ref<float>(0x8cc310); } // setting Debug.AI.Default.Gravity
// what turns the head and the spine; settings Debug.AI.headHAngleCap and so on
struct LookLimits { float yaw, pitch, speed; };
inline LookLimits head_limits() { return {guest::ref<float>(0x8cc268), guest::ref<float>(0x8cc280), guest::ref<float>(0x8cc2c8)}; }
inline LookLimits spine_limits() { return {guest::ref<float>(0x8cc298), guest::ref<float>(0x8cc2b0), guest::ref<float>(0x8cc2e0)}; }
inline constexpr auto parent_of_bone = plain<addr(addr skeleton, addr bone)>(0x45b760);
inline constexpr auto unknown_step = plain<void(uint32_t)>(0x41a8a0);
inline float hit_pause_bump() { return guest::ref<float>(0x8cc430); }     // setting Debug.AI.HitPauseBump
inline constexpr auto find_blend = method<addr(addr blends, uint32_t from, uint32_t to)>(0x4cab70);
// ---- life of an enemy
inline constexpr addr kCollisionEvent = 0x7bb10c, kContinueComboEvent = 0x7bb11c, kAboutToBeAttackedEvent = 0x7bb13c, kAttackCheckEvent = 0x7bb1ac,
    kVulnerableCheckEvent = 0x7bb1cc, kUnknownEvent1 = 0x7bb1f0, kReadyToTeleportEvent = 0x7bb20c, kTellComponent = 0x51fba0;
inline constexpr auto speaker_say = method<void(addr* speaker, addr voices, addr speech, const Vec* where, int, uint32_t name)>(0x603620);
inline constexpr auto speaker_say_target_lost = method<void(addr* speaker, addr voices, addr speech, const Vec* where, int)>(0x603670);
inline constexpr auto voice_for = method<uint32_t(addr voices, uint32_t task, uint32_t detail)>(0x603790);
inline constexpr auto move_speech = method<void(addr speech, const Vec* where, int, int)>(0x60a8d0);
inline constexpr auto stop_speech = method<void(addr speech)>(0x60a3c0);
inline constexpr auto speaks_words = plain<int(uint32_t slot)>(0x468030);
inline constexpr auto play_death_sound = method<void(addr sounds, float part, const Vec* where, int)>(0x607080);
inline constexpr auto mark_number = plain<uint32_t(addr marks, uint32_t name)>(0x41ae30);
inline constexpr auto mark_field = plain<const uint8_t*(addr marks, uint32_t name, int otherwise)>(0x41aea0);
inline constexpr auto start_tracer = plain<void(const void* tracer)>(0x5b7cd0);
inline constexpr auto end_tracer = plain<void(const void* tracer)>(0x5b7900);
inline constexpr auto freeze_figure = plain<void(addr model, int runs)>(0x4202e0);
inline constexpr auto construct_thrown_task = method<addr(void* task, const void* order, uint32_t touches)>(0x522e50);
inline constexpr auto frozen_effect = method<void(addr effects, addr definition, addr model, addr* to, int)>(0x5a4b20);
inline constexpr auto ragdoll_bodies = method<addr(void* ragdoll)>(0x46b5c0); // hkArray
inline constexpr auto ragdoll_body_number = method<int(void* ragdoll, addr body)>(0x46b5d0);
inline constexpr auto ragdoll_bone_of = method<addr(void* ragdoll, addr body)>(0x46b550);
inline constexpr auto name_of_bone = plain<uint32_t(addr skeleton, addr bone)>(0x45b770);
inline constexpr auto play_collision_sound = method<void(addr slot, addr sound, uint32_t, uint32_t, uint32_t, int, int)>(0x607b90);
inline constexpr auto is_inside_world = plain<int(const void* place)>(0x41d7f0);
inline constexpr auto body_of_figure = plain<addr(addr model)>(0x457580);
inline constexpr auto owner_behind_body = plain<addr(addr body)>(0x41e530); // of an entity that acts for another one
inline constexpr auto is_mere_area = plain<uint32_t(const BodyPlace*)>(0x5cd620); // a phantom that stops nobody
inline constexpr auto construct_entity_base = method<void(void*)>(0x411fc0);
inline constexpr auto update_scene_figure = plain<void(addr model)>(0x40c7f0);
inline constexpr auto blend_animation = plain<void(addr model, uint32_t animation, float at, uint32_t, int, int)>(0x401a00);
inline constexpr auto start_of_animation = plain<void(addr model, float* to)>(0x4020c0);
inline constexpr auto forget_attacker = method<void(void* hero, AIEntity*)>(0x5cc660);
inline constexpr auto leave_update_list = method<void(addr list, AIEntity*)>(0x41dfb0);
inline constexpr auto show_ally_health = plain<void(float percent)>(0x6174a0);
inline constexpr auto show_boss_health = plain<void(float percent, float second)>(0x6173f0);
inline constexpr auto place_of_component = method<void(addr component, Matrix* to)>(0x51fdd0);
inline constexpr addr kProxyType = 0x822d7c, kEntityProxyType = 0x822d9c;
inline const Vec& middle_offset() { return guest::ref<Vec>(0x825290); }
inline uint8_t& hides_figures() { return guest::ref<uint8_t>(0x8cc25c); }
inline uint32_t& turn_to_update() { return guest::ref<uint32_t>(0x8cc224); } // the enemies take turns
inline uint32_t& update_turns() { return guest::ref<uint32_t>(0x8cc394); }
inline float ally_distance() { return guest::ref<float>(0x8cc3dc); }
inline float ally_push() { return guest::ref<float>(0x8cc3c4); }
inline float teleport_distance() { return guest::ref<float>(0x8c8df0); }
inline float short_teleport() { return guest::ref<float>(0x8cc448); }      // setting Debug.AI.ShortTPDist
struct RagdollForce { float up, push; };
inline RagdollForce ragdoll_force(bool heavy) { return heavy ? RagdollForce{guest::ref<float>(0x8cc4b4), guest::ref<float>(0x8cc4cc)} : RagdollForce{guest::ref<float>(0x8cc484), guest::ref<float>(0x8cc49c)}; }

// ---- bosses
inline constexpr addr kMultiManTables[] = {0x7bcdcc, 0x7bcd98, 0x7bcd90, 0x7bcd7c, 0x7bcd60, 0x7bcd50, 0x7bcd44, 0x7bcd28};
inline constexpr addr kSabretoothTables[] = {0x7bd084, 0x7bd050, 0x7bd048, 0x7bd034, 0x7bd018, 0x7bd008, 0x7bcffc, 0x7bcfe0};
inline constexpr addr kMagicTable = 0x7bcce0, kQuakeTable = 0x7bcd10, kMultiManType = 0x8279d4;
inline uint32_t& multiman_type() { return guest::ref<uint32_t>(0x8cd014); }
inline uint32_t& sabretooth_type() { return guest::ref<uint32_t>(0x8cd018); }
inline constexpr auto show_wounds = plain<void(float percent)>(0x617420);
inline constexpr auto prepare_figure = plain<void(addr model)>(0x5b7950);
inline constexpr auto game_settings = plain<addr()>(0x611c70);
inline constexpr auto heal_sabretooth = method<void(AIEntity*, float before, float least, float percent, float, float seconds, float dt)>(0x53f0d0);
inline constexpr auto entity_of_hit_body = plain<addr(addr collidable)>(0x4578f0);
// Numbers of the file that tunes the game. 0 to 9: health and rest of the phases, 10: last health, 11: healing, 15 to 19: of the healing, 20.
inline float sabretooth_number(uint32_t i) {
    static constexpr addr kNumbers[] = {0x8cd024, 0x8cd03c, 0x8cd054, 0x8cd06c, 0x8cd084, 0x8cd09c, 0x8cd0b4, 0x8cd0cc, 0x8cd0e4, 0x8cd0fc, 0x8cd114, 0x8cd12c,
        0, 0, 0, 0x8cd18c, 0x8cd1a4, 0x8cd1bc, 0x8cd1d4, 0x8cd1ec, 0x8cd204};
    return guest::ref<float>(kNumbers[i]);
}

inline constexpr addr kSilverSamuraiTables[] = {0x7bedbc, 0x7bed88, 0x7bed80, 0x7bed6c, 0x7bed50, 0x7bed40, 0x7bed34, 0x7bed18};
inline constexpr addr kGiantSentinelTables[] = {0x7bead4, 0x7bea9c, 0x7bea94, 0x7bea80, 0x7bea64, 0x7bea54, 0x7bea48, 0x7bea2c};
inline constexpr addr kSerpentTables[] = {0x7bf064, 0x7bf030, 0x7bf028, 0x7bf014, 0x7beff8, 0x7befe8, 0x7befdc, 0x7befc0};
inline constexpr addr kDamageListenerTable = 0x7bea14, kPartListenerTable = 0x7bea20;
inline constexpr addr kSilverSamuraiType = 0x828780, kWolverineType = 0x823218, kGameEntityType = 0x822de8, kBehaviorType = 0x823e50, kTimerBehaviorType = 0x8245cc;
inline uint32_t& giant_sentinel_type() { return guest::ref<uint32_t>(0x8cdec0); }
inline uint32_t& silver_samurai_type() { return guest::ref<uint32_t>(0x8cdedc); }
inline uint32_t& serpent_type() { return guest::ref<uint32_t>(0x8cdee0); }
inline float fury_damage() { return guest::ref<float>(0x8cd21c); }        // of Wolverine on Sabretooth
inline float slow_motion(uint32_t phase) { return guest::ref<float>(phase == 1 ? 0x8cd144 : phase == 2 ? 0x8cd15c : phase == 3 ? 0x8cd174 : 0x8cc418); }
inline float sentinel_blend_step() { return guest::ref<float>(0x8cdecc); }
inline float sentinel_part_health(uint32_t difficulty) { return guest::ref<float>(0x8286ec + difficulty * 4); }
inline constexpr addr kSetBodyGroup = 0x54a670, kIsSentinelPart = 0x54a7d0, kBlendUpperBody = 0x54a6b0, kBlendHit = 0x54a740, kReleaseBlend = 0x54a480;
inline constexpr auto visit_children = plain<int(addr model, addr visitor, void* context)>(0x40daf0);
inline constexpr auto refilter_body = method<void(void* world, addr body, int)>(0x6f78b0);

inline constexpr auto follow_with_box = plain<void(addr skeleton, const Vec* size, uint32_t)>(0x45a970);
inline constexpr auto allocate_block = plain<addr(uint32_t bytes)>(0x4096e0);
inline constexpr auto release_block = plain<void(void*, uint32_t bytes)>(0x405ca0);

// ---- turrets
inline constexpr addr kTurretTable = 0x7bf2f4, kTurretDamageTable = 0x7bf2bc, kTurretWatcherTable = 0x7bf2a8, kTurretBlipTable = 0x7bf28c;
inline constexpr addr kTurretAttackTable = 0x7bf484, kProjectileTurretAttackTable = 0x7bf494, kIsTurretPart = 0x54cd40;
inline uint32_t& turret_type() { return guest::ref<uint32_t>(0x8cdee4); }
inline float turret_number(uint32_t i) { return guest::ref<float>(0x8cdef0 + i * 0x18); }
inline void* yaw_handler() { return guest::ptr(guest::ref<addr>(0x8cdff0)); }
inline void* pitch_handler() { return guest::ptr(guest::ref<addr>(0x8cdff4)); }
inline constexpr auto visit_tree = plain<int(void* object, addr visitor, void* context)>(0x42e790);
inline constexpr auto construct_laser_attack = method<void*(void*, void* turret)>(0x54eb80); // no level has one
inline constexpr auto find_projectile = plain<addr(uint32_t kind)>(0x4da9a0);

// ---- levels
struct ClassOfThings { addr name, create, unknown_08, begin, end; };
struct ClassOfTasks { addr name, create; };
struct ClassOfBehaviors { addr name, create, condition, create_record; };
inline ClassOfThings (&classes_of_things())[0x47] { return guest::ref<ClassOfThings[0x47]>(0x823238); }
inline ClassOfTasks* task_classes() { return guest::ptr<ClassOfTasks>(0x8237c8); }
inline uint32_t task_class_count() { return guest::ref<uint32_t>(0x8238d8); }
inline ClassOfBehaviors (&classes_of_behaviors())[0x55] { return guest::ref<ClassOfBehaviors[0x55]>(0x823900); }
inline const addr* level_name_table() { return guest::ptr<const addr>(0x824678); }
inline addr level_directory() { return guest::ref<addr>(0x824670); }
inline const int32_t* programs_of_levels() { return guest::ptr<const int32_t>(0x7adda8); }
inline const uint8_t* loading_time_kinds() { return guest::ptr<const uint8_t>(0x4d6354); } // from the sixth level on
inline LevelNames* level_names() { return guest::ptr<LevelNames>(guest::ref<addr>(0x8bdd64)); }
inline addr& objective_manager_place() { return guest::ref<addr>(0x8cad90); }
inline addr& proxy_listener() { return guest::ref<addr>(0x8bd9ec); }
inline float& clock_of_proxies() { return guest::ref<float>(0x8bd9f0); } // seconds
inline uint32_t& has_death_plane() { return guest::ref<uint32_t>(0x8c1834); }
inline constexpr auto construct_registry_of_level = method<void(void*, int)>(0x41d910);
inline constexpr auto construct_task_list = method<void(void*)>(0x442210);
inline constexpr auto set_draw_distance = plain<void(float)>(0x444680);
inline constexpr auto set_sector_size = plain<void(const Vec*)>(0x442e30);
inline constexpr auto copy_some_text = plain<void(char* to, const char* from, uint32_t bytes)>(0x407520);
inline constexpr auto file_exists = plain<uint32_t(const char* path, uint32_t* bytes, int)>(0x406670);
inline constexpr auto load_script_file = plain<int(const char* path, uint32_t name, int, int)>(0x40bb50);
inline constexpr auto forget_script_file = plain<void(uint32_t name)>(0x40bc00);
inline constexpr auto add_class = method<void(addr registry, addr name, addr create, addr)>(0x41dca0);
inline constexpr auto remove_class = method<void(addr registry, addr name)>(0x41dd10);
inline constexpr auto add_task_class = method<void(addr tasks, addr name, addr create)>(0x4422a0);
inline constexpr auto remove_task_class = method<void(addr tasks, addr name)>(0x4422f0);
inline constexpr auto join_objects = method<void(addr objects, void*)>(0x43a440);
inline constexpr auto find_level_object = plain<addr(uint32_t type, uint32_t name, uint32_t)>(0x435070);
inline constexpr auto refuse_collisions = method<void(addr filter, uint32_t layers, uint32_t with)>(0x6d62e0);
inline constexpr auto allow_collisions = method<void(addr filter, uint32_t layers, uint32_t with)>(0x6d62a0);
inline constexpr auto entity_of_object = plain<addr(addr object)>(0x4128c0);
inline constexpr auto name_of_event = plain<uint32_t(uint32_t event)>(0x41aee0);

// ---- cut scenes
inline PadState* pads() { return guest::ptr<PadState>(0x8bda0c); }
inline constexpr auto create_pad_input = plain<PadInput*(uint32_t pad)>(0x41f7f0);
inline constexpr auto read_pads = plain<void()>(0x41f8b0);
inline constexpr auto pad_may_vibrate = plain<int(PadInput*)>(0x41f920);
inline constexpr auto vibrate = plain<void(PadInput*, float, float, float, uint32_t)>(0x41f960);
inline constexpr auto set_pad_of_gui = method<void(void* gui, uint32_t pad, PadInput*)>(0x41eed0);
struct Screen { uint8_t unknown_00[0x3e0]; float width, height; };
inline Screen* screen() { return guest::ptr<Screen>(guest::ref<addr>(0x4aaf3ac)); }
inline Gui* screen_gui() { return guest::ptr<Gui>(guest::ref<addr>(0x4aaf3ac)); } // the same object
inline CutScene& cut_scene() { return guest::ref<CutScene>(0x8c1760); }
struct SceneSteps { Ptr<addr> items; int32_t count; uint32_t room; };
inline SceneSteps& scene_steps() { return guest::ref<SceneSteps>(0x8231ac); }
inline uint32_t& saved_hero_flag() { return guest::ref<uint32_t>(0x8c1740); }
inline float& saved_camera_angle() { return guest::ref<float>(0x8231a8); }
inline uint32_t& picture_passes_on() { return guest::ref<uint32_t>(0x85cdd4); }
inline const Matrix& unit_matrix() { return guest::ref<Matrix>(0x85cee0); }
inline void* radar_display() { return guest::ptr(guest::ref<addr>(0x8ddb34)); }
inline constexpr addr kSceneAngleChanges = 0x5c17f0, kSceneBlurChanges = 0x5c1860, kStepDuringScene = 0x4d1ce0, kAnimatedCameraTable = 0x7ac33c, kNullCameraTable = 0x7abff4;
inline constexpr auto gui_property = method<void*(Gui*, const char* path)>(0x4338d0);
inline constexpr auto gui_event = method<uint8_t(Gui*, int32_t event)>(0x433c10);
inline constexpr auto pause_voices = plain<void(int)>(0x602530);
inline constexpr auto fade_music = plain<void(float to, int, float seconds)>(0x5ff6e0);
inline constexpr auto fade_sounds = plain<void(float to, int, float seconds)>(0x5ff920);
inline constexpr auto sounds_fade = plain<bool()>(0x5ff9c0);
inline constexpr auto music_fades = plain<bool()>(0x5ff780);
inline constexpr auto update_sounds = plain<void(float dt)>(0x5ffbe0);
inline constexpr auto pause_music = plain<void(int, int, int)>(0x600b20);
inline constexpr auto ears_of_pad = plain<addr*(uint32_t pad)>(0x5ff5d0);
inline constexpr auto finish_director = method<void(void*)>(0x43de70);
inline constexpr auto leave_camera = method<void(void*)>(0x5c13b0);
inline constexpr auto reset_camera = method<void(void*)>(0x5c2cf0);
inline constexpr auto set_camera_option = method<void(void*, uint32_t)>(0x5c0e70);
inline constexpr auto begin_camera_option = method<void(void*, uint32_t)>(0x5c1240);
inline constexpr auto clear_camera_option = method<void(void*)>(0x5c0e40);
inline constexpr auto use_camera = method<void(void* camera, void* behavior, int)>(0x5c1bb0);
inline constexpr auto hide_radar = plain<void()>(0x60b550);
inline constexpr auto show_radar = plain<void()>(0x60b560);
inline constexpr auto visit_all_components = method<void(addr objects, addr visitor, void* context)>(0x43ad50);
inline constexpr auto update_directors = plain<void(float dt)>(0x40a470);
inline constexpr auto update_all_animations = plain<void(float dt)>(0x4014e0);
inline constexpr auto update_heroes_things = plain<void(float dt)>(0x5b23c0);
inline constexpr auto matrix_of_camera = plain<const Matrix*(addr lens, int)>(0x40ef90);
inline void release_scene_steps(addr memory, uint32_t bytes) { port::virtual_call<void>(guest::ptr(guest::ref<addr>(0x9b1660)), 5, memory, bytes, 0x14); }

// ---- states of the game
struct GameTime { float step, speed, factor, all, played; };
inline GameTime& game_time() { return guest::ref<GameTime>(0x8c1908); }
inline GameState* game_states() { return guest::ptr<GameState>(0x8230d8); }
inline Ptr<PadInput>& pad_of_menu() { return guest::ref<Ptr<PadInput>>(0x8c1818); }
inline float& play_step() { return guest::ref<float>(0x8c181c); }
inline float& pause_step() { return guest::ref<float>(0x8c1820); }
inline float& speed_before_pause() { return guest::ref<float>(0x8c1824); }
inline float& halt_time() { return guest::ref<float>(0x8c1828); }
inline float& speed_before_halt() { return guest::ref<float>(0x8c182c); }
inline float effect_speed() { return guest::ref<float>(0x4bdf174); }
inline float tuned_time_speed() { return guest::ref<float>(0x8c39b4); }
inline uint8_t& controller_is_missing() { return guest::ref<uint8_t>(0x8bdd58); }
inline uint32_t& asks_for_menu() { return guest::ref<uint32_t>(0x8c15e0); }
inline addr& following_camera() { return guest::ref<addr>(0x8c15dc); }
inline void* overlay() { return guest::ptr(guest::ref<addr>(0x8ddb54)); }
inline uint32_t frame_view() { return guest::ref<uint32_t>(0x8c1710); }
inline uint32_t frame_target() { return guest::ref<uint32_t>(0x8c1728); }
inline void* score() { return guest::ptr(0x8dde6c); }
inline constexpr auto update_target_register = plain<void()>(0x5e2e30);
inline constexpr auto draw_frame = plain<void(uint32_t view, int, int, uint32_t target)>(0x437ed0);
inline constexpr auto finish_frame = plain<void(int)>(0x4361c0);
inline constexpr auto update_overlay = method<void(void*, float dt)>(0x619f90);
inline constexpr auto director_speed = plain<float()>(0x43e020);
inline constexpr auto set_director_speed = plain<void(float)>(0x43e010);
inline constexpr auto set_particle_speed = plain<void(float)>(0x4417a0);
inline constexpr auto set_effect_speed = plain<void(float)>(0x4202d0);
inline constexpr auto update_score = method<void(void*, float dt)>(0x61caa0);
inline constexpr auto open_menu_page = plain<void(uint32_t)>(0x4d9460);
inline constexpr auto tell_controller_is_missing = plain<void(int)>(0x4d9850);
inline constexpr auto update_shadows_of_nightcrawler = plain<void(float dt)>(0x5a3340);
inline constexpr auto move_projectiles = plain<void(float dt)>(0x4db020);
inline constexpr auto stop_physics = plain<void()>(0x41d450);
inline constexpr auto go_on_with_physics = plain<void()>(0x41d440);
inline constexpr auto text_is_complete = method<uint8_t(addr display)>(0x617270);
inline constexpr auto set_frame_time = plain<void(float dt)>(0x424bb0);
inline constexpr auto update_unknown_440320 = plain<void(float dt)>(0x440320);
inline constexpr auto step_front_end = plain<void(float slow, float dt)>(0x4ce8c0);
inline constexpr auto input_of_pad = plain<PadInput*(uint32_t pad)>(0x41f8d0);
inline MissionInfo* missions() { return guest::ptr<MissionInfo>(0x824a08); }
inline const int32_t* first_missions_of_chapters() { return guest::ptr<const int32_t>(0x824f58); }
inline const int32_t* first_chapters_of_parts() { return guest::ptr<const int32_t>(0x824f84); }
inline const uint8_t* kinds_of_repeated_missions() { return guest::ptr<const uint8_t>(0x4db4a8); }
inline constexpr auto saved_games = plain<addr()>(0x611c20);

// ---- properties of geometry
inline constexpr addr kNumberFaces = 0x4dc500, kNumberFacesOfGeometry = 0x4dc5f0;
inline uint32_t* wall_names() { return guest::ptr<uint32_t>(0x8c4620); }
// lines and triangles of a mesh; lengths in metres, some are tuning
inline constexpr auto lock_corners = method<void(addr corners, uint32_t)>(0x454fd0), unlock_corners = method<void(addr corners, uint32_t)>(0x455070);
inline constexpr auto corners_of_line = plain<void(addr mesh, uint32_t line, Ptr<const uint16_t>*)>(0x451bc0);
inline constexpr auto corners_of_triangle = plain<uint32_t(addr mesh, uint32_t triangle, Ptr<const uint16_t>*)>(0x451990);
inline constexpr auto read_corner = plain<void(addr mesh, uint32_t corner, Vec*)>(0x451f00);
inline constexpr auto normal_of_triangle = plain<Vec*(addr mesh, uint32_t triangle, Vec*)>(0x4519b0);
inline constexpr auto set_flag_byte = plain<void(addr properties, int kind, uint32_t bit, uint32_t)>(0x4349b0);
inline constexpr auto nearest_on_line = plain<void(const Vec* from, const Vec* to, const Vec* direction, const Vec* place, Vec* found)>(0x44cc00);
inline constexpr auto nearest_on_triangle = plain<void(const Vec* place, const Vec*, const Vec*, const Vec*, Vec* found, float* squared)>(0x44cdf0);
inline float edge_tolerance() { return guest::ref<float>(0x8c4630); }
inline float edge_below() { return guest::ref<float>(0x8c4660); }
inline float edge_above() { return guest::ref<float>(0x8c4678); }
inline float steepest_edge() { return guest::ref<float>(0x8c4690); }
inline float reach_of_edges() { return guest::ref<float>(0x8c7078); }
inline const Vec& level_axis() { return guest::ref<Vec>(0x825000); }
inline constexpr auto properties_at = plain<addr(addr all, uint32_t)>(0x434910);
inline constexpr auto properties_numbered = plain<addr(addr all, uint32_t)>(0x434940);
inline constexpr auto name_of_properties = plain<uint32_t(addr)>(0x434930);
inline constexpr auto properties_of_part = plain<addr(addr object, uint32_t part)>(0x4505f0);
inline constexpr auto set_number_property = plain<void(addr properties, int kind, uint32_t at, uint32_t value)>(0x4349f0);
inline constexpr auto mesh_has_part = plain<int(addr mesh, int)>(0x451e10);
inline constexpr auto corner_of_face = plain<uint32_t(addr mesh, uint32_t face, uint32_t corner)>(0x451c20);
inline constexpr auto detail_count = plain<int32_t(addr geometry)>(0x450050);
inline constexpr auto detail_of = plain<addr(addr geometry, uint32_t)>(0x450030);
inline constexpr auto shadow_of_detail = plain<addr(addr detail)>(0x44fce0);
inline constexpr auto visit_geometries = plain<void(addr visitor, uint32_t context)>(0x443050);

// ---- Storm and seekers
inline constexpr addr kStormTable = 0x7c0b54, kStormDamageTable = 0x7c0b20, kStormWatcherTable = 0x7c0b0c, kStormBlipTable = 0x7c0af0, kNoStormDamageTable = 0x7b7600, kStormSpawnTable = 0x7c0c34;
inline constexpr addr kStormType = 0x828db4, kSeekerTable = 0x7c0d0c;
inline uint32_t& storm_type() { return guest::ref<uint32_t>(0x8ce6a8); }
inline uint32_t& storm_spawn_type() { return guest::ref<uint32_t>(0x8ce6ac); }
inline uint32_t& storm_unknown() { return guest::ref<uint32_t>(0x8ce698); }
inline float& storm_time() { return guest::ref<float>(0x8ce69c); }          // since she does what she does
inline uint32_t& storm_is_animated() { return guest::ref<uint32_t>(0x8ce6a0); }
inline uint32_t& storm_does() { return guest::ref<uint32_t>(0x8ce6a4); }
inline void* storm_beam() { return guest::ptr(guest::ref<addr>(0x8d0dd4)); }
inline constexpr auto strike_lightning = method<void(void* beam, void* from, float dt, void* target)>(0x5a6780);
inline constexpr auto clear_list = plain<void(void* list)>(0x403900);
inline constexpr auto open_library = plain<addr(const char* path)>(0x401580);
inline constexpr auto close_library = plain<void(addr)>(0x4016d0);
inline constexpr auto set_bone_name = plain<void(addr skeleton, int, uint32_t name)>(0x45b790);

// ---- missions
inline constexpr addr kMissionTable = 0x7c0df8, kMissionGroupListenerTable = 0x7c0e10, kMissionButtonListenerTable = 0x7c0e20, kMissionSpawnListenerTable = 0x7c0e34, kMissionDamageListenerTable = 0x7c0e3c,
    kNoButtonListenerTable = 0x7c0de4;
struct MissionProgram { char name[12]; addr open, close, start, end; uint32_t is_open; }; // what each level brings along
inline MissionProgram* mission_programs() { return guest::ptr<MissionProgram>(0x828e80); }
inline addr* level_functions() { return guest::ptr<addr>(0x8ce6bc); }       // one that lives as long as the level: 0 PlayDirector, 1 DisplayHaltedText, 3 to 5
inline constexpr addr kActivateButtonPrompt = 0x616d60, kDeactivateButtonPrompt = 0x616d80, kDisplayText = 0x617370, kDisplayHaltedText = 0x4d37d0, kPlayDirectorCode = 0x563820;
inline constexpr addr kEnemySpawnerType = 0x825310;
inline constexpr auto allocate_with_line = plain<void*(uint32_t bytes, uint32_t line, const char* file)>(0x405ba0);
inline constexpr auto set_function_code = method<void(void* function, addr code)>(0x6243f0);
inline constexpr auto material_named = plain<addr(uint32_t name, uint32_t index)>(0x46c7c0);
inline constexpr auto set_material_state = plain<void(addr material, int, int, int)>(0x46c7a0);

// ---- groups of enemies
inline constexpr addr kAttackGroupTable = 0x7bc864, kGameEntityTable = 0x7ab5bc;
inline constexpr addr kTellEnd = 0x537d20, kTellNewMember = 0x537d40, kTellLostMember = 0x537d60, kIsOtherListener = 0x537d90;
inline uint32_t& attack_group_type() { return guest::ref<uint32_t>(0x8cce38); }
inline constexpr auto construct_entity = method<void(void*, const char* name, const void* source)>(0x412070);
inline constexpr auto destruct_entity = method<void(void*)>(0x4121d0);
inline constexpr auto properties_of = method<addr(void* entity)>(0x412980);
inline constexpr auto flag_property = plain<uint8_t(addr properties, int kind, uint32_t bit)>(0x434990);
inline constexpr auto number_property = plain<uint32_t(addr properties, int kind, uint32_t at)>(0x4349e0);
inline constexpr auto float_property = plain<float(addr properties, int kind, uint32_t at)>(0x434a00);
inline constexpr auto mask_members = method<void(void* group, uint32_t key)>(0x537e50);
inline constexpr auto report_missing = plain<void(const char* text, int)>(0x505ed0);

// ---- definitions
inline addr& definitions() { return guest::ref<addr>(0x8cb2bc); }
inline constexpr auto lower_case = plain<void(char*)>(0x4075e0);
inline constexpr auto construct_blends = method<addr(addr memory, const char* path)>(0x4cabe0);
inline constexpr auto prepare_projectile = plain<void(void* weapon)>(0x4da9b0);
inline constexpr addr kByRank = 0x519800, kByScore = 0x519480, kByKind = 0x519440, kChooseSentinelTarget = 0x519a90, kChooseNightcrawlerTarget = 0x5198c0,
    kChooseGivenTarget = 0x519a30, kChooseColossusTarget = 0x5194e0;
// Sounds and voices of enemies and weapons are read by the loader of the engine, which knows readers by the names of their elements.
inline addr xml_loader() { return guest::ref<addr>(0x4aaf3c8); }
inline constexpr addr kScopeTable = 0x7ab6a0, kSoundScopeTable = 0x7b8e54, kSoundBonesScopeTable = 0x7baab8, kWeaponSoundsTable = 0x7ba9fc;
inline constexpr addr kAISounds = 0x7babc8, kInheritedAI = 0x7babbc, kAITaskList = 0x7babb0, kInheritedAITasks = 0x7bab9c, kProjectileSounds = 0x7baaf8;
inline constexpr auto open_scope = method<void(addr loader, void* scope)>(0x422910);
inline constexpr auto close_scope = method<void(addr loader, void* scope)>(0x422940);
inline uint8_t& sounds_are_inherited() { return guest::ref<uint8_t>(0x8da7b0); }
inline void construct_sounds_base(addr sounds) { guest::ref<addr>(sounds) = 0x7b8dec; }
inline void finish_ai_sounds(addr sounds) { // its four virtual tables
    guest::ref<addr>(sounds) = 0x7baa58;
    guest::ref<addr>(sounds + 4) = 0x7baa6c;
    guest::ref<addr>(sounds + 0x30) = 0x7baa50;
    guest::ref<addr>(sounds + 0x48) = 0x7baa48;
}
inline constexpr auto construct_voices = method<addr(addr, const char* name, const char* kind)>(0x6036c0);
inline constexpr auto no_voices = method<bool(addr)>(0x6031c0);

// ---- behaviours
inline constexpr addr kBehaviorTable = 0x7bac44;           // virtual table of the class AIBehavior itself
inline constexpr addr kDeleteRecord = 0x51ba40, kUpdateRecord = 0x51ba80, kCompareNumbers = 0x4043d0; // functions of the original
inline BehaviorKind* behavior_kinds() { return guest::ptr<BehaviorKind>(0x8cb6d8); }
inline uint32_t& registries() { return guest::ref<uint32_t>(0x8cbed8); }
inline zge::AnyPtr& registry() { return guest::ref<zge::AnyPtr>(0x8cbedc); }
inline Ptr<zge::Pool>& record_memory() { return guest::ref<Ptr<zge::Pool>>(0x8cb5ac); }
inline uint32_t& record_users() { return guest::ref<uint32_t>(0x8cb5b0); }
inline float& record_time_step() { return guest::ref<float>(0x8cb5b4); }
inline Ptr<zge::Pool>& node_memory() { return guest::ref<Ptr<zge::Pool>>(0x8cbee0); }
inline Ptr<zge::Pool>& pair_memory() { return guest::ref<Ptr<zge::Pool>>(0x8cbee4); }
inline uint32_t& read_trees() { return guest::ref<uint32_t>(0x8cbee8); }
inline Ptr<BehaviorLibrary>& behavior_library() { return guest::ref<Ptr<BehaviorLibrary>>(0x8cbeec); }
inline Ptr<zge::Pool>& library_memory() { return guest::ref<Ptr<zge::Pool>>(0x8cbef0); }
inline constexpr auto read_times = plain<ActionTimes*(void* xml, const char* tree)>(0x51b790);

// ---- files of the engine
inline addr allocate(uint32_t bytes) { return guest::to_guest(zge::operator_new(bytes)); }
inline constexpr auto allocate_array = plain<addr(uint32_t bytes)>(0x405180);
inline constexpr auto milliseconds = plain<uint32_t()>(0x422ef0);
inline constexpr auto format_text_of_text = plain<const char*(const char* format, const char*)>(0x407610);
inline constexpr auto construct_xml = method<void(void* xml)>(0x407800);
inline constexpr auto destruct_xml = method<void(void* xml)>(0x407880);
inline constexpr auto load_xml = method<bool(void* xml, const char* name)>(0x407c10);
inline constexpr auto next_element = method<bool(void* xml, const char* name)>(0x407dc0);
inline constexpr auto enter_element = method<bool(void* xml)>(0x407f50);
inline constexpr auto leave_element = method<bool(void* xml)>(0x407fd0);
inline constexpr auto element_name = method<uint32_t(void* xml)>(0x408120);
inline constexpr auto read_attribute = method<void*(void* xml, void* to, const char* name)>(0x4081e0);
inline constexpr auto upper_case = plain<const char*(const char*)>(0x4075d0);
inline addr scan_text() { return guest::ref<addr>(0x85cbf0); } // sscanf of the C library

// ---- variables and types
inline constexpr auto construct_lightning = method<addr(addr memory, AIEntity*, uint32_t attack, uint32_t, uint32_t)>(0x53d7c0);
inline constexpr auto construct_quake = method<addr(addr memory, AIEntity*, uint32_t attack, uint32_t)>(0x53dd50);
inline constexpr addr kSilvSamType = 0x827c54;
inline float& magic_time() { return guest::ref<float>(0x8cc964); }
inline uint32_t& magic_started() { return guest::ref<uint32_t>(0x8cc968); }
inline float& arrival_distance() { return guest::ref<float>(0x8ccde0); }
inline float& death_fade_time() { return guest::ref<float>(0x8ccbe8); }
inline uint8_t& bodies_hide() { return guest::ref<uint8_t>(0x8cc244); }
inline Vec& nowhere() { return guest::ref<Vec>(0x4aaf480); } // (0, 0, 0)
inline Pool& task_pool() { return guest::ref<Pool>(0x8cb298); }
struct Reach { float degrees, up, ahead, distance; };
inline Reach& reach(uint32_t direction) { return guest::ref<Reach>(0x827fb0 + direction * 16); }
inline Vec& last_free_place() { return guest::ref<Vec>(0x8cde90); }   // results of has_room, which nobody else reads
inline Vec& room_start() { return guest::ref<Vec>(0x8cdea0); }
inline Vec& room_end() { return guest::ref<Vec>(0x8cdeb0); }

inline constexpr addr kEntityType = 0x8bafd0, kAIEntityType = 0x823058, kCharacterType = 0x82303c, kTargetableDestructibleType = 0x826c30,
    kTargetType = 0x8256dc, kTargetableType = 0x825694, kNightcrawlerType = 0x8276f4, kDamageableType = 0x82512c, kSpawnerType = 0x8250c8;
template <class T> T* cast(void* entity, addr to) { return static_cast<T*>(dynamic_cast_to(entity, 0, kEntityType, to, 0)); }
// ---- aiming
inline constexpr auto mesh_of_skeleton = plain<addr(addr skeleton)>(0x45b8f0);
inline float& victim_height() { return guest::ref<float>(0x8c8228); }
inline constexpr auto is_blocked = plain<uint8_t(const Vec* from, const Vec* direction, float length, uint32_t phantoms_too, Vec* to, void* entity)>(0x4e1560);
inline constexpr addr kDestructibleType = 0x82510c, kButtonType = 0x8250f0, kTriggerType = 0x825154;
inline constexpr auto on_screen_place = plain<int(void* camera, const Vec* place, float* to, int kind)>(0x45de30);
inline constexpr auto progress_near = plain<x87(addr path, const Vec* place, uint32_t* segment)>(0x439170);
// ---- movement of the heroes
enum HeroSetting : addr { kRunSpeed = 0x8c8958, kWalkSpeed = 0x8c8880, kAirAcceleration = 0x8c8478, kHeroGravity = 0x8c8430, kAirTurnSpeed = 0x8c84c0, kWallTapCutoff = 0x8c83d0 };
inline float hero_setting(HeroSetting which, int32_t hero) { return guest::ref<float>(which + uint32_t(hero) * 0x18); } // Wolverine, Nightcrawler, Iceman
inline float top_speed() { return guest::ref<float>(0x8c8298); }
inline bool ghost_mode() { return guest::ref<uint8_t>(0x8c8870) != 0; }
inline float& movement_step() { return guest::ref<float>(0x8bd8a0); }
inline addr movement_state(uint32_t state, uint32_t function) { return guest::ref<addr>(0x822660 + state * 0x2c + function * 4); }
inline constexpr auto index_of_hero = method<int32_t(void* hero)>(0x5cd010);
inline constexpr auto remember_direction = plain<void(void* hero, const Vec*)>(0x5e1300);
inline constexpr auto respawn_hero = method<void(void* hero, const char* reason)>(0x5ce0f0);
inline const char* fell_out_of_level() { return guest::ptr<const char>(0x7ab394); }
inline constexpr auto turn_axes_about = plain<void(Matrix*, const Vec* axis, float degrees)>(0x4ebe00);
enum GroundSetting : addr { kGroundTurnSpeed = 0x8c8a60, kGroundAcceleration = 0x8c8aa8, kJogSpeed = 0x8c88c8, kStrafeSpeed = 0x8c8a18, kGravityOnGround = 0x8c8af0, kJumpSpeed = 0x8c82b0 };
inline float hero_setting(GroundSetting which, int32_t hero) { return guest::ref<float>(which + uint32_t(hero) * 0x18); }
inline float climb_speed() { return guest::ref<float>(0x8c7288); }
inline float push_at_ladder_top() { return guest::ref<float>(0x8c72d0); }
inline uint32_t& climb_animation() { return guest::ref<uint32_t>(0x8c8500); } // 0: none, 1: up, 2: down
inline float least_slope_to_turn() { return guest::ref<float>(0x8c7210); }
inline float slow_rail_angle() { return guest::ref<float>(0x8c7150); }
inline float slow_rail_factor() { return guest::ref<float>(0x8c7168); }
inline float pole_speed() { return guest::ref<float>(0x8c73c0); }
inline float hero_fall() { return guest::ref<float>(0x8bd8ac); }
inline float slow_stick() { return guest::ref<float>(0x8c5e04); }     // of Wolverine: below it he walks
inline float walk_least() { return guest::ref<float>(0x8c8b38); }
inline float walk_most() { return guest::ref<float>(0x8c8b50); }
inline float run_least() { return guest::ref<float>(0x8c8b68); }
inline float run_most() { return guest::ref<float>(0x8c8b80); }
inline float run_in_fury() { return guest::ref<float>(0x8c8b98); }
inline float zero_gravity_turn() { return guest::ref<float>(0x8c8c70); }
inline float& aimed_distance() { return guest::ref<float>(0x8c8df0); }
inline float teleport_speed_limit() { return guest::ref<float>(0x8c8e20); }
inline constexpr auto move_hero_phantom = method<void(void* hero)>(0x5ce010);
inline constexpr auto set_hero_flag_2 = method<void(void* hero, uint32_t)>(0x5cc6b0);
inline constexpr auto hero_is_supported = method<int(void* hero)>(0x5cde30);
inline constexpr auto turn_hero = method<void(void* hero, const Matrix*)>(0x5cd380);
inline constexpr auto quick_teleport_speed = plain<x87()>(0x5d5f60);
inline constexpr auto respawn_hero_for = method<void(void* hero, const char* reason)>(0x5ce0f0);
inline const char* you_died() { return guest::ptr<const char>(0x7b68e8); }
struct Plane { Vec normal; };                              // w: its distance
inline constexpr auto plane_distance = plain<x87(const Plane*, const Vec* place)>(0x44c7c0);
inline constexpr auto construct_plane = plain<void(Plane*, const Vec* place, const Vec* normal)>(0x44c7e0);
inline constexpr auto closest_on_segment = plain<void(Vec* to, const Vec* from, const Vec* until, const Vec* place)>(0x44ca90);
inline constexpr auto material_owner = plain<addr(addr shape_place)>(0x4575d0);
inline constexpr auto material_number = plain<uint32_t(addr shape_place, uint32_t part)>(0x4578d0);
inline constexpr auto find_material = plain<addr(addr owner, uint32_t number)>(0x4dc680);
inline constexpr auto byte_property = plain<uint8_t(addr properties, int kind, uint32_t at)>(0x4349d0);
namespace flight {                                         // settings "Iceman.Fly..."
inline float at(addr a) { return guest::ref<float>(a); }
inline float control_exponential() { return at(0x8c850c); }
inline float least_speed() { return at(0x8c8524); }
inline float most_speed() { return at(0x8c853c); }
inline float most_pitch_up() { return at(0x8c856c); }
inline float most_pitch_down() { return at(0x8c8584); }
inline float gravity_up() { return at(0x8c859c); }
inline float gravity_down() { return at(0x8c85b4); }
inline float air_resistance() { return at(0x8c85cc); }
inline float turn_drag() { return at(0x8c85e4); }
inline float least_speed_braking() { return at(0x8c85fc); }
inline float brake() { return at(0x8c8614); }
struct Rate { addr low, high; float operator()(float part) const { return (at(high) - zge::x87(at(low))) * part + at(low); } }; // by speed
inline constexpr Rate kYaw{0x8c862c, 0x8c86bc}, kPitch{0x8c8644, 0x8c86d4}, kYawAttack{0x8c865c, 0x8c86ec}, kYawDecay{0x8c8674, 0x8c8704}, kPitchAttack{0x8c868c, 0x8c871c}, kPitchDecay{0x8c86a4, 0x8c8734};
inline float bonus_decay() { return at(0x8c874c); }
inline float bonus_timeout() { return at(0x8c8764); }
inline constexpr addr kStartUp = 0x8c877c, kAcceleration = 0x8c87c4; // three each, for low, medium and high speed
inline float shown_yaw_attack() { return at(0x8c880c); }
inline float shown_yaw_decay() { return at(0x8c8824); }
inline float shown_pitch_attack() { return at(0x8c883c); }
inline float shown_pitch_decay() { return at(0x8c8854); }
inline float stall_gravity() { return at(0x8c8be0); }
inline float stall_begins() { return at(0x8c8bf8); }
inline float stall_yaw() { return at(0x8c8c10); }
inline float stall_yaw_attack() { return at(0x8c8c28); }
inline float stall_yaw_decay() { return at(0x8c8c40); }
inline float most_animation_speed() { return at(0x8c5230); }
inline float least_animation_speed() { return at(0x8c5248); }
inline float turn_away_rate() { return at(0x8c811c); }
inline constexpr auto look_around = method<void(void* iceman, float dt)>(0x5d2b90);
inline constexpr auto read_aim = method<int(void* iceman, uint32_t which, Vec* place, Vec* normal)>(0x5d0430);
inline constexpr auto signed_power = plain<x87(float, float)>(0x5d0570);
inline constexpr auto switch_trail = method<void(void* iceman, uint32_t on)>(0x5d2b10);
inline constexpr auto button_mask = method<uint32_t(void* commands, uint32_t action)>(0x5824c0);
inline constexpr auto time_held = method<x87(void* commands, uint32_t action, uint32_t)>(0x5824d0);
inline uint32_t stick_is_inverted() { return guest::ref<uint32_t>(game_settings() + 0x34); }
}
// ---- visible objects
inline constexpr addr kAnimObjectTable = 0x7b782c, kAnimLightTable = 0x7b77d4, kLightChannelChanged = 0x4f08b0;
inline constexpr auto play_in_slot = method<void(addr slot, addr sound, const Vec* where, uint32_t, uint32_t voice, int, int, int)>(0x60a6f0);
inline constexpr auto set_layers = plain<void(void* object, uint32_t layers)>(0x42d890);
inline constexpr auto first_bone = plain<addr(addr model)>(0x4588c0);
inline constexpr auto sound_of_slot = method<addr(addr slot)>(0x60a260);
inline constexpr auto find_voice = method<addr(addr sound, uint32_t name, int)>(0x601480);
inline constexpr auto step_was_heard = plain<void(const Vec* where, uint32_t ground, uint32_t voice)>(0x5a9a50);
inline constexpr auto activate_components = plain<void(void* object, int)>(0x5eb000);
inline constexpr auto activate_light_components = plain<void(void* object, int)>(0x5eb0b0);
inline constexpr auto start_figure_animation = plain<uint32_t(addr model, uint32_t animation, float blend, uint32_t flags, uint32_t done, uint32_t who)>(0x401b10);
inline constexpr auto listen_for_all = method<void(addr objects, void* object)>(0x43a6c0);
inline constexpr auto ignore_all = method<void(addr objects, void* object)>(0x43a710);
inline constexpr auto add_channel_listener = plain<void(const char* name, addr function, addr context)>(0x4030a0);
inline constexpr auto remove_channel_listener = plain<void(const char* name)>(0x403130);
// ---- mobiles
inline constexpr addr kNoMobileSoundsTable = 0x7b8dec, kMobileSoundsTable = 0x7b8e28, kMobileOwnSoundsTable = 0x7b8e3c, kMobileDeathSoundsTable = 0x7b8e20;
inline constexpr OriginalText kMobileDefinitionName{0x7b8ddc}, kMobileSoundsName{0x7b8e40};
inline Ptr<MobileDefinitions>& all_mobile_definitions() { return guest::ref<Ptr<MobileDefinitions>>(0x8ca970); }
inline const char* type_attribute() { return guest::ptr<const char>(guest::ref<addr>(0x825a94)); } // "Type"
inline constexpr addr kMobileTable = 0x7b8a04, kMobileInnerTables[] = {0x7b89d0, 0x7b89bc, 0x7b89a0, 0x7b898c, 0x7b8970}, kNoMobileInnerTables[] = {0x7b7600, 0x7b8674, 0x7ab5a0, 0x7b8924, 0x7b7fd0};
inline constexpr auto join_targets = plain<void(addr* watcher)>(0x5e2f90);
inline constexpr auto leave_targets = plain<void(addr* watcher)>(0x5e2d20);
inline constexpr auto scale_figure = plain<void(addr model, const Vec*)>(0x40d430);
inline constexpr auto text_property = plain<void(addr properties, int kind, uint32_t at, char* to)>(0x434a70);
struct MobileBehaviorKind { uint32_t name; addr create; };
inline const MobileBehaviorKind (&mobile_behavior_kinds())[3] { return guest::ref<MobileBehaviorKind[3]>(0x8259b4); }
inline uint8_t& mobile_warned() { return guest::ref<uint8_t>(0x8ca968); }
inline constexpr auto properties_of_path = plain<addr(addr path)>(0x438f60);
inline constexpr auto construct_simple_phantom = method<addr(addr memory, void* entity, addr shape, const Matrix* place, uint32_t filter)>(0x463550);
// ---- spawners
inline constexpr addr kSpawnerTable = 0x7b987c, kSpawnerWatcherTable = 0x7b986c, kEnemySpawnerTable = 0x7b749c, kEnemySpawnerWatcherTable = 0x7b7490, kMobileSpawnerTable = 0x7b8e84,
    kMobileSpawnerWatcherTable = 0x7b8e78, kAddSpawnPoint = 0x507160;
inline constexpr addr kFigureLoaderTable = 0x7b7484, kEnemyFigureLoaderTable = 0x7b75a0, kMobileFigureLoaderTable = 0x7b8f6c, kLibraryWasRead = 0x4ee910;
inline constexpr addr kFarSight = 0x51aa50, kEndlessSight = 0x51a820, kUnlimitedSight = 0x51a970, kNearSight = 0x519df0;
inline constexpr auto properties_of_object = plain<addr(const zge::SceneObject*)>(0x4664e0);
inline constexpr auto properties_of_graphic = plain<addr(addr object)>(0x4dc6c0);
inline constexpr auto text_of_object = plain<const char*(void* graphic)>(0x42e550);
inline constexpr auto reserve_array = plain<void(void* array, int32_t count, uint32_t bytes)>(0x6d23c0);
inline constexpr auto figure_named = plain<addr(int, uint32_t name)>(0x431ab0);
inline constexpr auto figure_from_memory = plain<addr(int, uint32_t name, addr memory, uint32_t bytes)>(0x432c20);
inline constexpr auto finish_loader = plain<void(void* loader)>(0x507090);
inline constexpr auto construct_catalog = method<void(void*, addr done, void* context)>(0x5feb80);
inline constexpr auto destruct_catalog = method<void(void*)>(0x5febb0);
inline constexpr auto alignment_of_selected = plain<uint32_t(void* pack)>(0x4580a0);
inline constexpr auto size_of_selected = plain<uint32_t(void* pack)>(0x458070);
inline Ptr<zge::Pack>& figure_pack() { return guest::ref<Ptr<zge::Pack>>(0x8cb228); }
inline zge::List& enemy_figure_loaders() { return guest::ref<zge::List>(0x8c8e68); }
inline zge::List& mobile_figure_loaders() { return guest::ref<zge::List>(0x8ca97c); }
inline uint32_t& enemies_living() { return guest::ref<uint32_t>(0x8c8e60); }
inline uint32_t& mobiles_living() { return guest::ref<uint32_t>(0x8ca974); }
inline zge::HashTable& characters() { return guest::ref<zge::HashTable>(0x8d073c); }
inline constexpr auto find_animation_bank = plain<int(int, int, uint32_t name, int, int)>(0x431a00);
inline constexpr auto path_of_animation_bank = plain<const char*(uint32_t name)>(0x4328c0);
inline constexpr auto animation_banks = plain<addr()>(0x432540);
inline constexpr auto load_animation = plain<void(addr banks, uint32_t name)>(0x432820);
inline constexpr auto construct_character = method<addr(addr memory, uint32_t name, const char* path)>(0x5a4840);
inline uint32_t& newest_character_effects() { return guest::ref<uint32_t>(0x8c93e0); }
inline constexpr auto find_script = plain<addr(addr library, uint32_t name)>(0x4313d0);
inline constexpr auto effect_record = plain<addr(uint32_t name)>(0x45e2e0);
inline addr registry_of_game() { return guest::ref<addr>(game_registries() + 0xc) + 4; }
inline constexpr auto make_component = method<addr(addr registry, uint32_t class_name, const char* name, void* source, int)>(0x41df40);
inline constexpr auto make_named_component = method<addr(addr registry, const char* class_name, const char* name, void* source, int)>(0x41df10);
// ---- triggers
inline constexpr addr kTriggerTable = 0x7b9c8c, kTriggerListenerTable = 0x7b9c78, kNoTriggerListenerTable = 0x7b87c4, kTriggerCallbackTable = 0x7b9c50, kTriggerShapeTable = 0x7b9c30,
    kCameraTriggerTable = 0x7b7ec4, kCameraTriggerListenerTable = 0x7b7eb0, kSplineTriggerTable = 0x7b8594, kSplineTriggerListenerTable = 0x7b8580, kDoorTriggerTable = 0x7b9dec,
    kDoorTriggerListenerTable = 0x7b9ddc, kHurtTriggerTable = 0x7b9e5c, kHurtTriggerListenerTable = 0x7b9e4c, kTeleportTriggerTable = 0x7b9fdc, kTeleportTriggerListenerTable = 0x7b9fcc,
    kLevelTriggerTable = 0x7b9ecc, kLevelTriggerListenerTable = 0x7b9ebc, kNotifyTriggerTable = 0x7b9f3c, kNotifyTriggerListenerTable = 0x7b9f2c, kDeathTriggerTable = 0x7b9d7c,
    kDeathTriggerListenerTable = 0x7b9d6c, kEdgeTriggerTable = 0x7b93dc, kEdgeTriggerListenerTable = 0x7b93c8;
inline constexpr addr kMobileType = 0x8259f8, kIcemanType = 0x82318c;
inline constexpr auto owner_of_bodies = plain<addr(addr object)>(0x457520);
inline constexpr auto update_body_owner = method<void(addr owner, uint32_t, uint32_t)>(0x456d80);
inline constexpr auto construct_zone = plain<void(void* zone, const Vec* size, const Matrix* axes, int kind)>(0x4687d0);
inline constexpr auto set_sound = method<void(addr to, const void* sound)>(0x60ac20);
inline constexpr auto stream_of = plain<uint32_t(uint32_t sound)>(0x468710);
inline constexpr auto has_zone = plain<int(uint32_t stream, const void* zone)>(0x4685e0);
inline constexpr auto add_zone = plain<void(uint32_t stream, const void* zone)>(0x4685a0);
inline constexpr auto remove_zone = plain<void(uint32_t stream, const void* zone)>(0x468620);
inline constexpr auto count_zones = plain<int(uint32_t stream)>(0x468690);
inline constexpr auto place_of_stream = plain<const Vec*(uint32_t stream)>(0x468540);
inline constexpr auto carries = method<int(addr things, uint32_t name)>(0x4d38e0);
inline addr camera_of_hero(void* hero) { return guest::ref<addr>(guest::ref<addr>(guest::to_guest(hero) + 0xcc) + 0xd8); }
inline uint32_t teleport_places(int i) { return guest::ref<uint32_t>(0x7b9f9c + uint32_t(i) * 8); }
inline void leave_level(uint32_t how) { guest::ref<uint32_t>(0x8c15e0) = 1, guest::ref<uint32_t>(0x823188) = how; }
inline void go_to_level(uint32_t level) { level_kind() = level, leave_level(0); }
// ---- objectives
inline constexpr addr kObjectiveManagerTable = 0x7b9254, kObjectiveMarkTable = 0x7b919c, kObjectiveChangeTable = 0x7b910c, kMissionStateTable = 0x7b924c, kScreenTextTable = 0x7b9194,
    kNextEndStep = 0x500af0, kTextWasShown = 0x500b00, kFunctionType = 0x825974;
inline char* filled_text() { return guest::ptr<char>(0x8ca990); }
inline char* text_with_controls() { return guest::ptr<char>(0x8cadf8); }
inline uint32_t& end_step() { return guest::ref<uint32_t>(0x8cad94); }  // of what happens after the mission
inline uint32_t& may_show_text() { return guest::ref<uint32_t>(0x8ca988); }
inline uint8_t& shows_all_objectives() { return guest::ref<uint8_t>(0x8cade8); }
inline uint8_t& flushes_objectives() { return guest::ref<uint8_t>(0x8cadf4); }
inline uint32_t time_per_word() { return guest::ref<uint32_t>(0x8cada0); }
inline uint32_t least_text_time() { return guest::ref<uint32_t>(0x8cadb8); }
inline uint32_t most_text_time() { return guest::ref<uint32_t>(0x8cadd0); }
struct ActionOfTexts { char name[0x100]; uint32_t key; };
inline const ActionOfTexts (&actions_of_texts())[13] { return guest::ref<ActionOfTexts[13]>(0x825cd8); }
inline addr user_interface() { return guest::ref<addr>(0x8e0470); }
inline addr key_bindings() { return guest::ref<addr>(user_interface() + 0x12a7c); }
inline constexpr auto binding_of_key = method<void(addr keys, uint32_t key, uint32_t*, uint32_t*)>(0x62c520);
inline constexpr auto name_of_binding = method<const char*(addr user_interface, int, uint32_t key, uint32_t device, addr bindings)>(0x62b960);
inline addr menu_texts() { return guest::ref<addr>(0x8e03f4); }
inline constexpr auto menu_text = plain<const char*(addr texts, const char* name)>(0x62cf70);
inline constexpr auto format_two_texts = plain<const char*(const char* format, const char*, const char*)>(0x407610);
inline constexpr auto to_number = plain<int32_t(const char*, int base)>(0x4075a0);
inline constexpr auto to_double = plain<x87(const char*)>(0x4075c0);
inline constexpr auto find_placed = plain<const float*(uint32_t type, uint32_t name, uint32_t)>(0x435070);
inline constexpr auto insert_into_array = method<void(void* array, int32_t at, const void* other)>(0x751ed0);
inline constexpr auto cover_screen = plain<void()>(0x61a0c0);
inline constexpr auto uncover_screen = plain<void()>(0x61a0f0);
inline constexpr auto show_displays = plain<void()>(0x61a120);
inline constexpr auto hide_displays = plain<void()>(0x61a160);
inline constexpr auto levels = plain<addr()>(0x4cde50);
inline constexpr auto name_of_level = method<const char*(addr levels, uint32_t level)>(0x4d6730);
inline constexpr auto enter_game_state = plain<void(uint32_t)>(0x4d13e0);
inline addr message_display() { return guest::ref<addr>(0x8ddb38); }
inline constexpr auto show_message = method<void(addr display, const char* text, uint32_t stops_game, uint32_t time, addr done, uint32_t kind, int)>(0x618d60);
inline constexpr auto show_text_for = plain<int(int, const char* text, uint32_t time, addr done, uint32_t kind)>(0x61a3c0);
inline constexpr auto unlock_next_level = plain<void()>(0x4df890);
inline constexpr auto set_mission_won = plain<void(uint32_t)>(0x611e20);
inline constexpr auto send_to_all = method<void(addr objects, uint32_t message, void* data)>(0x43ae50);
inline constexpr auto end_music = plain<void(int, int, float)>(0x5ff880);
inline constexpr auto end_sounds = plain<void(int, int, float)>(0x5ff6e0);
inline constexpr auto set_speed_of_game = plain<void(float)>(0x4d7f50);
inline constexpr auto show_result = plain<void(uint32_t lost)>(0x61a4f0);
inline addr result_display() { return guest::ref<addr>(0x8ddb44); }
inline uint32_t answer_of_player() { return guest::ref<uint32_t>(result_display() + 0x2c); }
inline constexpr auto close_result = method<void(addr display)>(0x619d90);
inline constexpr auto close_victory = plain<void()>(0x617970);
inline constexpr auto somebody_speaks = plain<bool()>(0x602500);
inline constexpr port::Original<addr()> kInputOfMenu = plain<addr()>(0x4d30e0);
template <class T> T* input_of_menu() { return guest::ptr<T>(kInputOfMenu()); }
inline constexpr auto show_all_objectives = method<void(void* manager)>(0x502b60);
inline constexpr auto flush_objectives = method<void(void* manager)>(0x5019b0);
inline constexpr auto restart_objectives = method<void(void* manager)>(0x5031c0);
// ---- targets, pickups, clocks, alarms, sounds at a place
inline constexpr addr kTargetTable = 0x7b99e4, kTargetDamageTable = 0x7b99ac, kTargetInnerTable = 0x7b99a4, kTargetWatcherTable = 0x7b9990, kNoTargetWatcherTable = 0x7b8674,
    kPickupTable = 0x7b9544, kPickupListenerTable = 0x7b9530, kRelayTable = 0x7b9654, kAlarmTable = 0x7b96fc, kSensorTable = 0x7b96a4, kPointSoundTable = 0x7b9594, kStateMachineTable = 0x7b9964;
inline constexpr auto is_shown = plain<int(const void* object)>(0x42f1c0);
struct SavedGame { uint32_t pickups; uint8_t technology, dossiers; }; // pickups: a bit for each
inline SavedGame& saved_game() { return guest::ref<SavedGame>(0x8dda88); }
inline SavedGame& checkpoint() { return guest::ref<SavedGame>(0x8dda80); }
inline constexpr auto save_checkpoint = plain<void()>(0x611d40);
inline constexpr auto clear_checkpoint = plain<void()>(0x611d70);
inline constexpr auto current_slot = plain<addr()>(0x611db0);
inline uint32_t pickups_of_slot(addr slot) { return guest::ref<uint32_t>(slot + 8); }
inline addr pickup_display() { return guest::ref<addr>(0x8ddb48); }
inline constexpr auto show_count_of_pickups = method<void(addr display, uint32_t kind, uint32_t count)>(0x619480);
inline constexpr auto send_to_class = method<void(addr objects, uint32_t type, uint32_t message, void* data)>(0x43adf0);
inline uint32_t& newest_timer() { return guest::ref<uint32_t>(0x8cb23c); }
inline constexpr auto construct_timer_queue = plain<void(void*, int, int)>(0x466500);
inline constexpr auto destruct_timer_queue = plain<void(void*)>(0x4667b0);
inline constexpr auto add_to_queue = plain<int(uint32_t time, void* item, void* queue)>(0x466580);
inline constexpr auto remove_from_queue = plain<int(void* item, void* queue)>(0x4667e0);
inline constexpr auto queue_is_empty = plain<int(void* queue)>(0x4667a0);
inline constexpr auto first_in_queue = plain<const uint32_t*(void* queue)>(0x466740);
inline constexpr auto take_from_queue = plain<addr(void* queue)>(0x466640); // time and item, in static memory
inline addr clock_display() { return guest::ref<addr>(0x8ddb4c); }
inline constexpr auto show_clock = method<void(addr display, uint32_t)>(0x616ef0);
inline constexpr auto hide_clock = method<void(addr display, uint32_t)>(0x616f20);
inline constexpr auto set_clock = method<void(addr display, int32_t milliseconds)>(0x619730);
inline constexpr auto find_in_class = method<addr(addr objects, uint32_t type, uint32_t name)>(0x43ab30);
inline bool front_end_runs() { return guest::ref<uint32_t>(0x8bdd3c) != 0; }
inline void* objective_manager() { return guest::ptr(guest::ref<addr>(0x8cad90)); }
inline constexpr auto make_component_of_class = method<addr(addr registry, const char* class_name, const char* name, void* source)>(0x41dd60);
inline void* globals_of_level() { return guest::ptr(guest::ref<addr>(0x8ca960)); }
inline Ptr<Alarm>& the_alarm() { return guest::ref<Ptr<Alarm>>(0x8cb20c); }
inline Ptr<Clocks>& all_clocks() { return guest::ref<Ptr<Clocks>>(0x8cb238); }
inline constexpr auto inverse_of_object = plain<const Matrix*(const void* object)>(0x42e8f0);
inline constexpr auto hero_teleports = plain<int(void* hero)>(0x4ee210);
inline constexpr auto construct_attached_sound = method<void(void*)>(0x60b0d0);
inline constexpr auto destruct_attached_sound = method<void(void*)>(0x60b100);
inline constexpr auto attach_sound = method<void(void*, void* entity)>(0x60aed0);
inline constexpr auto name_sound = method<void(void* sound, uint32_t name, int, int)>(0x60abf0);
inline constexpr auto sound_is_ready = method<int(void* sound)>(0x60a5c0);
inline constexpr auto stop_point_sound = method<void(void*)>(0x504d60);
inline constexpr auto nearest_listener = plain<addr(const Vec* place, float* distance)>(0x6011e0);
inline constexpr auto place_of_listener = plain<const Vec*(uint32_t number)>(0x4657a0);
inline constexpr auto set_slot_volume = method<void(addr slot, float)>(0x60a300);
// ---- things that move and break, curtains, buttons, emitters
inline constexpr addr kDynamicTable = 0x7b848c, kBodyListenerTable = 0x7b851c, kBodyListenerInnerTable = 0x7b8504, kNoBodyListenerTable = 0x7b763c, kNoBodyListenerInnerTable = 0x7b75e8,
    kDestructibleTable = 0x7b8314, kDestructibleDamageTable = 0x7b82e0, kTargetableDestructibleTable = 0x7b9ad4, kTargetableDestructibleDamageTable = 0x7b9a9c,
    kTargetableDestructibleWatcherTable = 0x7b9b68, kTargetableDestructibleBlipTable = 0x7b9a80, kNoBlipTable = 0x7b7fd0, kNoStepTimerTable = 0x7b82d0, kForceAreaTable = 0x7b81e8, kForceAreaTimerTable = 0x7b81d8,
    kCurtainTable = 0x7b827c, kCurtainDamageTable = 0x7b8244, kButtonTable = 0x7b8064, kButtonDamageTable = 0x7b802c, kButtonInnerTable = 0x7b8024, kButtonWatcherTable = 0x7b8010, kButtonUseTable = 0x7b7fec,
    kNoButtonUseTable = 0x7b7f94, kButtonBlipTable = 0x7b80f0, kEmitterTable = 0x7b8534, kEmitterType = 0x8258b4, kEmitterSceneType = 0x8ca90c, kUsualEmitterSceneType = 0x85d008, kEmitterRemoved = 0x4f8660,
    kPlayingAttachedSounds = 0x8305d0;
inline char* name_of_kind() { return guest::ptr<char>(0x8ca888); } // room for 0x80
inline float part_without_turn() { return guest::ref<float>(0x8ca874); }
inline constexpr auto follow_figure = method<void(addr body_owner)>(0x457240);
inline zge::List& step_timers() { return guest::ref<zge::List>(0x8ca85c); }
inline Ptr<StepTimer>& next_step_timer() { return guest::ref<Ptr<StepTimer>>(0x8ca858); }
inline constexpr auto let_move = plain<int(addr model)>(0x402840);
inline constexpr auto create_cloth = plain<ClothFigure*(void* figure, addr description)>(0x42c530);
inline constexpr auto prepare_cloth = plain<void(ClothFigure*)>(0x42b0c0);
inline constexpr auto settle_cloth = plain<void(ClothFigure*)>(0x42af90);
inline constexpr auto set_cloth_time = plain<void(ClothFigure*, float)>(0x42cb90);
inline constexpr auto simulate_cloth = plain<void(ClothFigure*, float seconds, uint32_t, uint32_t)>(0x42a5c0);
inline constexpr auto destroy_cloth = plain<void(ClothFigure*)>(0x429260);
inline constexpr auto create_curtain_bodies = method<void(void* curtain)>(0x4f58f0);
inline constexpr auto play_moving_sound = method<void(float* time, addr sounds, const Vec* where, uint32_t, float speed, uint32_t)>(0x606ec0);
inline Ptr<zge::Pool>& emitter_pool() { return guest::ref<Ptr<zge::Pool>>(0x8ca940); }
inline constexpr auto release_all = plain<void(void* pool)>(0x434930);
inline constexpr auto find_sounds_of = plain<void(void* emitter, uint32_t)>(0x5eb050);
inline constexpr auto reset_emitter = plain<void(void* body, uint32_t)>(0x441540);
inline constexpr auto delete_particles = plain<void(addr, uint32_t)>(0x440de0);
inline constexpr auto forget_component = method<void(addr registry, void*)>(0x41dc40);
inline constexpr auto leave_hub = method<void(addr hub, void*)>(0x43a550);
inline constexpr auto forget_entity = method<void(addr registry, void*, uint32_t)>(0x41e080);
// ---- sets of sounds
inline constexpr addr kNoSoundsTable = 0x7ac244, kFadingSoundsTable = 0x7ac334, kPlacedSoundsTable = 0x7b8e08, kNoCriesTable = 0x7b8e00, kNoCollisionSoundsTable = 0x7ba8e4, kAISoundsTables[] = {0x7baa38, 0x7baa30, 0x7baa40},
    kMobileCriesTable = 0x7b8e10, kMobileSetTable = 0x7b8e18, kProjectileSetTable = 0x7ba8ec, kProjectileReaderTable = 0x7ba8f4;
inline constexpr auto read_sound = plain<void(const void* xml, const char* name, int, void* to, const char* prefix)>(0x607710);
inline constexpr auto read_sound_flag = plain<int(const void* xml, const char* name, uint32_t otherwise, const char* prefix)>(0x607910);
inline constexpr auto read_sound_number = plain<x87(const void* xml, const char* name, float otherwise, const char* prefix)>(0x6079a0);
inline constexpr auto construct_cries = method<void(void*, const char* name, const char* kind)>(0x606f90);
inline constexpr auto inherit_cries = method<void(void*, const void* from)>(0x607010);
inline constexpr auto read_cries = method<int(void*, const void* xml, const char* prefix)>(0x607c70);
inline constexpr auto read_mobile_sounds = method<int(void*, const void* xml, const char* prefix)>(0x609fc0);
inline constexpr auto inherit_mobile_sounds = method<void(void*, const void* from)>(0x608400);
inline const char* name_attribute() { return guest::ptr<const char>(guest::ref<addr>(0x827418)); }
// ---- files of attacks and reactions
inline constexpr addr kAttackTable = 0x7b78d8, kAttacksTable = 0x7b7930, kReactionTable = 0x7b7b7c, kReactionSetTable = 0x7b7b84, kReactionsTable = 0x7b7cc8;
struct AttackFile { uint32_t is_loaded, name; Ptr<AttackInfo> list[0x20]; };
struct ReactionFile { uint32_t is_loaded, name; Ptr<ReactionSet> list[0x80]; };
inline std::array<AttackFile, 10>& attack_files() { return guest::ref<std::array<AttackFile, 10>>(0x8c8e90); }
inline std::array<ReactionFile, 10>& reaction_files() { return guest::ref<std::array<ReactionFile, 10>>(0x8c93f0); }
inline uint32_t& attack_files_are_clear() { return guest::ref<uint32_t>(0x8c93e4); }
inline uint32_t& attack_file_users() { return guest::ref<uint32_t>(0x8c93e8); }
inline uint32_t& reaction_files_are_clear() { return guest::ref<uint32_t>(0x8ca840); }
inline uint32_t& reaction_file_users() { return guest::ref<uint32_t>(0x8ca844); }
inline uint32_t armor_material() { return guest::ref<uint32_t>(0x8c93e0); } // INFERENCE: of who is hit
inline constexpr auto name_death_animation = method<void(void* attack, const char*)>(0x4f1910);
inline constexpr auto name_block_key = method<void(void* reaction, const char*)>(0x4f2f00);
inline constexpr auto allocate_text = plain<char*(uint32_t bytes, uint32_t line, const char* source)>(0x405ba0);
inline constexpr auto release_text = plain<void(const char*)>(0x405ca0);
inline constexpr auto animation_of_name = plain<addr(const char*)>(0x401790);
inline constexpr auto name_sound_by_text = method<void(void* sound, const char*, int, int)>(0x60ae80);
inline constexpr auto sound_for_material = plain<addr(addr sound, uint32_t material)>(0x6014c0);
inline constexpr auto resolve_sound = method<void(addr slot, addr sound, int)>(0x60a500);
inline zge::ClassPool& effect_pool() { return guest::ref<zge::ClassPool>(0x4ab1128); }
inline constexpr port::OriginalAt<addr(void* effect, EffectOrder*), port::At::Eax, port::At::Esi, port::At::Stack> construct_ordered_effect{0x44e030};
// ---- health
struct RegisteredPools { addr owner, pools; };
inline RegisteredPools (&all_health_pools())[0x200] { return guest::ref<RegisteredPools[0x200]>(0x8c05c0); }
inline int32_t& health_pools_count() { return guest::ref<int32_t>(0x8c15c8); }
inline int32_t& health_pools_made() { return guest::ref<int32_t>(0x8c15c4); }
inline int32_t& most_hit_listeners() { return guest::ref<int32_t>(0x8c15c0); }
inline constexpr addr kHealthPoolsTable = 0x7abf74, kDynamicType = 0x823020, kSilvSamHealthChanged = 0x54b190, kSentinelFrozen = 0x526dd0, kMultiManTired = 0x53ecd0;
inline constexpr auto read_damage_source = plain<int(void* xml, const char* attribute)>(0x5e75f0);
inline constexpr auto read_damage_type = plain<int(void* xml, const char* attribute)>(0x5e76e0);
inline const char* damage_source_attribute() { return guest::ptr<const char>(guest::ref<addr>(0x822fa8)); } // "DamageSource"
inline const char* damage_type_attribute() { return guest::ptr<const char>(guest::ref<addr>(0x822fac)); }
// ---- what a level needs
inline constexpr auto release_memory = plain<void(void*)>(0x405ca0);
inline Ptr<LoaderManager>& loader_manager() { return guest::ref<Ptr<LoaderManager>>(0x8c1850); }
inline Ptr<Loader>& default_loader() { return guest::ref<Ptr<Loader>>(0x8c1854); }
inline constexpr addr kLoaderTable = 0x7ae064, kDefaultLoaderTable = 0x7ae070, kLoaderManagerTable = 0x7ae0c0, kLoadScopeTable = 0x7ae07c, kLoadUpgradeScopeTable = 0x7ae088;
inline constexpr auto profile_index_of = plain<uint8_t(uint32_t hero_kind)>(0x5cc8b0);
inline const uint8_t* learnt_powers() { return plain<const uint8_t*()>(0x611c40)() + 3; } // five for each hero, in the saved game

// ---- subtitles
inline zge::Link& active_subtitles() { return guest::ref<zge::Link>(0x824fa0); }
inline zge::Link& unused_subtitles() { return guest::ref<zge::Link>(0x824fa8); }
inline SubtitleLine* subtitle_lines() { return guest::ptr<SubtitleLine>(0x8c40e0); }
inline SubtitleStyle* subtitle_styles() { return guest::ptr<SubtitleStyle>(0x8c3bd0); }
inline const SubtitleStyle* usual_subtitle_style() { return guest::ptr<const SubtitleStyle>(0x824fb0); }
inline int32_t& subtitle_style_count() { return guest::ref<int32_t>(0x8c40d0); }
inline uint32_t& subtitles_are_on() { return guest::ref<uint32_t>(0x824fc4); }
inline uint32_t& subtitle_is_shown() { return guest::ref<uint32_t>(0x8c40d8); }
inline addr& subtitle_loader() { return guest::ref<addr>(0x8c40d4); }
inline addr subtitle_display() { return guest::ref<addr>(0x8ddb3c); }
inline constexpr auto show_subtitle = method<void(addr display, const SubtitleLine*)>(0x619340);
inline constexpr auto hide_subtitle = method<void(addr display)>(0x6172c0);
inline constexpr addr kSubtitleLoaderTable = 0x7af0f8;

// ---- the player
inline constexpr addr kPlayerTable = 0x7aee84, kPlayerSpawnTable = 0x7aee8c;
inline constexpr auto construct_wolverine = method<addr(addr memory, Player*)>(0x5dcb20);
inline constexpr auto construct_nightcrawler = method<addr(addr memory, Player*)>(0x5d8680);
inline constexpr auto construct_iceman = method<addr(addr memory, Player*)>(0x5d48d0);
inline constexpr auto height_of_camera_target = method<x87(addr camera)>(0x5c14c0);
inline uint32_t player_spawn_type() { return guest::ref<uint32_t>(0x8c3ba0); }

// ---- the loading screen
inline LoadingScreen* loading_screen() { return guest::ptr<LoadingScreen>(0x8c15e8); }
inline constexpr auto construct_gui_root = method<void(void*)>(0x430960);
inline constexpr auto destruct_gui_root = method<void(void*)>(0x4309a0);
inline constexpr auto set_progress = plain<int(addr callback, addr context, float)>(0x449ee0);
inline constexpr auto usual_screen_width = plain<x87()>(0x41f6c0), usual_screen_height = plain<x87()>(0x41f6e0);
inline constexpr auto draw_now = plain<int(addr draw, void* context)>(0x421930);
inline constexpr addr kDrawGui = 0x41ef90;
inline addr query_counter() { return guest::ref<addr>(0x7aa13c); }
inline uint64_t counter_frequency() { return guest::ref<uint64_t>(0x49cf218); }
inline uint64_t& loading_start() { return guest::ref<uint64_t>(0x8c1900); }
inline uint8_t& loading_is_shown() { return guest::ref<uint8_t>(0x8c18fc); }
inline uint8_t& hint_is_changed() { return guest::ref<uint8_t>(0x8c18fd); }
inline uint32_t& last_hint() { return guest::ref<uint32_t>(0x8c18f8); }
inline uint32_t* nightcrawler_hints() { return guest::ptr<uint32_t>(0x8c1858); }
inline uint32_t* wolverine_hints() { return guest::ptr<uint32_t>(0x8c1880); }
inline uint32_t* iceman_hints() { return guest::ptr<uint32_t>(0x8c18a8); }
inline uint32_t* general_hints() { return guest::ptr<uint32_t>(0x8c18d0); }

// ---- a level opens and closes. Names of functions that nobody has rewritten yet are INFERENCE.
inline constexpr auto formatted = plain<const char*(const char* format, const char*)>(0x407610); // in one of four places
inline constexpr auto scan = [](const char* text, const char* format, void* to) { return plain<int(const char*, const char*, void*)>(guest::ref<addr>(0x85cbf0))(text, format, to); };
inline constexpr auto set_upgrade_costs = method<void(void* score, const int32_t* three)>(0x61cb20);
inline constexpr auto set_radar_radius = plain<void(float, float second)>(0x61cb70);
inline constexpr auto stop_quitting = plain<void()>(0x41fbf0), allow_quitting = plain<void()>(0x41fc00);
inline constexpr auto create_picture_set = plain<addr()>(0x432550);
inline constexpr auto close_picture_set = plain<int(addr)>(0x432580);
inline constexpr auto add_picture_file = plain<addr(addr set, const char* name)>(0x432700);
inline constexpr auto finish_picture_set = plain<int(addr)>(0x432910);
inline constexpr auto give_geometries = plain<void()>(0x4487f0);
inline constexpr auto create_physics = plain<int(addr choose_collisions)>(0x41d5a0);
inline constexpr auto destroy_physics = plain<void()>(0x41d770);
inline constexpr addr kChooseCollisions = 0x4d3800, kFoundDeathPlane = 0x4d4320, kTellComponentOfLevel = 0x41e320;
inline addr& level_animations() { return guest::ref<addr>(0x8c1830); }
inline constexpr auto start_draw_heap = plain<void()>(0x4252a0), end_draw_heap = plain<void()>(0x425310);
inline constexpr auto wake_skeletons = plain<void()>(0x41fb60);
inline constexpr auto create_projectiles = plain<void()>(0x4dac90), make_projectile_pools = plain<void()>(0x5a0390);
inline void* level_globals() { return port::virtual_call<void*>(guest::ptr(guest::ref<addr>(0x8ca960)), 11); }
inline constexpr auto link_animation_scripts = plain<void(addr tell, addr registry)>(0x424180);
inline constexpr auto run_start_scripts = plain<void()>(0x424590);
inline constexpr auto prepare_score_display = plain<void()>(0x61c900), end_score_display = plain<void()>(0x61bef0);
inline void set_registry_of_gui(addr registry, addr hub) { guest::ref<addr>(0x4aaf444) = registry, guest::ref<addr>(0x4aaf448) = hub; }
inline constexpr auto remove_all_animations = plain<void()>(0x401530), close_animation_libraries = plain<void()>(0x4014b0);
inline constexpr auto delete_effect_directors = plain<void()>(0x40a560), reset_directors = plain<void()>(0x40a340);
inline constexpr auto delete_animation_scripts = plain<void()>(0x423d60);
inline constexpr auto forget_material_changes = plain<int()>(0x42bee0);
inline constexpr auto end_grab_targets = plain<void()>(0x5e36a0);
inline constexpr auto destroy_task_list = method<void(void*)>(0x442260);

// ---- the game begins and ends with a level
inline constexpr auto set_file_log = plain<void(int32_t)>(0x407050);
inline constexpr auto release_graphics = plain<void()>(0x41fcf0);
inline constexpr auto create_common_table = plain<int(void* table, uint32_t)>(0x404c70);
inline void* effect_table() { return guest::ptr(0x8d073c); }
inline uint32_t& shows_nothing_yet() { return guest::ref<uint32_t>(0x82fbf0); }
inline uint32_t& next_level_mode() { return guest::ref<uint32_t>(0x823188); }
inline constexpr auto start_physics = plain<int()>(0x41d270);
inline constexpr auto end_physics = plain<void()>(0x41d3f0);
inline constexpr auto start_level_objects = plain<int()>(0x4355c0), end_level_objects = plain<int()>(0x435630);
inline constexpr auto prepare_camera = method<void(addr camera, uint32_t, uint32_t)>(0x5c1cd0);
inline constexpr auto start_presentation = plain<void()>(0x5b2300), make_presentation = plain<void()>(0x5b2310), end_presentation = plain<void()>(0x5b2360);
inline constexpr auto begin_gui_pictures = plain<void()>(0x61b970), end_gui_pictures = plain<void()>(0x61b9b0);
inline constexpr auto allocate_named = plain<addr(uint32_t bytes, uint32_t kind, const char* name)>(0x405ba0);
inline constexpr auto set_game_objects = plain<void(addr)>(0x4cde10);
inline constexpr auto load_gui = method<addr(void* screen, void* root, addr pack, const char* file)>(0x433e80);
inline addr gui_pack() { return guest::ref<addr>(guest::to_guest(screen()) + 0x3cc); }
struct GuiPage { uint32_t root[12]; addr gui; };           // of a file: Debug, PauseMenu, Pause, InGame
inline GuiPage& debug_page() { return guest::ref<GuiPage>(0x8c1630); }
inline GuiPage& pause_menu_page() { return guest::ref<GuiPage>(0x8c1664); }
inline GuiPage& pause_page() { return guest::ref<GuiPage>(0x8c1698); }
inline GuiPage& game_page() { return guest::ref<GuiPage>(0x8c16cc); }
inline uint32_t& page_is_shown(addr page) { return guest::ref<uint32_t>(page + 0x148); }
inline constexpr auto find_pause_menu = plain<void()>(0x61b3f0), find_game_page = plain<void()>(0x61a9e0), forget_pause_menu = plain<void()>(0x61a3a0), forget_game_page = plain<void()>(0x619e90);
inline constexpr auto start_score = method<void(void*)>(0x61ca50), end_score = method<void(void*)>(0x61cae0);
inline constexpr auto add_gui_command = method<void(void* screen, const char* name, addr code)>(0x41f5a0);
inline constexpr auto remove_gui_command = method<void(void* screen, const char* name)>(0x41f610);
inline constexpr addr kHideRadar = 0x617510, kShowRadar = 0x617520, kPassEventOn = 0x4de890;
inline constexpr auto forget_gui_changes = method<void(void* screen)>(0x41f540);
inline constexpr auto toggle_event_handler = plain<void(addr)>(0x41ae10);
inline constexpr auto add_load_hook = plain<void(void*)>(0x41a410), remove_load_hook = plain<void(void*)>(0x41a440);
inline void* face_number_hook() { return guest::ptr(0x823178); }
inline constexpr auto read_camera_of_level = method<void(addr camera)>(0x5c2d20);
inline constexpr auto join_camera = method<void(addr camera)>(0x5c11f0), part_camera = method<void(addr camera)>(0x5c1220);
inline constexpr auto finish_gui = plain<void()>(0x61f800);
inline void set_camera_kind(uint32_t kind) { guest::ref<uint32_t>(0x8d6eb8) = guest::ref<uint32_t>(0x8d6250) = kind; }
inline constexpr auto construct_nightcrawler_camera = method<addr(addr memory, addr camera, uint32_t)>(0x5c5500);
inline constexpr auto construct_iceman_camera = method<addr(addr memory, addr camera, void* hero)>(0x5c6a90);
inline constexpr auto construct_wolverine_camera = method<addr(addr memory, addr camera, void* hero)>(0x5cbfc0);
inline constexpr addr kHeroType = 0x82303c;
inline constexpr auto camera_below = method<addr(addr camera, addr behavior)>(0x5c0f30); // the one that comes back after it
inline addr camera_behavior(addr camera) { return guest::ref<uint8_t>(camera + 0xf4) ? guest::ref<addr>(camera + 0xd0 + guest::ref<uint8_t>(camera + 0xf4) * 4) : 0; }
inline constexpr auto end_camera_effects = method<void(addr camera)>(0x5c3170); // its shadow, its picture, what it made transparent
inline constexpr auto release_all_thrown = plain<void()>(0x421e80);
inline constexpr auto apply_picture_tuning = plain<void()>(0x5a9910);
inline constexpr auto release_file_buffer = plain<int()>(0x41f990);
inline addr picture_of_loading() { return guest::ref<addr>(0x8bdd4c); }
inline constexpr auto destroy_all_character_effects = plain<void()>(0x5a5170), end_all_projectiles = plain<void()>(0x4dadb0), destroy_projectile_pools = plain<void()>(0x5a02a0), destroy_projectiles = plain<void()>(0x4dafb0), destroy_target_register = plain<void()>(0x5e30b0);
inline constexpr auto forget_object_names = plain<int()>(0x438cc0), forget_effect_places = plain<int()>(0x42d0c0);
inline constexpr auto uncover_overlay = method<void(void*)>(0x61a0f0);
inline constexpr auto set_next_front_end = plain<void(int32_t)>(0x611ca0);
inline void go_to_front_end() {                             // INFERENCE
    method<void(addr, uint32_t, uint32_t)>(0x62ab20)(guest::ref<addr>(0x8e0470), 0, guest::ref<uint32_t>(0x8e0310));
    guest::ref<uint8_t>(0x8e02d6) = 1;
}

// ---- the program: what it is made of and its modes
struct NumberedAnimation { Ptr<const char> name; addr found; };
inline NumberedAnimation* numbered_animations() { return guest::ptr<NumberedAnimation>(0x822000); }
inline const uint32_t* animations_of_heroes() { return guest::ptr<const uint32_t>(0x822498); } // twelve for each
inline constexpr addr kAnimationTimesTable = 0x7ab068, kAnimationKeyLess = 0x4caba0, kDeleteAnimationTime = 0x4cabc0;
inline constexpr auto allocate_high = plain<addr(uint32_t alignment, uint32_t bytes, uint32_t kind, const char* name)>(0x405cc0);
inline int32_t& program_mode() { return guest::ref<int32_t>(0x8bdd3c); }
inline ProgramMode* program_modes() { return guest::ptr<ProgramMode>(0x822e30); }
inline Ptr<LevelNames>& level_names_place() { return guest::ref<Ptr<LevelNames>>(0x8bdd64); }
inline addr& camera_place() { return guest::ref<addr>(0x8bdd48); }
inline uint8_t& program_reads_files() { return guest::ref<uint8_t>(0x8bdd72); }
inline uint8_t& program_flags() { return guest::ref<uint8_t>(0x8bda04); }
inline uint8_t& unknown_flags_8bd9f8() { return guest::ref<uint8_t>(0x8bd9f8); }
inline float& time_to_quit() { return guest::ref<float>(0x8bdd50); }
inline addr& picture_name() { return guest::ref<addr>(0x8bdd4c); }
inline Ptr<char>& program_text() { return guest::ref<Ptr<char>>(0x8bdd54); }
inline uint32_t& unknown_8bdd40() { return guest::ref<uint32_t>(0x8bdd40); }
inline addr& frame_call_of_program() { return guest::ref<addr>(0x8bdd7c); }
inline uint32_t& language_of_program() { return guest::ref<uint32_t>(0x8bdd5c); }
inline float& time_of_first_picture() { return guest::ref<float>(0x8bdd60); }
inline constexpr auto language = plain<uint32_t()>(0x6d6400);
inline constexpr auto start_script_scope = plain<void()>(0x409f10), end_script_scope = plain<void()>(0x409f80);
inline constexpr auto load_sounds_of_mode = plain<void()>(0x5ffea0), finish_sounds_of_mode = plain<void()>(0x5ff330), forget_sounds_of_mode = plain<void()>(0x600270);
inline constexpr auto new_ears_of_pad = plain<addr*(uint32_t pad)>(0x5ff560);
inline constexpr auto end_all_scenes = plain<void()>(0x5e4af0), forget_scene = plain<void()>(0x424dc0), release_class_pools = plain<void()>(0x409960);
inline constexpr auto end_players = plain<void()>(0x4013d0), end_animation_scripts = plain<void()>(0x423a30), end_scene_effects = plain<void()>(0x4231b0);
inline constexpr auto end_sound_program = plain<void()>(0x5ff540), end_gui = plain<void()>(0x61b930), end_hero_values = plain<void()>(0x5fec70), end_effect_pictures = plain<void()>(0x41fad0);
inline constexpr auto remove_frame_call = plain<void(addr)>(0x422ea0);
inline constexpr auto add_frame_call = plain<addr(uint32_t order, addr code, addr context, uint32_t kinds, addr file, uint32_t line)>(0x422e50);
inline constexpr addr kUpdateEffectPictures = 0x4cdde0, kCoreFile = 0x7abb20;
inline constexpr auto update_effect_pictures = plain<void(float)>(0x420010);
inline constexpr auto exchange_default_mode = plain<uint32_t(uint32_t)>(0x42d880);
inline constexpr auto start_directors = plain<void()>(0x40a020), start_scene_effects = plain<void()>(0x4230f0), start_animation_scripts = plain<void()>(0x4239d0), start_players = plain<void()>(0x4012a0), start_design_readers = plain<void()>(0x4256f0);
inline constexpr auto read_effect_chunks = plain<int()>(0x42d070), read_material_chunks = plain<int()>(0x42be40);
inline constexpr auto start_hero_values = plain<void()>(0x5fed30), start_gui = plain<void()>(0x61b9f0), start_front_end = plain<void()>(0x611df0), start_sounds = plain<void()>(0x5ffb00), start_effect_pictures = plain<void()>(0x41fa20), add_effect_classes = plain<void()>(0x5fe540);
inline constexpr auto load_tuning = method<int(void* table, const char* path, uint32_t*)>(0x426d60);
inline void* tuning_of_program() { return guest::ptr(0x8bddb0); }
inline uint32_t& tuning_is_made() { return guest::ref<uint32_t>(0x8c05b8); }
inline constexpr auto at_exit = plain<int(addr)>(0x7759e6);
inline constexpr addr kDestroyTuning = 0x7987b0, kTuningTable = 0x7b5ac8, kEmptyTuningTable = 0x7b5a94;
inline void* sound_table() { return guest::ptr(0x8d5f64); }
inline constexpr auto construct_camera = method<addr(addr memory, AIEntity*)>(0x5c2010);
struct ActionClass { addr name, create; };                 // for the files of directors
inline constexpr ActionClass kActionClasses[] = {
    {0x7abb14, 0x5e7dd0}, {0x7abafc, 0x5e9040}, {0x7abae8, 0x5eb940}, {0x7abad4, 0x5eba60}, {0x7ababc, 0x5ebba0}, {0x7abaac, 0x5ebd00}, {0x7aba90, 0x5ebe10}, {0x7aba80, 0x5ebf80}, {0x7aba6c,
    0x5ec110}, {0x7aba5c, 0x5ec020}, {0x7aba48, 0x5ec320}, {0x7aba38, 0x5ec440}, {0x7aba28, 0x5ec590}, {0x7aba0c, 0x5ec760}, {0x7ab9f8, 0x5e8640}, {0x7ab9dc, 0x5e8720}, {0x7ab9c0, 0x5e6900},
    {0x7ab9a4, 0x5e69b0}, {0x7ab994, 0x5e6d20}, {0x7ab97c, 0x5e6f50}, {0x7ab968, 0x5e6ff0}, {0x7ab950, 0x5e7080}, {0x7ab940, 0x5e8560}, {0x7ab924, 0x5e9bb0}, {0x7ab904, 0x5e9d00}, {0x7ab8ec,
    0x5e9e60}, {0x7ab8d8, 0x5e9f30}, {0x7ab8c4, 0x5ea030}, {0x7ab8b0, 0x5e95c0}, {0x7ab894, 0x5e92f0}, {0x7ab880, 0x5e8c10}, {0x7ab86c, 0x5e8d80}, {0x7ab85c, 0x5ea220}, {0x7ab840, 0x5e8060},
    {0x7ab824, 0x4cb2c0}, {0x7ab810, 0x4cb370}, {0x7ab800, 0x5e77d0}, {0x7ab7ec, 0x5e7890}, {0x7ab7d4, 0x5e7980}, {0x7ab7bc, 0x5e7a60}, {0x7ab7a4, 0x5e7ad0}, {0x7ab788, 0x5e7b60}, {0x7ab77c,
    0x5ecbb0}, {0x7ab770, 0x5e9790}, {0x7ab75c, 0x5e8960}, {0x7ab750, 0x5fe7b0}, {0x7ab73c, 0x5e6060}, {0x7ab724, 0x5e61f0}, {0x7ab70c, 0x5e6340}, {0x7ab6f4, 0x5e63e0}, {0x7ab6d8, 0x5e66e0},
};
inline constexpr ActionClass kReplacedActionClasses[] = {{0x7f9630, 0x5ea350}, {0x7f9748, 0x5ea450}}; // SetEmit, SetVisible
inline constexpr auto add_action_class = plain<void(addr name, addr create)>(0x409b90);
inline constexpr auto remove_action_class = plain<void(addr name)>(0x409c20);
struct CommandLine { addr options; uint32_t count; };
inline constexpr addr kCommandOptions = 0x7ab070;
inline constexpr auto read_command_line = method<void(CommandLine*, uint32_t count, addr words)>(0x5c0c30);
inline constexpr auto step_camera = method<void(addr camera, float dt)>(0x5c27c0);
inline constexpr auto update_console = plain<void(float dt)>(0x61bc20);
inline constexpr auto loading_picture_shown = plain<int()>(0x424dd0);
inline constexpr auto set_loading_picture_shown = plain<void(uint32_t)>(0x424de0);
inline constexpr auto hide_first_picture = plain<void()>(0x430150);
inline constexpr auto create_menu = plain<int()>(0x613290);
inline constexpr auto step_menu = plain<int(float)>(0x612590);
inline constexpr auto end_menu = plain<void()>(0x612730);
inline addr* effect_loaders() { return guest::ptr<addr>(0x8d0748); }
struct ScopeClass { uint32_t tag, place; addr table; };
inline constexpr ScopeClass kEffectLoaders[] = {{0xd8b9025, 0, 0x7ab6ac}, {0x5cf60d8, 1, 0x7ab6b8}, {0x923ee54, 3, 0x7ab6d0}, {0xcf6cf3, 2, 0x7ab6c4}}; // CharacterFXScene, CharacterFX, EventRecord, CharacterEvents
inline addr& xml_loader_place() { return guest::ref<addr>(0x4aaf3c8); }
inline constexpr addr kCameraBehaviorTable = 0x7ab340;
inline constexpr addr kXmlScopesTable = 0x7b5b88, kXmlLoaderTable = 0x7b5b9c, kXmlLoaderInnerTable = 0x7b5bb0;
inline uint32_t& movies_are_off() { return guest::ref<uint32_t>(0x8c3a04); }
inline addr running_movie() { return guest::ref<addr>(0x8c3a3c); }
inline uint32_t movie_has_begun() { return guest::ref<uint32_t>(0x8c3a38); }
inline uint32_t movie_is_wanted() { return guest::ref<uint32_t>(0x8c3a34); }
inline constexpr auto movie_runs = plain<int(addr)>(0x44ae60);
inline constexpr auto forget_wanted_sound = plain<void()>(0x5fe8f0);
inline constexpr auto shows_movies = plain<uint8_t()>(0x611d30);
inline constexpr auto play_movie = plain<void(const char* name, uint32_t next_mode, uint32_t, uint32_t, uint32_t, uint32_t)>(0x4d85e0);
inline uint32_t front_end_state() { return guest::ref<uint32_t>(0x8251ac); }
inline constexpr auto angle_of_camera = plain<int32_t(addr target)>(0x40eda0);
inline constexpr auto set_camera_angle = plain<void(addr camera, int32_t)>(0x40e870);
inline constexpr auto look_from_behind = method<void(addr camera)>(0x5c2ad0);
inline ViewAngle& view_angle() { return guest::ref<ViewAngle>(0x8bd868); }
inline HeroFade& hero_fade() { return guest::ref<HeroFade>(0x8bd848); }
struct Collected { uint8_t unknown_00[4], first, second, unknown_06[2], is_new; }; // in this mission
inline Collected* collected() { return plain<Collected*()>(0x611bf0)(); }
inline constexpr auto turn_model = plain<void(addr, const Matrix*)>(0x40d520);
inline constexpr auto set_object_matrix = plain<void(addr object, const Matrix*)>(0x42e860);
inline constexpr auto scene_object_of = plain<addr(addr object, uint32_t makes)>(0x458500);
inline constexpr auto throw_projectile = plain<void*(uint32_t kind, const Vec* from, const Vec* rotation, int, AIEntity* owner, void* target, uint32_t damage, int)>(0x4db090);
inline constexpr auto find_effect_of_level = plain<addr(uint32_t name)>(0x40bcf0);
// ---- the loading screen begins
struct LoadingTime { uint32_t level; float with_hints, without; }; // seconds
inline std::span<const LoadingTime> loading_times() { return {guest::ptr<const LoadingTime>(0x824808), 34}; }
inline bool picture_is_wide() { return guest::ref<uint32_t>(0x85cdb0) != 0; }
inline constexpr addr kShowLoading = 0x4d79e0;

// ---- cloth that hangs on a figure, made by the files of the figure
inline constexpr auto create_figure_cloth = plain<ClothFigure*(addr model, addr asset, uint32_t name)>(0x42bfe0);
inline constexpr auto cloth_by_name = plain<addr(addr asset, uint32_t name)>(0x42bfa0);
inline constexpr auto place_cloth_point = plain<void(ClothFigure*, addr point)>(0x4285b0);
inline constexpr auto set_cloth_stiffness = plain<void(ClothFigure*, float)>(0x42cb90);
inline constexpr auto update_model = plain<void(addr model)>(0x4589d0);

// ---- the way that an animation walks
inline constexpr auto find_tracks = plain<void(addr animation, void* to, uint32_t bone)>(0x41b700);
inline constexpr auto sample_turn = plain<void(void* tracks, float time, Vec* to)>(0x41b780);
inline constexpr auto sample_place = plain<void(void* tracks, float time, Vec* to)>(0x41b7c0);
inline constexpr auto last_run = plain<uint32_t(addr model)>(0x403370);

// ---- the menus of a film in the program's own format; its names come from the film
inline constexpr auto close_pictures_of_menu = plain<void()>(0x60d600), update_film = plain<void()>(0x60db80), prepare_film = plain<void()>(0x60dfc0);
inline constexpr auto set_dialog_handler = plain<void(addr code, void* context)>(0x60d590);
inline constexpr addr kAskDialog = 0x4e2fa0;
inline constexpr auto construct_film = method<void(void*)>(0x611530);
inline constexpr auto destruct_film = method<void(void*)>(0x6111e0);
inline constexpr auto close_film = method<void(void*)>(0x6117d0);
inline constexpr auto create_film = method<void(void*)>(0x6115c0);
inline constexpr auto open_film = method<void(void*, uint32_t, uint32_t)>(0x6113f0);
inline constexpr auto step_film = method<void(void*, float)>(0x611910);
inline constexpr auto widen = plain<uint32_t(void* to, const char* from)>(0x611180);
inline constexpr auto compare_text = plain<int(const char*, const char*)>(0x6d3c50);
inline constexpr auto insert_texts = plain<void(char* to, const char* from)>(0x407350);
inline constexpr auto picture_set_of_menu = plain<addr()>(0x432540);
inline constexpr auto forget_physics_of_menu = plain<void()>(0x41d450);
inline constexpr auto set_camera_kind_of = plain<void(addr camera, uint32_t)>(0x40e8f0);
inline constexpr auto prepare_menu_camera = method<void(addr camera, uint32_t)>(0x5c1bd0);
struct Colour { uint8_t red, green, blue, alpha; };
inline constexpr auto set_background_colour = plain<void(addr target, const Colour*)>(0x40f560);
inline constexpr auto set_fog_colour = plain<void(addr target, const Colour*)>(0x40f580);
inline constexpr auto set_far = plain<float(addr target, float)>(0x40edb0);
inline constexpr auto set_fog_near = plain<float(addr target, float)>(0x40f5a0);
inline constexpr auto set_fog_far = plain<float(addr target, float)>(0x40f5c0);
inline constexpr auto set_fog_kind = plain<void(addr target, uint32_t)>(0x40f5e0);
inline constexpr auto keep_fog = plain<void(addr target)>(0x40f810);
inline float& far_of_camera() { return guest::ref<float>(0x8d632c); }
inline const Vec& zero_place() { return guest::ref<Vec>(0x4aaf480); }
inline constexpr addr kNoTurn = 0x85ce80, kFrontEndTable = 0x7b5c20, kEmptyFrontEndTable = 0x7b5c08;
// ---- the engine's questions at the start and the end
inline constexpr auto allocate_aligned = plain<void*(uint32_t alignment, uint32_t bytes, uint32_t kind, const char* name)>(0x405c20);
inline constexpr auto allocate_zeroed = plain<void*(uint32_t count, uint32_t bytes, uint32_t kind, const char* name)>(0x405be0);
inline constexpr auto resize = plain<void*(void*, uint32_t bytes, uint32_t kind, const char* name)>(0x405c60);
struct MemoryHooks { addr allocate, allocate_aligned, release, resize, allocate_zeroed; };
inline MemoryHooks& memory_hooks() { return guest::ref<MemoryHooks>(0x4aaf3cc); }
inline constexpr MemoryHooks kMemoryHooks{0x4d7cc0, 0x4d7ce0, 0x4d7d00, 0x4d7d10, 0x4d7d30};
inline uint32_t european_version() { return guest::ref<uint32_t>(0x8bdd68); }
inline uint32_t french_version() { return guest::ref<uint32_t>(0x8bdd6c); } // INFERENCE
inline StepLog& step_log() { return guest::ref<StepLog>(0x8c391c); }
inline uint8_t* logged_steps() { return guest::ptr<uint8_t>(0x8c191c); }
inline constexpr auto write_file = plain<uint32_t(void*, const void*, uint32_t bytes, addr done)>(0x406a40);

// ---- small things
inline constexpr addr kFadeHeroEventTable = 0x7ab2e8, kSceneEventTable = 0x7ab2c8, kFunctionTable = 0x7b874c, kGlobalsTable = 0x7b88cc;
inline Pool& fade_hero_events() { return guest::ref<Pool>(0x8bd824); }
inline Ptr<zge::Pool>& function_memory() { return guest::ref<Ptr<zge::Pool>>(0x8ca954); }
inline Ptr<Globals>& created_globals() { return guest::ref<Ptr<Globals>>(0x8ca960); }
inline constexpr auto allocate_sound = plain<addr(uint32_t bytes)>(0x5ff0c0);
inline constexpr auto update_sound_loop = method<void(void*, addr settings, float, const Vec* place, uint32_t, float, uint32_t, uint32_t, uint32_t, uint32_t)>(0x608460);
inline constexpr auto parts_of_model = plain<addr(addr model)>(0x45b750);
inline constexpr auto move_emitter = plain<void(addr emitter, const Matrix*)>(0x4416f0);
inline constexpr auto set_turn_of_bone = plain<void(void* bone, const Vec*)>(0x41a4e0), set_place_of_bone = plain<void(void* bone, const Vec*)>(0x41a520);
inline constexpr auto remove_camera_behavior = method<void(addr camera, void* behavior)>(0x5c1410), add_camera_behavior = method<void(addr camera, void* behavior)>(0x5c1330);
inline constexpr auto construct_spline_camera = method<void*(void*, addr camera, addr path, addr look_path)>(0x5c9510);
inline constexpr addr kCameraBehaviorType = 0x822470, kSplineCameraType = 0x825854;
inline Ptr<SharedTargetList>& shared_targets() { return guest::ref<Ptr<SharedTargetList>>(0x8cb4d0); }
inline constexpr auto construct_enemy_list = method<void(void*)>(0x5e2100), destruct_enemy_list = method<void(void*)>(0x5e2720);
inline addr& enemy_update_call() { return guest::ref<addr>(0x8cc22c); }
inline constexpr addr kUpdateEnemyPoses = 0x521360, kAIEntityFile = 0x7bb2e0, kDestroyTree = 0x51f0f0;
inline constexpr auto place_property = plain<void(addr properties, int kind, uint32_t at, Vec* to)>(0x434a40);
inline constexpr addr kEnemyAreaTable = 0x7bb9b4;
inline constexpr auto add_area_to_spawner = method<uint8_t(void* spawner, void* area)>(0x537130);
inline constexpr addr kRagdollDeathTable = 0x7bc588;
inline float ragdoll_fade_time() { return guest::ref<float>(0x8cccc0); }
inline float ragdoll_duration() { return guest::ref<float>(0x8ccca8); }
} // namespace original

namespace text {
inline constexpr OriginalText kNoText{0x7f7c8a};
inline constexpr OriginalText kNoLevelName{0x7adfec};
inline constexpr OriginalText kHintText{0x7ae5c8}, kLoadingBarWidth{0x7ae5a4}, kLoadingScreenFile{0x7ab688}, kGameName{0x7ac1c0}, kInGameFile{0x7ac1b4}, kPauseFile{0x7ac1a8}, kDebugFile{0x7ac19c}, kPauseMenuFile{0x7ac18c},
    kCommonLoads{0x7ac16c}, kHideRadar{0x7ac150}, kShowRadar{0x7ac134}, kCommon{0x7add6c}, kLoadsOfLevel{0x7add74}, kTuningOfLevel{0x7add28}, kObjectivesOfLevel{0x7add14}, kTuningFile{0x7abb44}, kShellLoads{0x7ab66c}, kTimeLog{0x7abb58}, kAnimationTimes{0x7ab038}, kPositionX{0x7ae65c}, kDirectAllocate{0x7ae668}, kDirectAligned{0x7ae684}, kDirectResize{0x7ae6a4}, kDirectZeroed{0x7ae6c0},
    kFrenchPicture{0x7ae6dc}, kSpanishPicture{0x7ae6fc}, kItalianPicture{0x7ae71c}, kAmericanPicture{0x7ae73c}, kEuropeanPicture{0x7ae758}, kScopeLabel{0x7b5b6c}, kBarMostWidth{0x7ae634}, kHintFrameVisible{0x7ae61c}, kHintsVisible{0x7ae60c},
    kBarBottomVisible{0x7ae5f4}, kBarTopVisible{0x7ae5dc}, kFes{0x7abfc4}, kSwitchScreen{0x7b5c74}, kClosePopup{0x7b5c90}, kDialogResponse{0x7b5bb8}, kBootFinished{0x7b5c34}, kConsole{0x7b5c54}, kLanguage{0x7b5cb0},
    kDialogTitle{0x7b5dc0}, kDialogPrompt{0x7b5da4}, kButtonText1{0x7b5d84}, kButtonText2{0x7b5d64}, kDefaultButton{0x7b5d40}, kDialogType{0x7b5d20}, kReopenPopup{0x7b5cfc}, kPopup{0x7b5ce4}, kWholeNumber{0x7f92ec}, kNumber{0x7f9538};
inline constexpr OriginalText kPauseMenu{0x7ac25c}, kCutSceneLetterBox{0x7ac248}, kFov{0x7ac23c}, kMotionBlur{0x7ac230}, kScreenWidth{0x7ac280}, kScreenHeight{0x7ac270}, kSize{0x7ac268}, kTime{0x7ac28c},
    kFadeScreenVisible{0x7ac294}, kBottomRightAlpha{0x7ac2a8}, kBottomLeftAlpha{0x7ac2cc}, kTopRightAlpha{0x7ac2f0}, kTopLeftAlpha{0x7ac310}, kFadeInTimeProperty{0x7ac360}, kFadeOutTimeProperty{0x7ac354},
    kFadeOutIsDone{0x7ac37c}, kFadeInIsDone{0x7ac36c};
inline constexpr OriginalText kStormAnimations{0x7c0c14}, kNpcFile{0x7b9850}, kStormClass{0x7acd00}, kStormName{0x7c0c84};
inline constexpr OriginalText kFunction{0x7acf78}, kFunctionUpdate{0x7c0e44}, kFunctionReset{0x7c0e50}, kActivateButtonPrompt{0x7c0db4}, kDeactivateButtonPrompt{0x7c0d94}, kDisplayText{0x7c0d88},
    kDisplayHaltedText{0x7c0d74}, kPlayDirector{0x7c0d64}, kAlarmClass{0x7acda8}, kSetFunctionData{0x7b8794};
inline constexpr OriginalText kAttackImpactLabel{0x7b78dc}, kImpactLabel{0x7b7b88}, kDeathLabel{0x7b7bbc}, kBlockLabel{0x7b7bf0}, kBlockLeftLabel{0x7b7c24}, kBlockRightLabel{0x7b7c5c};
inline constexpr OriginalText kPositionAtClosestPoint{0x7ba974}, kTriggerAtClosestPoint{0x7ba95c}, kPanWidth{0x7ba950}, kOneShot{0x7ba948}, kAttachActivate{0x7ba938}, kTriggerDistance{0x7ba928}, kOneShotDeactivate{0x7ba914}, kAmbiencePitch{0x7ba904}, kFadeInTime{0x7ac360}, kfadeInTime{0x7ba998}, kFadeOutTime{0x7ac354}, kfadeOutTime{0x7ba98c}, kAmbienceSound{0x7ba9e8}, kAmbience2Sound{0x7ba9d8}, kActivateSound{0x7ba9c8}, kDeactivateSound{0x7ba9b8}, kDeactivate2Sound{0x7ba9a4}, kFireEmptySound{0x7baa1c}, kFireGateTime{0x7baa0c}, kCollisionSound{0x7baaa4}, kCollisionGateTime{0x7baa90}, kMinGainSpeed{0x7baa80}, kMaxGainSpeed{0x7baa70}; // attributes of sounds
inline constexpr OriginalText kAlarm{0x7b9744}, kRelay{0x7acd70};
inline constexpr OriginalText kCameraControl{0x7b9120}, kMovementControl{0x7b9130}, kNoKeyBound{0x7b9110}, kObjectiveStorm{0x7b9180}, kCallStorm{0x7b9174}, kObjectiveManager{0x7b8f90}, kTwoTexts{0x7f9128},
    kConsoleText{0x7b91c8}, kObjectiveComplete{0x7b9230}, kObjectiveFailure{0x7b9218}, kObjectiveActivation{0x7b9200}, kObjectiveIncrement{0x7b91e8}, kObjectiveReminder{0x7b91d0},
    kMissionReset{0x7b929c}, kMissionFailed{0x7b92d4}, kMissionComplete{0x7b92b8};
inline constexpr OriginalText kMobile{0x7accdc};
inline constexpr OriginalText kLightChannels[] = {{0x7fd4cc}, {0x7b77c4}, {0x7b77ac}, {0x7b7798}}; // colour, multiplier, both ends of the attenuation
inline constexpr OriginalText kNameNotActivated{0x7fa158}, kRun{0x7bd604}, kWalk{0x7bbd24}, kIdle{0x7bb5c4}, kCombatIdle{0x7bc074}, kReload{0x7bc684}, kReloadKneeling{0x7bc68c}, kImpactLight{0x7bbb64}, kDeathLight{0x7bbb54}, kDot{0x7fa6d0}, kNoBehaviorNamed{0x7bae64}, kNoBehaviorNumbered{0x7bae24}, kNoEntityWithHash{0x7bc838}, kAdvance{0x7bdf38},
    kKneelShoot{0x7bdff4}, kBurstFire{0x7bdfd8}, kTurnLeft{0x7bba30}, kTurnRight{0x7bba3c};
}
} // namespace xmn::world
