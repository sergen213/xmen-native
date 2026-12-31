#pragma once
// Iceman: flying, his ice trail, the shield and healing by themselves.
#include "heroes/hero_body.h"

namespace xmn::heroes {
struct IcemanMover : Mover {
    uint8_t unknown_3e0[0x440 - 0x3e0];
    float speed;                                   // 440
};
static_assert(offsetof(IcemanMover, speed) == 0x440);

struct Weight { uint32_t unknown_00; float value; };   // of an animation that is mixed into others

struct Iceman : Hero {
    // What he shows on the screen to aim with: a place and a direction, when it is there.
    struct Aim {
        uint32_t shown, unknown_04[3];
        Vector direction, place;
    };
    struct WeightPlace { uint32_t layer, order; Ptr<Weight> weight; float speed; };
    struct Flight { Ptr<uint8_t> picture; uint32_t sine[3], strength; };   // one of the two waves of water beside him
    enum Straightened : uint32_t { NoArm, LeftArm, RightArm };
    uint8_t unknown_d94[0x114c - 0xd94];
    uint8_t shield_flag, unknown_114d[3];          // 114c: bit 0
    uint8_t unknown_1150[0x1284 - 0x1150];
    Ptr<Commands> own_commands;                    // 1284: the same as in Hero
    Ptr<Director> body_scene;
    Ptr<uint8_t> frost[2];                         // 128c: pictures of ice on him
    Flight waves[2];                               // 1294
    Ptr<struct IceTrail> trail;                         // 12bc
    uint32_t trail_on;
    uint8_t unknown_12c4[0x1c];
    Matrix trail_frame;                            // 12e0: row 3 is where the trail ends
    uint32_t unknown_1320, shield;
    uint8_t unknown_1328[0xc];
    WeightPlace weight_places[6];                  // 1334
    float weights[6];                              // 1394: where they go to
    uint32_t straightened;                         // 13ac
    float arms[2];                                 // 13b0: how far each arm is stretched towards the aim
    struct FrozenPose { Ptr<uint32_t> animation; } frozen; // 13b8
    uint8_t frozen_pose[0x28];
    Ptr<uint8_t> pose_tracks;                      // 13e4
    uint32_t pose_track_count;
    uint8_t unknown_13ec[0x10];
    Ptr<uint8_t> pose_turns;                       // 13fc
    uint8_t unknown_1400[8];
    Ptr<uint8_t> pose_places;                      // 1408
    uint8_t unknown_140c[8];
    float since_hurt;                              // 1414: seconds
    uint32_t healing_shown;
    uint8_t unknown_141c[4];
    Vector last_velocity;                          // 1420
    Ptr<uint8_t> phantom_1430;
    uint8_t unknown_1434[0xc];
    Aim aims[4];                                   // 1440
    Ptr<Director> scene_1500;
    uint32_t kept_flight_speed;
    uint32_t touches, touched;                     // 1508: a wall; now, in the last step
    uint32_t touches_hard;                         // something that cannot give way
    uint8_t unknown_1514[0xc];
    Vector wall, velocity_at_wall;                     // 1520: its direction
    float speed_at_wall;                           // 1540: towards it
    uint32_t was_hit_by_type_2;
    uint8_t unknown_1548[0x60];
    float last_damage;                             // 15a8
    uint8_t unknown_15ac[4];
    Vector last_push;                              // 15b0
    float speed_clock, unscored;                   // 15c0: seconds
    float shown_speed;

    void make_commands();
    uint32_t receive_message(uint32_t message, const port::addr* arguments);
    void reset_weights();
    void start_finishing_scene();                  // round him while he drains those whom he finishes
    uint32_t read_aim(uint32_t which, Vector* place, Vector* direction);
    void play_flight();
    void hide_target_pictures();
    void end_effects();
    void show_effects(uint32_t on);
    void update_effects(float seconds);
    void create_effects();
    void feel_walls();
    void freeze_pose();
    void set_direction_weights(float across, float up, uint32_t at_once);
    void blend(float seconds);
    void stretch_arms(const Frame&);               // of blend()
    void respawn(const Vector*, const Matrix*, uint32_t reason);
    uint32_t take_damage(Damage*, float* taken);
    void update(float seconds);
    void award(Entity* victim, float damage, uint32_t with_rank);
    void continue_trail(float seconds);
    void set_shield(uint32_t on);
    void plough(float seconds);
    void find_walls(float seconds);
    void throw_hail(float seconds);
    auto& ploughed() { return guest::ref<PhysicsArray<Ptr<Entity>>>(guest::to_guest(this) + 0x1328); } // in the last step
    x87 beam_factor(), stability();
    void score_speed(float seconds);
    x87 healing_rate();
    void heal(float seconds);
};
static_assert(offsetof(Iceman, own_commands) == 0x1284 && offsetof(Iceman, trail) == 0x12bc && offsetof(Iceman, trail_frame) == 0x12e0 && offsetof(Iceman, weight_places) == 0x1334 && offsetof(Iceman, pose_tracks) == 0x13e4 && offsetof(Iceman, since_hurt) == 0x1414 && offsetof(Iceman, weights) == 0x1394);
static_assert(offsetof(Iceman, aims) == 0x1440 && offsetof(Iceman, scene_1500) == 0x1500 && offsetof(Iceman, was_hit_by_type_2) == 0x1544 && offsetof(Iceman, wall) == 0x1520 && offsetof(Iceman, last_damage) == 0x15a8 && offsetof(Iceman, speed_clock) == 0x15c0);

x87 signed_power(float base, float exponent);      // with the sign of the base
void end_finishing_scene(Iceman*);
} // namespace xmn::heroes
