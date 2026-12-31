#pragma once
// What Iceman does: flying with all its actions, falling after a hit, and whom he aims at.
#include "heroes/hero_fade.h"
#include "heroes/nav_marker.h"
#include "heroes/commands.h"
#include "heroes/ice_beam.h"
#include "heroes/iceman.h"
#include "heroes/targets.h"

namespace xmn::heroes {
struct CameraBehaviour;
// The numbers of the flight, in the mover from +1a0 on.
struct Flying {
    uint8_t unknown_000[0x10];
    float wanted_speed;                            // 10
    uint8_t unknown_014[0x50];
    uint32_t part_of_speed;
    float up;                                      // 68: how far the stick is, -1 to 1
    uint32_t shown_pitch;
    float across;                                  // 70
    uint8_t unknown_74[8];
    float added_speed;                             // 7c
    uint32_t brakes;                               // 80
    uint8_t unknown_84[0x10];
    uint32_t yaw_rate;
    uint8_t unknown_98[0x10];
    uint32_t measured_yaw;
    uint8_t unknown_ac[4];
    float pitch;                                   // b0: degrees
};
static_assert(offsetof(Flying, up) == 0x68 && offsetof(Flying, added_speed) == 0x7c && offsetof(Flying, measured_yaw) == 0xa8 && offsetof(Flying, pitch) == 0xb0);

struct IcemanCommands : Commands {
    enum Command : uint8_t { Falling = 0, Flies = 4, Tumbles = 7 };
    enum FallingAction : uint8_t { Crashes = 0, IsHit = 1, FromFlight = 4 };
    enum FlyingAction : uint8_t { Normal, TurnsAround, Beam, Hail, Blocks, Stumbles, FinishesVictim, Stalls };
    enum Buttons : uint32_t { FireBeam = 0x12, ThrowHail = 0x14, Block = 0x17, Recover = 0x18, NextTarget = 0x19, Lock = 0x1a, Accelerate = 0x1b, TurnAround = 0x1c, LookBehind = 0x21 };
    uint8_t unknown_748[4];
    Ptr<Iceman> hero;                              // 74c
    uint32_t started, task;                        // 750: task: after_step() runs behind everything else
    uint8_t unknown_758[8];
    Matrix glide;                                  // 760: where a turn that a trigger has started ends
    Matrix half_turn, axes_before, axes_before_inverse, turned; // 7a0
    Quaternion turn;                               // 8a0
    Ptr<CameraBehaviour> turn_camera, back_camera, hit_camera; // 8b0
    float hit_camera_left;                         // 8bc: seconds
    // Pressed, and not used yet. In the order of the buttons above it: block, hail, beam, turn, another target, lock.
    uint32_t wants_block, wants_hail, wants_beam, wants_turn, wants_next_target, locks; // 8c0
    uint8_t unknown_8d8[8];
    Matrix aim;                                    // 8e0: in his own directions
    float yaw, pitch;                              // 920: the same in degrees
    ScreenPicture target_picture;                  // 928
    uint8_t unknown_934[0xc];
    NavMarker marker;                              // 940
    IcemanList targets;                            // 980
    uint32_t waits_for_next;                       // a00
    float since_next;
    uint32_t locked;                               // a08
    ScreenPicture reticle_picture;
    float reticle_yaw, reticle_pitch;              // a18
    IceBeam beam;                                  // a20
    uint8_t unknown_a94[0xc];
    Vector velocity_before;
    PhysicsArray<uint32_t> victims;                // ab0: names of those whom he can finish
    uint32_t recovers, told_by_message;                // abc
    uint32_t slow_steps;                           // ac4
    float recovery_speed;                          // ac8
    float stall_time, since_block;                 // acc

    IcemanCommands* construct_for(Player*, Iceman*);
    void destroy_iceman();
    IcemanCommands* delete_iceman(uint8_t frees);
    void start(), stop();
    void update_all(float seconds);
    void show_aim();                               // the task
    uint32_t receive(uint32_t message, uint32_t argument);
    void vibrate(float left, float right, uint32_t milliseconds);

    uint32_t fall(float seconds), fly(float seconds), die(float seconds);
    uint32_t die_in_flight(float seconds), die_at_once(float), finish_victim(float seconds);
    void begin_dying(uint32_t level, const Doing*);
    void drain_victims(float amount);
    uint32_t fly_normally(float), turn_around(float), shoot_beam(float), throw_hail(float), stumble(float), block(float), stall(float), crash(float);
    void begin_flying(uint32_t level, const Doing*), end_flying(uint32_t level, const Doing*);

    void read_wants();
    void glide_to(const Matrix*);
    void forget_cameras();
    void leave_hit_camera(uint32_t level, const Doing* next);
    uint32_t hold_still_step(float seconds);       // one part in which the mover does nothing
    x87 health_of_victims();                       // of those whom he can finish, as far as they still have any
    void end_turn_camera(float smoothing), begin_hit_camera(), end_hit_camera(), update_hit_camera(float seconds);
    void remove_camera(Ptr<CameraBehaviour>*);
    void quicken_recovery(float seconds);
    uint32_t is_near_wall();
    void update_targets(float seconds);
    void show_target(Targetable*);
    void reset_aim();
    void aim_along(const Vector* direction);       // in his own directions
    void aim_in_direction(const Vector*), aim_at_place(const Vector*); // of the world
    void aim_in_world(Matrix* to);
    void read_velocity_of(void* entity, Vector* to);
    void update_reticle(float seconds);

    Flying& flying() { return guest::ref<Flying>(guest::to_guest(hero->mover.get()) + 0x1a0); }
    IcemanMover& body() { return static_cast<IcemanMover&>(*hero->mover); }
private:
    using Names = uint32_t[6];
    uint32_t next_phase() { change(2, phase + 1u); return 0; }
    uint32_t action_ends(uint32_t result) { change(1, 0); return result; }
    void play_on_all(const Names&, float blend, uint32_t mode);
    void play_on(uint32_t place, uint32_t animation, float blend, uint32_t mode);
    void play_whole(uint32_t animation, float blend);
    uint32_t play_with_way(uint32_t animation);
    bool begins_block();
    void cry(uint32_t voice, uint32_t severity);             // of the damage: 0 light to 2 heavy, -1: none
    void show_waves(), slow_down_at_wall();
    void set_wave(uint32_t which, float strength);
};
static_assert(offsetof(IcemanCommands, hero) == 0x74c && offsetof(IcemanCommands, turn) == 0x8a0 && offsetof(IcemanCommands, wants_block) == 0x8c0 && offsetof(IcemanCommands, aim) == 0x8e0);
static_assert(offsetof(IcemanCommands, targets) == 0x980 && offsetof(IcemanCommands, waits_for_next) == 0xa00 && offsetof(IcemanCommands, reticle_yaw) == 0xa18 && offsetof(IcemanCommands, beam) == 0xa20 && offsetof(IcemanCommands, victims) == 0xab0);
static_assert(offsetof(IcemanCommands, stall_time) == 0xacc);

void compose(Matrix* to, const Matrix& a, const Matrix& b); // first a, then b; leaves the fourth column of `to`
void angles_of(Vector* direction, float* yaw, float* pitch); // degrees; levels the direction
uint32_t run_show_aim(IcemanCommands*);
uint32_t damage_cry_line(uint32_t severity);             // the name of the line that he cries
void play_one_of_two(port::addr group, port::addr sound, uint32_t second, const Vector* place, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
} // namespace xmn::heroes
