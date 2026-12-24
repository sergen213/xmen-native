#pragma once
// Test scripts: one command per line, # starts a comment. They wait for states and simulation steps, never for times.
//   wait_steps N | wait_frames N              updates of the simulation, pictures
//   wait_state NAME | wait_not_state NAME     states of game::in_state
//   wait_stable N                             the game's picture is equal for N steps in a row (menus)
//   limit SECONDS                             how long any wait may take before the script fails (120)
//   key NAME [down|up|tap]                    keys of the user's keyboard, "Mouse 1", "Wheel Up"; bindings apply
//   text STRING                               types it, one letter per step
//   mouse X Y | look DX DY                    a place in the game's picture in pixels or percent (50% 50%); turns the camera
//   click [X Y] [left|right|middle]
//   pad NAME [down|up|tap] | pad AXIS VALUE   a, b, x, y, leftshoulder, rightshoulder, back, start, leftstick, rightstick, dpup...;
//                                             leftx, lefty, rightx, righty (-1 to 1), lefttrigger, righttrigger (0 to 1)
//   shot FILE | window FILE | dump FOLDER     the game's picture, the whole window, everything of one picture
//   state | log TEXT | expect_state NAME
//   quit                                      ends the game as Alt+F4 does
#include <filesystem>
#include <istream>
#include <string>
#include "app/input.h"
#include "render/renderer.h"

namespace xmn::app {
struct ScriptLine { int number = 0; std::string command, rest; };
// Reads and checks the whole script, so that a mistake does not show up after minutes.
bool parse_script(std::istream&, std::vector<ScriptLine>&, std::string& error);
bool pad_control(std::string_view name, double value, win32::input::PadState&); // false for an unknown name

struct ScriptResult { bool ok = false, quit = false; std::string error; };
// On a thread of its own; returns early when the game ends.
ScriptResult run_script(const std::vector<ScriptLine>&, const std::filesystem::path& output_dir, Input&, render::Renderer&);
// Waits until the simulation makes no progress towards `done` for `seconds`, or it returns true.
bool wait_until(const std::function<bool()>& done, int seconds);
} // namespace xmn::app
