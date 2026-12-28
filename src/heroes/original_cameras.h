#pragma once
// Functions and data of the original that only the cameras use.
#include "heroes/camera.h"
#include "heroes/original.h"

namespace xmn::heroes::original {
struct FieldTuning { uint8_t unknown_00[8]; float value; };
struct CameraPreset { Ptr<const FieldTuning> numbers[11]; };
inline constexpr addr kCameraPresets = 0x8d641c, kPresetsUnset = 0x82e1fc, kPresetsOfProgram = 0x82e070;
inline constexpr uint32_t kPresetBytes = 0x18c;    // nine of them, behind the first
inline const CameraPreset& preset() { return guest::ptr<const CameraPreset>(kCameraPresets)[guest::ref<uint32_t>(0x8d6eb8)]; }

inline constexpr addr kGameCameraTable = 0x7c7004, kCameraEntityTable = 0x7ab5bc, kFollowCameraTable = 0x7c7384, kNoBehaviourTable = 0x7abff4;
inline constexpr addr kFlightCameraTable = 0x7c89d0, kTurnCameraTable = 0x7c8a48, kFlyCameraTable = 0x7c8ad8, kModifierTable = 0x7c8ca8, kShakeTable = 0x7c8cc8, kSlidingCameraTable = 0x7c8ce8;
inline constexpr addr kEndedRayHitsTable = 0x7bba20, kCameraText = 0x7c6fd8;
inline constexpr float kSphereOfFlight = 0.150000006f;
inline constexpr addr kHeroHeights = 0x8d6378;     // Camera.Char Offset
inline float height_of(Hero* h) { return guest::ref<float>(kHeroHeights + uint32_t(index_of_hero(h)) * 0x18); }

inline constexpr Global<uint32_t> front_end{0x8bdd3c}, film_ends{0x8c17f4};
inline constexpr Global<float> far_clip{0x8d632c};
inline constexpr Tuning<float> fade_in_delay{0x8d626c}, fade_out_time{0x8d6284}, fade_in_time{0x8d629c}, character_delay{0x8d62cc}, character_out_time{0x8d62e4}, character_in_time{0x8d62fc};
inline constexpr Tuning<uint8_t> least_alpha{0x8d62b4}, character_least_alpha{0x8d6314}, invert_x{0x8d6344}, invert_y{0x8d6350}, damping{0x8d63cc};
inline constexpr Tuning<float> sensitivity{0x8d635c}, middle_smoothing{0x8d6ed0}, teleport_turn_rate{0x8d6ef4}, teleport_damping{0x8d6f18}, follow_radius{0x8d6f30}, follow_tilt{0x8d6f48}, most_up{0x8d6f60}, most_down{0x8d6f78};
inline constexpr Tuning<uint8_t> smooths_middle{0x8d6ee8}, has_dead_zone{0x8d6f0c}, only_nearest_wall{0x82e228};
inline constexpr Tuning<float> tilt_rate{0x8d6f90}, tilt_back_rate{0x8d6fa8}, radius_back_rate{0x8d6fc0}, sphere_radius{0x8d6fe4}, least_wall_distance{0x8d7014};
inline constexpr Tuning<float> flight_smoothing{0x8d702c}, flight_angle{0x8d7044}, flight_height{0x8d705c}, turn_x{0x8d7074}, turn_y{0x8d708c}, turn_z{0x8d70a4};
inline constexpr Tuning<float> slow_y{0x8d70d4}, slow_z{0x8d70ec}, fast_y{0x8d711c}, fast_z{0x8d7134};

inline constexpr auto update_dead_zone = method<void(DeadZone*, float seconds, GameCamera*)>(0x5c3410);
inline constexpr auto start_depth_of_field = method<void(GameCamera*)>(0x5c16b0);
inline constexpr auto can_fade = plain<uint32_t(addr object)>(0x4dc6e0);   // a flag of its definition
inline constexpr auto fades_not_in_hero_view = plain<uint32_t()>(0x4cb4c0), keeps_angle = plain<uint32_t()>(0x4cb460);
inline constexpr auto set_alpha = plain<void(addr object, addr alphas, uint32_t alpha, uint32_t which)>(0x411f70);
inline constexpr auto make_camera_object = plain<uint32_t(uint32_t)>(0x432e70);
inline constexpr auto free_camera_object = plain<void(uint32_t)>(0x432ed0);
inline constexpr auto scene_object_of = method<uint32_t(void*)>(0x4127a0);
inline constexpr auto restart_poses = plain<void(uint32_t)>(0x4178a0), delete_poses = plain<void(uint32_t)>(0x417a20);
inline constexpr auto enter_game_state = plain<void(uint32_t)>(0x4d13e0);
inline constexpr auto set_camera_of_screens = plain<void(uint32_t)>(0x424730);
inline constexpr auto draw_screen = plain<void(uint32_t name, uint32_t)>(0x424740);
inline constexpr auto set_angle = plain<void(uint32_t object, int32_t angle)>(0x40e870);
inline constexpr auto set_background_color = plain<void(uint32_t camera, const uint32_t*)>(0x40f560), set_fog_color = plain<void(uint32_t camera, const uint32_t*)>(0x40f580);
inline constexpr auto set_far = plain<float(uint32_t camera, float)>(0x40edb0), set_fog_near = plain<float(uint32_t camera, float)>(0x40f5a0), set_fog_far = plain<float(uint32_t camera, float)>(0x40f5c0);
inline constexpr auto set_level_flag = plain<void(uint32_t camera, uint32_t)>(0x40f5e0);
inline constexpr auto keep_fog = plain<void(uint32_t camera)>(0x40f810);
// Three settings of the level whose meaning is unknown.
inline constexpr auto level_mode = plain<uint32_t(uint32_t camera)>(0x476c40);
inline constexpr auto set_level_color = plain<void(uint32_t camera, const uint32_t*)>(0x476c20);
inline constexpr auto set_level_mode = plain<void(uint32_t camera, uint32_t)>(0x476c30);
inline constexpr auto set_level_number = plain<void(float)>(0x42f440);
inline constexpr auto sample_track = plain<uint32_t(float* to, uint32_t track, uint32_t channel, float time)>(0x414ae0);
inline constexpr auto closest_on_segment = plain<void(Vector* to, const Vector* from, const Vector* until, const Vector* place)>(0x44ca90);
inline constexpr auto read_place_of = method<uint32_t(void*, Vector* to)>(0x45e380);

// Paths
inline constexpr auto settings_of_path = plain<addr(void* path)>(0x438f60);
inline constexpr auto flags_of_path = plain<uint32_t(void* path)>(0x438f40);
inline constexpr auto length_of_path = plain<x87(void* path)>(0x438f50);
inline constexpr auto settings_of_point = plain<addr(void* path, uint32_t point)>(0x438f70);
inline constexpr auto find_on_path = plain<void(void* path, float at, uint32_t* point, float* part)>(0x439600);
inline constexpr auto nearest_on_path = plain<x87(void* path, const Vector* place)>(0x4391a0);
inline constexpr auto place_on_path = plain<const Vector*(void* path, float at)>(0x4391c0);
inline constexpr auto direction_of_path = plain<const Vector*(void* path, float at)>(0x439390);
inline constexpr auto set_path_precision = plain<void(uint32_t)>(0x44cdd0);
inline constexpr auto reset_path_precision = plain<void()>(0x44cde0);
inline constexpr Tuning<float> path_smoothing{0x82e35c}, least_double_distance{0x8d71ec}, double_extra_angle{0x8d7204};
inline constexpr Tuning<uint8_t> keeps_path_distance{0x8d71e0};
struct SteepestLook { uint16_t angle, unknown_02; uint32_t known; };
inline constexpr Global<SteepestLook> steepest_look{0x8d722c};
inline constexpr Global<uint32_t> path_listener{0x8d718c};
inline constexpr Tuning<uint32_t> dead_zone_of_paths{0x8d7198};
inline constexpr addr kPathCameraTable = 0x7c8d40, kPathFile = 0x7c8d04, kPathListener = 0x594ff0;
inline constexpr Tuning<float> look_up_scale{0x82e360}, look_smoothing{0x82e364}, look_aside_scale{0x82e368};
// Teleporting, Wolverine
inline constexpr addr kBesideCameraTable = 0x7c8f5c, kTeleportCameraTable = 0x7c8f78, kSmoothings = 0x7c8fe8;
inline constexpr Tuning<float> swing_delay{0x8d72e4}, swing_speed{0x8d72fc}, wolverine_sphere{0x8d738c}, longest_spring_step{0x82e3bc};
} // namespace xmn::heroes::original
