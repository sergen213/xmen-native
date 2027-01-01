#pragma once
// How the heroes move: a table of states (walking, falling, sliding, ...) with functions for each part of a step.
#include "world/geometry.h"
#include "world/physics_original.h"

namespace xmn::world {
enum class Move : uint32_t {                               // the names are those of the table
    Walk, WalkRootAnim, Stand, StandNoControl, Jump, Fall, FallNoControl, FallNoControlRoot, FallSideControl, Grind, ZipLineZip, ZipLineHang, PoleWalk, Ladder, Rope,
    VerticalPole, JumpAfterGrind, JumpAfterRun, Strafe, Dive, WallRun, WallSlide, GhostDebug, Teleport, Pounce, WallJump, WallJumpHang, WallJumpLand, ZeroGee, Throwback,
    Melee, None
};
struct Contacts {                                          // what the capsule of a hero touches in this step
    uint32_t unknown_00[2];
    addr entity;                                           // the first one
    uint32_t on_floor, at_wall, any, touches_18, touches_1c, touches_20, has_normal, unknown_28[2];
    Vec normal;                                            // of the walls that never move, their mean
    uint32_t ground;                                       // 40: 2: a slope; its normal
    uint32_t unknown_44[3];
    Vec ground_normal;                                     // 50
    uint32_t unknown_60[4];
    uint32_t floor_part;
    addr floor;                                            // shape
    uint32_t wall_part;
    addr wall;
};
static_assert(sizeof(Contacts) == 0x80 && offsetof(Contacts, floor_part) == 0x70);
struct Rail {                                              // ladder, rope, pole, line to slide on
    uint32_t number;                                       // of its line in the mesh
    uint16_t is_60, is_61, is_62, is_63, is_64;            // which of its flags has made it the nearest one
    uint16_t kind;                                         // 0 if it was a flag
    addr object, mesh;
    uint32_t padding_18[2];
    Vec first, second, direction, normal, place;           // place: the nearest one to him
};
static_assert(sizeof(Rail) == 0x70);
struct WallPart {                                          // a triangle where one can hold on
    uint32_t number, kind;
    addr object;
    uint32_t padding_0c;
    Vec corners[3], normal, place;
};
static_assert(sizeof(WallPart) == 0x60);
struct Teleport { Vec direction, from, to; original::Plane end; float speed; uint32_t flags, unknown_48[2]; };
static_assert(sizeof(Teleport) == 0x50);
struct Flight {
    Vec place;
    float speed;                                           // 10
    uint32_t unknown_14[3];
    Matrix last_axes;                                      // 20
    float least_speed;                                     // 60
    float part_of_speed, part_of_animation;                // 64: 0 to 1
    float shown_pitch, shown_yaw;                          // 6c: for the animation, -1 to 1
    float acceleration, bonus, bonus_left;                 // 74
    uint32_t boosts, may_boost;                            // 80
    float pitch, yaw;                                      // 88: the stick, smoothed
    float pitch_rate, yaw_rate;                            // 90: degrees a second
    float pitch_attack, pitch_decay, yaw_attack, yaw_decay; // 98
    float measured_yaw, measured_pitch, angle;             // a8: of the last step
    float part_of_yaw, part_of_pitch;                      // b4
    float free_time;                                       // bc: seconds until he turns away from what is in his way again
    float stall_time;                                      // c0
    uint32_t unknown_c4[7];
};
static_assert(sizeof(Flight) == 0xe0 && offsetof(Flight, pitch) == 0x88 && offsetof(Flight, stall_time) == 0xc0);
struct Pounce {                                            // of Wolverine: onto an enemy
    addr quarry;                                           // 0: he jumps ahead
    uint32_t quarry_is_gone;
    float distance;                                        // when the jump began
    uint32_t unknown_0c;
    Vec last_way;                                          // the velocity of the step before
    uint8_t has_passed, unknown_21[15];                    // 20: flew past the quarry
};
static_assert(sizeof(Pounce) == 0x30);
struct Movement {
    Vec slide;                                             // the fall that adds up while nothing holds him
    enum Gait : uint32_t { Walks, Jogs, Runs, Stops };
    uint32_t gait, landed, unknown_018[2];                 // 10
    Vec cleared_020, wish;                                 // wish: where the player wants to go
    float slide_time;                                      // 40: since the last contact
    uint32_t cleared_044, unknown_048[7], starts_at_999, unknown_068[6], cleared_080, cleared_084, unknown_088[2];
    Vec push, line;                                        // 90; line: the only direction that FallSideControl allows
    uint32_t cleared_0b0, wall_tap;
    float gravity;                                         // b8: factor
    uint8_t faces_place, moves_to_place, unknown_0be[2];
    Vec wanted_place;                                      // c0
    uint32_t unknown_0d0[4];
    Teleport teleport;                                     // e0
    Pounce pounce;                                         // 130
    Vec throwback;                                       // of Throwback
    uint32_t unknown_170[12];
    Flight flight;                                         // 1a0: of Iceman
    Contacts contacts;                                     // 280
    uint32_t unknown_300[16];
    Move state, previous_state;                            // 340
    uint32_t unknown_348[2];
    Vec place, velocity;                                   // 350
    uint32_t unknown_370[4];
    Matrix axes;                                           // 380: to the right, down, ahead
    Vec last_place, last_velocity;                         // 3c0
    float turn_sideways, turn_down, cleared_3e8[2];        // 3e0: degrees a second
    Vec ground_normal;
    uint32_t unknown_400[4];
    float ones_410[4];
    uint32_t unknown_420[5], cleared_434, cleared_438;
    float air_time, speed;                                 // 43c
    uint8_t walks, unknown_445[11];
    Rail rail;                                             // 450
    uint32_t held_wall[16];
    Vec wall_normal;                                       // 500
    uint32_t unknown_510[4];
    float state_time;                                      // 520
    uint32_t unknown_524[3], cleared_530, unknown_534[24];
    float starts_at_0_4;
    uint32_t cleared_598;
    float turn_rate;                                       // 59c
    Vec impulse;                                           // 5a0

    static Movement* construct(Movement*, addr hero);
    static void face_entity(Movement*, void* entity, uint32_t level);
    static void face(Movement*, const Vec* direction);
    static x87 limit_speed(Movement*, float most);         // the speed; the square of it if it was slow enough
    static void set_axes(Movement*, const Matrix*);
    static void place_at(Movement*, const Vec* place, const Matrix* axes); // both may be 0; he stands still
    static void set_velocity(Movement*, const Vec*);
};
static_assert(offsetof(Movement, teleport) == 0xe0 && offsetof(Movement, push) == 0x90 && offsetof(Movement, flight) == 0x1a0 && offsetof(Movement, contacts) == 0x280 && offsetof(Movement, state) == 0x340);
static_assert(offsetof(Movement, axes) == 0x380 && offsetof(Movement, cleared_434) == 0x434 && offsetof(Movement, rail) == 0x450 && offsetof(Movement, wall_normal) == 0x500);
static_assert(offsetof(Movement, state_time) == 0x520 && offsetof(Movement, starts_at_0_4) == 0x594 && offsetof(Movement, impulse) == 0x5a0 && sizeof(Movement) == 0x5b0);
struct Stick { uint8_t unknown_00[8], pad, command, action, unknown_0b[0xf0 - 11]; float x, y; }; // commands of the player
struct RootMotion;
struct MovingHero {
    addr table;
    uint8_t unknown_004[0xc0 - 4];
    uint32_t who, flags, unknown_0c8[2];                   // 0: Wolverine
    Ptr<Movement> movement;
    Ptr<Stick> commands;
    uint8_t unknown_0d8[0x4dc - 0xd8];
    struct Blows { uint32_t unknown_00[4], running; };
    Ptr<Blows> blows;                                      // 4dc
    uint8_t unknown_4e0[0xcd0 - 0x4e0];
    Ptr<RootMotion> root_motion;                           // cd0: of the animation
    uint8_t unknown_cd4[0xd20 - 0xcd4];
    Matrix stick_axes;                                     // what the directions of the stick mean
    uint32_t unknown_d60[4];
    addr phantom;                                          // d70
    uint32_t untouchable;
    uint8_t unknown_d78[0xf34 - 0xd78], fury, unknown_f35[0x1508 - 0xf35];
    uint32_t has_hit, unknown_150c[5];                     // 1508: of Iceman: something in his way, and its normal
    Vec hit_normal;
    template <class R, class... A> R call(uint32_t slot, A... args) { return port::virtual_call<R>(this, slot, args...); }
};
static_assert(offsetof(MovingHero, movement) == 0xd0 && offsetof(MovingHero, blows) == 0x4dc && offsetof(MovingHero, root_motion) == 0xcd0);
static_assert(offsetof(MovingHero, stick_axes) == 0xd20 && offsetof(MovingHero, phantom) == 0xd70 && offsetof(MovingHero, fury) == 0xf34 && offsetof(MovingHero, hit_normal) == 0x1520);

void set_move(MovingHero*, Move);
void end_move(MovingHero*);
void step_move(MovingHero*, float dt);
void measure_velocity(MovingHero*, float dt);
void show_move(MovingHero*, float dt, uint32_t smooth);    // the figure follows the capsule
void clear_contacts(MovingHero*);
void collect_contacts(MovingHero*, addr proxy);
int ground_kind(const original::PlaneOfProxy*);            // 0: floor, 1: wall, 2: nothing that holds him
void square_axes(Vec* right, Vec* up, Vec* forward);       // right and up anew, from up and forward
void copy_stick_axes(MovingHero*, Matrix* to);
void set_flag_8(MovingHero*, uint32_t on);

// ---- moves_ground.cpp
int start_walk(MovingHero*);
void end_walk(MovingHero*);
void walk(MovingHero*, float dt);
void follow_ground(MovingHero*);                           // stands upright on it
void stop_with_blend(MovingHero*);
void start_jump(MovingHero*);
int may_step(MovingHero*, float distance);
void clear_push_of(MovingHero*);
int stands_on_floor(MovingHero*);
int clear_throwback(MovingHero*);
void move_in_fight(MovingHero*, float dt);
void turn_without_gravity(MovingHero*, float dt);
void face_direction(MovingHero*, const Vec*);

// ---- moves_rail.cpp
void nearest_on_rail(const Vec* place, Rail*);
int is_past_end(const Rail*, const Vec* place);
int hold_ladder(MovingHero*);
int start_climb(MovingHero*);
void end_climb(MovingHero*);
void climb(MovingHero*, float dt);
void climb_on(MovingHero*, float dt);
void play_climb_still(MovingHero*);
void play_climb_down(MovingHero*);
int hold_rail(MovingHero*);
// ---- moves_leaps.cpp: running on a wall and Wolverine's pounce
int start_wall_run(MovingHero*);                           // always 1
void run_on_wall(MovingHero*, float dt);                   // also of a slide
int start_pounce(MovingHero*);                             // always 1
void face_quarry(MovingHero*);
void fly_at_quarry(MovingHero*, float dt);
int start_rail(MovingHero*);
void end_rail(MovingHero*);
void go_on_rail(MovingHero*, float dt);
void pole_velocity(MovingHero*, float dt, Vec* to, Rail*);
void move_on_pole(MovingHero*, float dt);
void turn_on_pole(MovingHero*, float dt);

// ---- moves_flight.cpp
int start_flight(MovingHero*);
void end_flight(MovingHero*, uint32_t next);
void control_flight(MovingHero*, float dt);
void fly(MovingHero*, float dt);
int start_stall(MovingHero*);
void control_stall(MovingHero*, float dt);
void fly_in_stall(MovingHero*, float dt);
void fall_in_stall(MovingHero*, float dt);
x87 curve(float low, float middle, float high, float at);
void choose_rates(MovingHero*, float dt);
void turn_away(MovingHero*, float dt);
void avoid_walls(MovingHero*, float dt);
void limit_pitch(MovingHero*, float dt);
void steer(MovingHero*, float dt);
void measure_turns(MovingHero*, float dt);
void stretch_stick(float* x, float* y);                    // from a circle to a square

// ---- moves_teleport.cpp
int start_teleport(MovingHero*);
void end_teleport(MovingHero*, uint32_t next);
void go_by_teleport(MovingHero*, float dt);
int is_teleporting(MovingHero*);
int aim_teleport(MovingHero*, const Vec* direction, float distance); // 0: too near
int teleport_quickly(MovingHero*, const Vec* direction, float distance, uint32_t aims);
int has_teleported(Movement*);

// ---- in the air
int start_air(MovingHero*);
void turn_axes_about(Matrix*, const Vec* axis, float degrees);
void turn_in_air(MovingHero*, float dt);
void move_in_air(MovingHero*, float dt);
void move_along_line(MovingHero*, float dt);               // FallSideControl
void look_along_line(MovingHero*, float dt);
int start_slide(MovingHero*);
void slide(MovingHero*, float dt);
} // namespace xmn::world
