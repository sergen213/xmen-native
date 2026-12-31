#pragma once
// What a hero does: the controls of the player become a command (walking, attacking, ...), an action within it, and so on. Each hero has an
// interpreter of his own; this is what they share.
#include "heroes/objects.h"

namespace xmn::heroes {
struct GameCamera;
struct Hero;
struct Mover;
struct Player {
    uint32_t unknown_00;
    uint8_t pad, unknown_05[0xcf];                 // number of the controller
    Ptr<Hero> hero;                                // d4
    Ptr<GameCamera> view;                          // d8
};
static_assert(offsetof(Player, view) == 0xd8);
static_assert(offsetof(Player, hero) == 0xd4);

struct Commands {
    static constexpr uint32_t kLevels = 6, kButtons = 37, kDirections = 8;
    enum Command : uint8_t { Moving = 0, Dying = 9 };
    enum Action : uint8_t { InAir = 10 };          // of Moving
    enum Flag : uint32_t { KeepsDirection = 1, NewDirection = 2, KeepsStickMeaning = 0x10, ForgetsDirections = 0x20, ForgetsButtons = 0x40 };
    static constexpr uint8_t kDying = Dying;
    // From the whole to the part. Every number means something else for each number before it.
    struct Doing { uint8_t at[kLevels]; };
    struct Button { uint32_t mask, number; };      // mask of the controller; 0: none
    uint32_t table;
    Ptr<Player> player;
    uint8_t pad;
    uint8_t current;                               // the command that is running; 0: standing and walking
    uint8_t action;                                // what he does within the command
    uint8_t phase;                                 // part of the action
    uint8_t parts[3];
    Doing before;                                  // 0f
    uint8_t unknown_15[3];
    float since[kLevels];                          // 18: seconds with this number of each level
    uint32_t notes[kLevels][8];                    // 30: of the running numbers; cleared when they change
    float move_stick[2], look_stick[2];            // f0: across, ahead
    uint32_t held[2];                              // 100: bits of the buttons
    float held_since[kButtons][kDirections];       // 108: how long each button is as it is, how long it was as before, and so on
    uint32_t direction;                            // 5a8: of the stick; 0: none, 1 to 8: ahead, then in eighths
    uint32_t directions[kDirections];              // the last ones, new ones first
    float since_direction[kDirections], since_new_direction[kDirections]; // 5cc
    float still_since;                             // 60c: seconds since the stick has gone back to the middle
    uint8_t direction_count, unknown_611[3];
    uint32_t flags;                                // 614
    int16_t camera_angle, unknown_61a;
    Button buttons[kButtons];                      // 61c
    uint32_t set_only_744;

    Doing& doing() { return guest::ref<Doing>(guest::to_guest(&current)); }
    Mover& mover();
    // The slots 0 to 9 are the steps of the commands. They return 0 when the command has changed and the new one has to run, too.
    void each_step(float seconds) { port::virtual_call<void>(this, 12, seconds); }
    void after_step(float seconds) { port::virtual_call<void>(this, 13, seconds); }
    void cancel() { port::virtual_call<void>(this, 43); }
    // Another number for `level`; the levels above stay, and all numbers after `first` belong to the levels below.
    void change(uint32_t level, uint32_t first, uint32_t second = 0, uint32_t third = 0) { port::virtual_call<void>(this, 45, level, first, second, third, 0u, 0u, 0u); }
    void reset() { change(0, Moving); }

    Commands* construct(Player*);
    Commands* destroy(uint8_t frees);
    void update(float seconds);
    void change_from(uint32_t level, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t f);
    void set(uint32_t level, const Doing* next);
    void advance(uint32_t level);
    void leave(uint32_t level, const Doing* next);
    void enter(uint32_t level, const Doing* now);
    uint32_t is_dying();
    uint32_t mask_of(uint32_t button) { return buttons[button].mask; }
    x87 seconds_as(uint32_t button, uint32_t before) { return held_since[button][before]; }
    uint32_t is_held(uint32_t button);
    uint32_t jump_camera_on_press();               // the button that sets the camera behind him again; 1
    void read_sticks();
    void read_held();
    void update_held(float seconds);
    void update_directions(float seconds);
};
static_assert(offsetof(Commands, notes) == 0x30 && offsetof(Commands, held) == 0x100 && offsetof(Commands, held_since) == 0x108);
static_assert(offsetof(Commands, direction) == 0x5a8 && offsetof(Commands, flags) == 0x614 && offsetof(Commands, buttons) == 0x61c && sizeof(Commands) == 0x748);
uint32_t direction_of(float across, float ahead);
void vector_of_direction(Vector* to, uint32_t direction);
} // namespace xmn::heroes
