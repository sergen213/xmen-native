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
//   shot FILE | window FILE | dump FOLDER     the game's picture, the whole window, everything of one picture. In lockstep a shot
//                                             shows the last finished step, the one that "state" describes, and takes no step
//   state | log TEXT | expect_state NAME
//   auto ...                                  the autopilot plays; orders in docs/campaign-testing.md, needs --lockstep
//   quit                                      ends the game as Alt+F4 does
#include <condition_variable>
#include <filesystem>
#include <istream>
#include <mutex>
#include <string>
#include "app/input.h"
#include "app/picture.h"
#include "render/renderer.h"

namespace xmn::app {
struct ScriptLine { int number = 0; std::string command, rest; };
// Reads and checks the whole script, so that a mistake does not show up after minutes.
bool parse_script(std::istream&, std::vector<ScriptLine>&, std::string& error);
bool pad_control(std::string_view name, double value, win32::input::PadState&); // false for an unknown name

struct ScriptResult { bool ok = false, quit = false; std::string error; };

// Holds the game at the start of a step while a script works, so that its input reaches the same step in every run.
class StepGate {
public:
    void close();                                     // before the game starts
    void open();                                      // for good: the script is over
    void arrive(uint64_t step);                       // the game's thread, before each step; waits while the script is busy
    bool wait_for(uint64_t step, int seconds);        // the script's thread: lets the game run until it is about to do this step
    uint64_t step();
private:
    std::mutex mutex_;
    std::condition_variable changed_;
    uint64_t step_ = 0, goal_ = 0;
    bool closed_ = false;
};
// On a thread of its own; returns early when the game ends. renderer: null in a run without pictures. gate: for runs in lockstep, else null;
// the game is still held afterwards, until the caller opens the gate.
ScriptResult run_script(const std::vector<ScriptLine>&, const std::filesystem::path& output_dir, Input&, render::Renderer*, Size screen, StepGate* gate);
// Looks again and again; false when the time is over or the game has ended.
bool wait_until(const std::function<bool()>& done, int seconds);
} // namespace xmn::app
