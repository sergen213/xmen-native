#pragma once
// Plays the game from a test script with the same keys, mouse and pad a player has. It reads the level through game/world.h
// and never writes to it. Runs in --lockstep only: it decides while the game is held before a step.
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace xmn::app {
class Input;
namespace autopilot {
// The words behind "auto"; before the game starts, so that a mistake in a script shows up at once.
bool check(const std::vector<std::string>& words, std::string& error);
// The names of objects, for scripts and logs, come from the index files of the player's own copy.
void set_game_dir(const std::filesystem::path&);
// The game's thread, before the script is told about the step.
void observe(uint64_t step);
// The script's thread. next: lets the game do one step; false when it stands still or has ended. Returns why it failed, or nothing.
std::string run(const std::vector<std::string>& words, Input&, const std::filesystem::path& output, const std::function<bool()>& next);
} // namespace autopilot
} // namespace xmn::app
