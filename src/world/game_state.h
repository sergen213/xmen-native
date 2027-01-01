#pragma once
// What the game does at the moment (it plays, waits, shows a menu or a cut scene), its time, and the list of missions with their progress.
#include "world/pads.h"

namespace xmn::world {
struct GameState { uint32_t number; addr begin, end, step, unknown_10; };
struct Game { uint32_t flags, skips_movies; Ptr<GameState> state; addr level; };
enum class State : uint32_t { Unknown0, Plays, TextStops = 3, CutScene, Menu, Won = 7 }; // INFERENCE: names

void enter_state(uint32_t);
int step_game(float dt);
addr camera_that_follows();
void set_speeds(float to);                                 // of particles, effects and materials
// ---- the states
int begin_pause();                                         // state 7
void end_pause();
int step_pause(float dt);
void forget_slow_motion();
void look_for_menu(float dt);
int step_play(float dt);
int begin_halt();                                          // a text stops the game until the player presses a button
void end_halt();
int step_halt(float dt);
int show_halted_text(uint32_t, uint32_t name);             // function for scripts
// ---- time
x87 time_step();                                           // of this step, in slow motion too
x87 time_played();
void add_time_played(float dt);
void set_time_speed(float);
x87 time_speed();
void set_time_factor(float);
int step_time(float dt);
// ---- the controller that a menu obeys, else all four together
void set_menu_pad(PadInput*);
PadInput* menu_pad();
void tell_controller_is_missing(uint32_t shows);        // on the pause menu; 0: takes the warning away
x87 button_strength(uint32_t button);
uint32_t menu_buttons_held();
uint32_t menu_buttons_changed();
uint32_t menu_buttons_released();

// ---- missions
struct MissionInfo { uint32_t level, unknown_04[3]; Ptr<const char> texts[4]; uint32_t hero; }; // texts: two, and two for the second time
static_assert(sizeof(MissionInfo) == 0x24);
struct MissionProgress { uint8_t is_done, unknown_01[11]; }; // in the saved game
constexpr uint32_t kMissions = 0x1c, kChapters = 10, kParts = 6; // a part has chapters, a chapter has missions
MissionInfo* mission_info(void*, uint32_t mission);
uint32_t level_of_mission(void*, uint32_t mission);
Ptr<const char>* texts_of_mission(void*, uint32_t mission);
uint32_t hero_of_mission(void*, uint32_t mission);
uint8_t mission_count();
uint8_t mission_of_level(void*, uint32_t level);           // 0xff: none
uint8_t special_mission(void*, uint32_t which);
int32_t begun_chapter(const MissionProgress*);             // -1: none
int part_is_done(const MissionProgress*, int32_t part);
int mission_is_repeated(const MissionProgress*, int32_t mission);
void next_missions(const MissionProgress*, int32_t* to);   // up to three
const char* first_text_of_level();
const char* second_text_of_level();

// ---- numbers that the designers gave to geometry
addr geometry_of(addr object);
int surface_of_part(addr object, uint32_t part, uint32_t* to);
addr corner_properties(addr object, uint32_t corner);
addr face_properties(addr object, uint32_t face);
addr first_properties(addr shape);
uint32_t shape_has_flag(addr shape);
uint32_t can_be_climbed(addr object);
int visit_shadows(addr geometry, addr visitor, uint32_t context);
int number_faces(addr mesh, uint32_t);                     // so that a property tells whose it is
int number_faces_of_geometry(addr geometry);
void prepare_walls();
} // namespace xmn::world
