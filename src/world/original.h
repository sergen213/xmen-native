#pragma once
// Functions and variables of the original program that this module still uses. Entries disappear with their rewrite.
#include "world/base.h"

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
struct TargetInfo;
struct AttackInfo;
struct TaskData;
struct Setting;
struct RunningBehaviors;
struct ActionTimes;
struct BehaviorLibrary;
struct BehaviorRecords;
struct Entity;                                             // anything in the scene

// A text of the program, for original functions that take one.
struct OriginalText {
    addr at;
    operator const char*() const { return guest::ptr<const char>(at); }
};

namespace original {
using port::Convention;
template <class S> constexpr port::Original<S> plain(addr at) { return {"xmen", at, Convention::Cdecl}; }
template <class S> constexpr port::Original<S> method(addr at) { return {"xmen", at, Convention::Thiscall}; }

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
inline constexpr auto on_screen = plain<int(const Vec* place)>(0x4e11f0);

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
inline constexpr auto closest_on_path = plain<float(addr path, const Vec* place, uint32_t* segment, float* unknown, float within)>(0x4e13f0);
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
inline constexpr addr kRayHitsTable = 0x7bba50;
inline constexpr auto physics_world = plain<void*()>(0x41d7e0);
inline constexpr auto cast_ray = method<void(void* world, const Ray*, RayHits*)>(0x6f5f20);
inline constexpr auto entity_of_body = plain<void*(addr body)>(0x4e0630);
inline constexpr auto entity_of_ground = plain<void*(addr body)>(0x41e4f0);
inline constexpr auto grow_array = plain<void(void* array, uint32_t bytes)>(0x6d2430);
inline addr allocate_physics(uint32_t bytes) { return port::virtual_call<addr>(guest::ptr(guest::ref<addr>(0x9b1660)), 4, bytes, 0x14); }
// Havok keeps returned memory for itself. Its contents do not matter any more, but the comparison cannot know that.
inline void release_physics(addr memory, uint32_t bytes) {
    port::garbage(guest::ptr(memory), bytes);
    port::virtual_call<void>(guest::ptr(guest::ref<addr>(0x9b1660)), 5, memory, bytes, 0x14);
}
inline addr allocate_physics_block(uint32_t bytes, uint32_t kind) { return port::virtual_call<addr>(guest::ptr(guest::ref<addr>(0x9b1660)), 4, bytes, kind); }
inline void release_physics_block(addr memory, uint32_t bytes, uint32_t kind) {
    port::garbage(guest::ptr(memory), bytes);
    port::virtual_call<void>(guest::ptr(guest::ref<addr>(0x9b1660)), 5, memory, bytes, kind);
}
inline constexpr auto construct_map = method<addr(addr memory)>(0x6d29a0); // hkStringMap: text -> number
inline constexpr auto destruct_map = method<void(addr map)>(0x6d29e0);
inline constexpr auto first_key = method<addr(addr map)>(0x6d2760);
inline constexpr auto find_key = method<addr(addr map, const char* key)>(0x6d2850);
inline constexpr auto is_valid_key = method<void(addr map, uint8_t* to, addr key)>(0x6d2b80);
inline constexpr auto value_of_key = method<addr(addr map, addr key)>(0x6d2780);
inline constexpr auto insert_key = method<void(addr map, const char* key, addr value)>(0x6d27a0);
inline constexpr auto remove_key = method<void(addr map, addr key)>(0x6d28d0);
inline constexpr auto construct_capsule = method<addr(addr memory, const Vec* bottom, const Vec* top, float radius)>(0x6d7f40);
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
inline constexpr auto find_effect = plain<addr(uint32_t name)>(0x4df9b0);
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
inline addr next_effect() { return guest::ref<addr>(0x4ab1148); }       // that the pool of effects gives out next
inline constexpr auto construct_hash_entry = plain<void(void*)>(0x404d40);
inline constexpr auto end_effect_at = method<void(addr effect, addr other)>(0x44e750);
inline constexpr auto set_effect_kind = method<void(addr effect, uint32_t)>(0x44e7f0);
inline constexpr auto tell_effect = method<void(addr effect, uint32_t name, const Vec* place)>(0x44ebb0);
inline uint32_t effect_in_air() { return guest::ref<uint32_t>(0x49c5240); }
inline uint32_t effect_on_wall() { return guest::ref<uint32_t>(0x49c5260); }
inline constexpr auto construct_effect_order = method<EffectOrder*(EffectOrder*, uint32_t name, addr owner)>(0x43b140);
inline constexpr auto create_effect = plain<addr(EffectOrder*)>(0x420200);
inline constexpr auto effect_at = plain<addr(uint32_t name, addr model)>(0x51fd50);
inline constexpr auto set_effect_matrix = method<void(addr effect, const Matrix*)>(0x43b1f0);
inline constexpr auto advance_effect = method<void(addr effect, float seconds)>(0x44e570);
inline constexpr auto rotation_between = plain<void(Vec* to, const Vec* from, const Vec* other, float part)>(0x41c230);
inline constexpr auto rotation_towards = plain<Vec*(Vec* to, const Vec* up, const Vec* direction)>(0x41cb50);
inline constexpr auto add_scaled = plain<void(Vec* to, const Vec* from, const Vec* step, float)>(0x410a10);
inline constexpr auto phase_of_pool = method<uint32_t(addr pools, uint32_t which)>(0x4cef70);

// ---- weapons
inline constexpr addr kRayWeaponTable = 0x7bcc9c;
inline constexpr auto turn_about = plain<void(Vec* to, const Vec* from, const Vec* axis, float degrees)>(0x4e1720);
inline constexpr auto sort_hits = method<void(RayHits*)>(0x6d8dc0);
inline constexpr auto ground_kind = plain<int(addr ground, uint32_t part, uint32_t* to)>(0x4dc070);
inline constexpr auto material_of_kind = plain<uint32_t(uint32_t)>(0x5ff5e0);
inline constexpr auto set_slot_strength = method<void(addr slot, float)>(0x60a360);
inline constexpr auto construct_flying_sound = method<void(void*)>(0x4daa20);
inline constexpr auto destruct_flying_sound = method<void(void*)>(0x4daa80);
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
inline constexpr auto instance_of_figure = plain<addr(addr figure)>(0x4dfb20);
inline constexpr auto prepare_instance = plain<void(addr instance, int, int)>(0x457670);
inline constexpr auto show_instance = plain<void(addr instance, uint32_t on, int)>(0x42f180);
inline constexpr auto body_of_instance = plain<addr(addr instance)>(0x457550);
inline constexpr auto attach_figure = plain<void(addr figure, addr to, addr bone)>(0x40d8c0);
inline constexpr auto move_figure = plain<void(addr figure, const Vec*)>(0x40cf30);
inline constexpr auto turn_figure = plain<void(addr figure, const Vec* rotation)>(0x40d490);
inline const Matrix* figure_rotation() { return guest::ptr<const Matrix>(0x85cea0); } // that weapons have in a hand
inline constexpr auto identity_rotation = plain<void(Vec*)>(0x41bb70);
inline constexpr auto construct_sound_slot = method<void(addr)>(0x60a1c0);
inline constexpr auto destruct_sound_slot = method<void(addr)>(0x60a6e0);
inline constexpr auto find_meeting = plain<int(void* lead, Vec* to)>(0x4e0d90);
inline const Vec& straight_ahead() { return guest::ref<Vec>(0x85cf00); }
inline constexpr auto projectile_kind = plain<void*(uint32_t number)>(0x4da9d0);
inline constexpr addr kProjectileWeaponTable = 0x7bcc04, kMeleeTable = 0x7bcb00, kMeleeListenerTable = 0x7bcaf0, kPhantomMeleeTable = 0x7bcbd0,
    kPhantomMeleeListenerTable = 0x7bcbc0, kPlainListenerTable = 0x7b87c4, kPairCollectorTable = 0x7af14c, kAttackCollisionTable = 0x7bcb34;
inline constexpr auto update_sound = method<void(void* source, addr sound, float dt, const Vec* where, int)>(0x4ef570);
inline uint32_t& most_parts() { return guest::ref<uint32_t>(0x8ccfc8); }
inline float& parts_factor() { return guest::ref<float>(0x8ccfe0); }
inline constexpr auto matrix_away = plain<void(Matrix* to, Vec* direction)>(0x5b24d0);
inline constexpr auto construct_phantom = method<addr(addr memory, addr shape, const void* transform, uint32_t filter)>(0x6fa350); // hkSimpleShapePhantom
inline constexpr auto add_phantom_listener = method<void(addr phantom, void*)>(0x6f59b0);
inline constexpr auto add_phantom = method<void(addr world, addr phantom)>(0x6f6870);
inline constexpr auto remove_phantom = method<void(addr world, addr phantom)>(0x6f6450);
inline constexpr auto move_phantom = method<void(addr phantom, const void* transform)>(0x6fc490);
inline constexpr auto set_physics_rotation = method<void(void* transform, const Vec* rotation)>(0x70cb30);
inline constexpr auto physics_rotation_of = method<void(Vec* rotation, const void* transform)>(0x70c4d0);
inline constexpr auto physics_rotation_between = method<void(Vec* to, const Vec* from, const Vec* other, float part)>(0x70c5f0);
inline constexpr auto normalize_rotation = method<void(Vec*)>(0x4f4ee0);
inline constexpr auto find_child = plain<addr(addr model, uint32_t name)>(0x40db80);
inline constexpr auto matrix_of_child = plain<const Matrix*(addr child)>(0x40cfa0);
inline constexpr auto throw_projectile = plain<void*(uint32_t kind, const Vec* from, const Vec* rotation, int, AIEntity* owner, void* target, uint32_t damage, int)>(0x4db120);
inline constexpr auto start_sound = method<int(void* source, addr sound, int, const Vec* where, int, int, int, int, int, int, int, int, int)>(0x607a20);

// ---- entity
inline addr newest_projectile() { return guest::ref<addr>(0x8c3ba8); }
inline constexpr auto set_melee = method<void(addr component, uint32_t on, float time)>(0x538a40);
inline constexpr auto set_phantom_melee = method<void(addr component, uint32_t on, float time)>(0x539540);
inline constexpr auto show_melee = method<void(addr component, uint32_t on)>(0x5385d0);
inline constexpr auto show_gun = method<void(addr component, uint32_t on)>(0x53a0e0);
inline constexpr auto find_transition = plain<addr(uint32_t name)>(0x4df9b0);
inline constexpr auto construct_transition = method<addr(addr memory, addr definition, uint32_t)>(0x5e5a80);
inline Pool& transition_pool() { return guest::ref<Pool>(0x8d8008); }
inline constexpr auto delete_effect = plain<addr(addr)>(0x40a3b0);
inline constexpr auto activate_object = method<int(AIEntity*)>(0x4f0db0);
inline uint32_t& scene_runs() { return guest::ref<uint32_t>(0x8c17f8); } // a cut scene of the game's engine
inline uint32_t& scene_hides_enemies() { return guest::ref<uint32_t>(0x8c17f0); }
inline constexpr auto stop_watching = method<void(void* entity, addr* watcher)>(0x413a10);
inline constexpr auto watch = method<void(void* entity, addr* watcher)>(0x4139b0);
inline constexpr auto game_objects = plain<addr()>(0x4cde30);
inline addr named_objects() { return guest::ref<addr>(game_objects() + 0xc) + 0x38; }
inline constexpr auto find_named = method<addr(addr objects, uint32_t name)>(0x43abd0);
struct TargetList { Ptr<AIEntity> chooser; Ptr<Entity> before; uint32_t targets[8]; addr order, choice; };
struct SharedTargetList : TargetList {};
inline constexpr auto shared_target_list = plain<SharedTargetList*()>(0x519c20);
inline constexpr auto fill_target_list = method<void(SharedTargetList*)>(0x519c70);
inline constexpr auto first_target = method<void*(void* targets, addr test)>(0x5e2350);
inline constexpr auto update_cloth = method<void(void*, float dt)>(0x4e4ee0);
inline constexpr auto set_ragdoll_part = method<void(void*, float)>(0x46b640);
inline constexpr auto open_pool = method<void(void* pools, int open, int which)>(0x4cf040);
inline constexpr auto pool_is_open = method<int(void* pools, int which)>(0x4cf020);
inline uint32_t& name_of_blocking() { return guest::ref<uint32_t>(0x8cc4f4); }
inline uint32_t& names_known() { return guest::ref<uint32_t>(0x8cc4f8); }
inline uint32_t& level_kind() { return guest::ref<uint32_t>(0x8bd9fc); }
inline constexpr auto voice_place = method<const Vec*(AIEntity*, addr)>(0x4ef5d0);
inline constexpr auto play_sound = method<int(const void* sound, const Vec* where, int, int, float volume)>(0x60ab80);
inline constexpr auto named_voice = method<void*(addr sound, uint32_t name, uint32_t otherwise)>(0x4f0f20);
inline constexpr auto occupy_place = method<int(AIEntity*, const Vec* to, addr place)>(0x529fe0);
inline constexpr auto send_script_message = plain<int(uint32_t message, AIEntity*)>(0x505e40);
inline constexpr addr kAnimationEvent = 0x529390;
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
inline constexpr auto sound_mark = plain<uint32_t(void* mark, const Vec* where, int, uint32_t voice, uint32_t field, int)>(0x4f0e10);
inline constexpr auto voice_mark = plain<uint32_t(void* mark, const Vec* where, int, uint32_t voice, int)>(0x4f0e80);
inline constexpr auto step_mark = plain<uint32_t(void* mark, const Vec* where, int, uint32_t material, uint32_t ground, int)>(0x4f14e0);
inline constexpr auto material_of_ground = plain<uint32_t(addr ground, uint32_t part)>(0x4f0eb0);
inline constexpr auto mark_number = plain<uint32_t(addr marks, uint32_t name)>(0x41ae30);
inline constexpr auto mark_field = plain<const uint8_t*(addr marks, uint32_t name, int otherwise)>(0x41aea0);
inline constexpr auto start_tracer = plain<void(const void* tracer)>(0x5b7cd0);
inline constexpr auto end_tracer = plain<void(const void* tracer)>(0x5b7900);
inline constexpr auto freeze_figure = plain<void(addr model, int runs)>(0x4202e0);
inline constexpr auto construct_thrown_task = method<addr(void* task, const void* order, uint32_t touches)>(0x522e50);
inline constexpr auto target_message = method<uint32_t(AIEntity*, uint32_t name, void* data)>(0x5085a0);
inline constexpr auto target_damage = method<int(addr damage_interface, const void* damage, uint32_t)>(0x508180);
inline constexpr auto target_end = method<void(AIEntity*)>(0x5081c0);
inline constexpr auto target_update = method<void(AIEntity*, float dt)>(0x508730);
inline constexpr auto pool_is_used = method<int(void* pools, int which)>(0x4cf090);
inline constexpr auto set_pool_change = method<void(void* pools, int which, int, int)>(0x4cecf0);
inline constexpr auto frozen_effect = method<void(addr effects, addr definition, addr model, addr* to, int)>(0x5a4b20);
inline constexpr auto matrix_facing = plain<void(Matrix* to, const Vec* direction)>(0x4e00d0);
inline constexpr auto place_of_body = method<const Vec*(addr proxy)>(0x70fb80);
inline constexpr auto set_place_of_body = method<void(addr proxy, const Vec*)>(0x70fb90);
inline constexpr auto set_velocity_of_body = method<void(addr proxy, const Vec*)>(0x70fbc0);
inline constexpr auto ragdoll_bodies = method<addr(void* ragdoll)>(0x46b5c0); // hkArray
inline constexpr auto ragdoll_body_number = method<int(void* ragdoll, addr body)>(0x46b5d0);
inline constexpr auto ragdoll_bone_of = method<addr(void* ragdoll, addr body)>(0x46b550);
inline constexpr auto name_of_bone = plain<uint32_t(addr skeleton, addr bone)>(0x45b770);
inline constexpr auto play_collision_sound = method<void(addr slot, addr sound, uint32_t, uint32_t, uint32_t, int, int)>(0x607b90);
inline constexpr auto is_inside_world = plain<int(const void* place)>(0x41d7f0);
inline constexpr auto body_of_figure = plain<addr(addr model)>(0x457580);
inline constexpr auto ignores_ground = plain<int(addr body)>(0x41e530);
inline constexpr auto update_scene_figure = plain<void(addr model)>(0x40c7f0);
inline constexpr auto blend_animation = plain<void(addr model, uint32_t animation, float at, uint32_t, int, int)>(0x401a00);
inline constexpr auto start_of_animation = plain<void(addr model, float* to)>(0x4020c0);
inline constexpr auto forget_attacker = method<void(void* hero, AIEntity*)>(0x5cc660);
inline constexpr auto leave_update_list = method<void(addr list, AIEntity*)>(0x41dfb0);
inline constexpr auto show_ally_health = plain<void(float percent)>(0x6174a0);
inline constexpr auto show_boss_health = plain<void(float percent, float second)>(0x6173f0);
inline constexpr auto place_of_component = method<void(addr component, Matrix* to)>(0x51fdd0);
inline constexpr auto room_in_physics = plain<addr(const void* box, uint32_t filter, void* without, const void* collidable, int)>(0x4e2880);
inline constexpr auto ignore_body = method<void(addr proxy, addr collidable)>(0x4cd1d0);
inline constexpr auto leave_body = method<void(addr proxy, addr collidable)>(0x4cce50);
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
inline constexpr auto construct_enemy = method<void(AIEntity*, const char* name, const void* source)>(0x5293c0);
inline constexpr auto destruct_enemy = method<void(AIEntity*)>(0x526ef0);
inline constexpr auto pool_is_empty = method<int(addr pools, uint32_t which)>(0x4cf070);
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
inline constexpr auto enable_spawner = method<void(void*, int on)>(0x506c50);
inline constexpr auto mask_members = method<void(void* group, uint32_t key)>(0x537e50);
inline constexpr auto report_missing = plain<void(const char* text, int)>(0x505ed0);

// ---- definitions
inline addr& definitions() { return guest::ref<addr>(0x8cb2bc); }
inline constexpr auto lower_case = plain<void(char*)>(0x4075e0);
inline constexpr auto file_name = plain<const char*(const char* path)>(0x4dfa00); // behind the last slash
inline constexpr auto construct_attacks = method<void(void*)>(0x4f1980);
inline constexpr auto destruct_attacks = method<void(void*)>(0x4f19a0);
inline constexpr auto read_attacks = method<void(void*, const char* path)>(0x4f2c40);
inline constexpr auto construct_reactions = method<void(void*)>(0x4f30b0);
inline constexpr auto destruct_reactions = method<void(void*)>(0x4f3100);
inline constexpr auto read_reactions = method<void(void*, const char* path)>(0x4f3f10);
inline constexpr auto construct_blends = method<addr(addr memory, const char* path)>(0x4cabe0);
inline constexpr auto read_health_pool = plain<int(void* xml, uint32_t* pool)>(0x4d02e0);
inline constexpr auto read_damage_filter = plain<int(void* xml, void* filter)>(0x4cf8f0);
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
inline constexpr auto construct_ai_sounds = method<addr(addr, const char* name, const char* kind)>(0x50eb80);
inline void construct_sounds_base(addr sounds) { guest::ref<addr>(sounds) = 0x7b8dec; }
inline void finish_ai_sounds(addr sounds) { // its four virtual tables
    guest::ref<addr>(sounds) = 0x7baa58;
    guest::ref<addr>(sounds + 4) = 0x7baa6c;
    guest::ref<addr>(sounds + 0x30) = 0x7baa50;
    guest::ref<addr>(sounds + 0x48) = 0x7baa48;
}
inline constexpr auto construct_voices = method<addr(addr, const char* name, const char* kind)>(0x6036c0);
inline constexpr auto no_voices = method<bool(addr)>(0x6031c0);
inline constexpr auto construct_projectile_sounds = method<addr(addr, const char* name, const char* kind)>(0x50e7c0);
inline constexpr auto construct_weapon_sounds = method<addr(addr, int, int)>(0x50ea70);

// ---- behaviours
inline constexpr auto forget_behaviors = method<void(BehaviorLibrary*, uint32_t name)>(0x51f130);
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
inline constexpr auto find_object = plain<void*(uint32_t name, int)>(0x505cd0);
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
} // namespace original

namespace text {
inline constexpr OriginalText kNameNotActivated{0x7fa158}, kRun{0x7bd604}, kWalk{0x7bbd24}, kIdle{0x7bb5c4}, kCombatIdle{0x7bc074}, kReload{0x7bc684}, kReloadKneeling{0x7bc68c}, kImpactLight{0x7bbb64}, kDeathLight{0x7bbb54}, kDot{0x7fa6d0}, kNoBehaviorNamed{0x7bae64}, kNoBehaviorNumbered{0x7bae24}, kNoEntityWithHash{0x7bc838}, kAdvance{0x7bdf38},
    kKneelShoot{0x7bdff4}, kBurstFire{0x7bdfd8}, kTurnLeft{0x7bba30}, kTurnRight{0x7bba3c};
}
} // namespace xmn::world
