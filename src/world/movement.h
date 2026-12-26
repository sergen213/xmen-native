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
    uint32_t on_floor, at_wall, any, unknown_18, unknown_1c, unknown_20, has_normal, unknown_28[2];
    Vec normal;                                            // of the walls that never move, their mean
    uint32_t unknown_40[12];
    uint32_t floor_part;
    addr floor;                                            // shape
    uint32_t wall_part;
    addr wall;
};
static_assert(sizeof(Contacts) == 0x80 && offsetof(Contacts, floor_part) == 0x70);
struct Movement {
    Vec slide;                                             // velocity of the state FallNoControlRoot
    uint32_t unknown_010[12];
    float slide_time;                                      // 40: since the last contact
    uint32_t unknown_044[19];
    Vec push, line;                                        // 90; line: the only direction that FallSideControl allows
    uint32_t unknown_0b0, wall_tap;
    float gravity;                                         // b8: factor
    uint8_t faces_place, moves_to_place, unknown_0be[2];
    Vec wanted_place;                                      // c0
    uint32_t unknown_0d0[4], unknown_0e0[20], unknown_130[28];
    uint8_t flight[0xe0];                                  // 1a0: of Iceman
    Contacts contacts;                                     // 280
    uint32_t unknown_300[16];
    Move state, previous_state;                            // 340
    uint32_t unknown_348[2];
    Vec place, velocity;                                   // 350
    uint32_t unknown_370[4];
    Matrix axes;                                           // 380: to the right, down, ahead
    Vec last_place, last_velocity;                         // 3c0
    float turn_sideways, turn_down, unknown_3e8[2];        // 3e0: degrees a second
    Vec unknown_3f0;
    uint32_t unknown_400[4];
    float unknown_410[4];
    uint32_t unknown_420[5], unknown_434, unknown_438;
    float air_time, speed;                                 // 43c
    uint32_t unknown_444[3];
    uint8_t unknown_450[0x20];
    Vec top, bottom;                                       // 470: of a ladder
    uint32_t unknown_490[28];
    Vec wall_normal;                                       // 500
    uint32_t unknown_510[4];
    float state_time;                                      // 520
    uint32_t unknown_524[3], unknown_530, unknown_534[24];
    float unknown_594;
    uint32_t unknown_598;
    float turn_rate;                                       // 59c
    Vec impulse;                                           // 5a0

    static Movement* construct(Movement*, addr hero);
    static void face_entity(Movement*, void* entity, uint32_t level);
    static void face(Movement*, const Vec* direction);
    static x87 limit_speed(Movement*, float most);         // the speed; the square of it if it was slow enough
    static void set_axes(Movement*, const Matrix*);
    static void set_velocity(Movement*, const Vec*);
};
static_assert(offsetof(Movement, unknown_0e0) == 0xe0 && offsetof(Movement, flight) == 0x1a0 && offsetof(Movement, contacts) == 0x280 && offsetof(Movement, state) == 0x340);
static_assert(offsetof(Movement, axes) == 0x380 && offsetof(Movement, unknown_434) == 0x434 && offsetof(Movement, top) == 0x470 && offsetof(Movement, wall_normal) == 0x500);
static_assert(offsetof(Movement, state_time) == 0x520 && offsetof(Movement, unknown_594) == 0x594 && offsetof(Movement, impulse) == 0x5a0 && sizeof(Movement) == 0x5b0);
struct Stick { uint8_t unknown_00[0xf0]; float x, y; };    // commands of the player
struct MovingHero {
    addr table;
    uint8_t unknown_004[0xc0 - 4];
    uint32_t who, flags, unknown_0c8[2];                   // 0: Wolverine
    Ptr<Movement> movement;
    Ptr<Stick> commands;
    uint8_t unknown_0d8[0xd20 - 0xd8];
    Matrix stick_axes;                                     // what the directions of the stick mean
    template <class R, class... A> R call(uint32_t slot, A... args) { return port::virtual_call<R>(this, slot, args...); }
};
static_assert(offsetof(MovingHero, movement) == 0xd0 && offsetof(MovingHero, stick_axes) == 0xd20);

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

int start_air(MovingHero*);
void turn_in_air(MovingHero*, float dt);
void move_in_air(MovingHero*, float dt);
void move_along_line(MovingHero*, float dt);               // FallSideControl
void look_along_line(MovingHero*, float dt);
int start_slide(MovingHero*);
void slide(MovingHero*, float dt);
} // namespace xmn::world
