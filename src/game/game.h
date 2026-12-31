#pragma once
// Everything we change inside Xmen.exe, and what tests and the overlay may know about its state. Addresses and
// their evidence are in docs/engine.md, docs/simulation-analysis.md and docs/camera-analysis.md.
#include "core/config.h"
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace xmn::game {
struct StartOptions {
    std::string arguments;                        // for the game's own command line parser, e.g. "-noMovies -Level=Alk.AlkWOB -Character=Wolverine"
    bool program_code = true;                     // false: the program is not loaded (XMN_IMAGE=own), so there is nothing to change in it
};

// After Xmen.exe is mapped and before guest::start_main. Changes nothing and returns false when the executable is not the known one.
bool install(const Settings&, const StartOptions&, std::string& error);
// Any thread, at any time; used from the next pass of the game's main loop.
void apply(const Settings&);

uint64_t step();                                  // simulation steps of 1/30 s since the start; any thread
// Called on the game's thread right before each step, with the number of that step. The functions under "tests" may be used in it.
void set_step_hook(void (*)(uint64_t step));
// Steps and pictures alternate without waiting, and a manual clock (win32::set_manual_clock) advances by 33 ms per step:
// the same input then gives the same run on every computer.
void set_lockstep(bool);
// In lockstep: one picture after so many steps, for runs that nobody watches. Part of what must be equal for equal runs.
void set_picture_every(int steps);
// The renderer shows each picture until the next one anyway, or makes its own in between: draw every step once and sleep until the next.
void set_draw_steps_once(bool);

// "start", "menu", "movie", "loading", "play", "cutscene", "pause", "message", "failed"
bool in_state(std::string_view);
std::string describe_state();                     // one line for logs: state, level, character, mission, position, health

struct Level { std::string_view name, character; int mission; }; // mission: 0-based as in saved games; 28 to 30 are the Danger Room
std::span<const Level> levels();

// ---- tests: only in the step hook -----------------------------------------------------------------------------
bool start_level(std::string_view name, std::string_view character = {}); // empty: the character of the level
void complete_objectives();                       // the game's own developer switch; not a played mission
void fail_mission();
void set_invincible(bool);
} // namespace xmn::game
