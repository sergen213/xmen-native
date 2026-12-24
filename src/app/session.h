#pragma once
#include <filesystem>
#include <string>
#include "app/input.h"
#include "app/picture.h"
#include "core/config.h"
#include "core/paths.h"
#include "d3d9/frame.h"
#include "win32/host.h"

namespace xmn::app {
struct SessionOptions {
    Settings settings;
    Paths paths;
    std::filesystem::path save_dir;
    std::string engine_arguments;                     // for the game's own parser
    Size screen;                                      // of the game's screen and picture
    int refresh_rate = 60;
    bool silent = false;                              // no sound device
    bool lockstep = false;                            // time moves with the simulation only
};
win32::Options win32_options(const SessionOptions&);
// Loads the player's executable with its library and starts it. One session per process.
bool start_game(const SessionOptions&, win32::Host&, d3d9::FrameSink*, std::string& error);
// Asks the game to end as Alt+F4 does. False when it has no window yet that could be closed.
bool ask_game_to_end();
// Returns when the game is gone. One that was not asked, or does not react within `seconds`, is stopped.
void wait_for_end(bool asked, int seconds = 15);
// What the game does with keys right now. Any thread; Menu before it runs.
InputMode input_mode();
int character();                                      // the engine's number of the character played, 0 Wolverine; -1 before the game runs
} // namespace xmn::app
