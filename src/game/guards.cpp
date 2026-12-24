// Protection against faults of the original; docs/engine.md, "Suspicious code".
#include "core/log.h"
#include "game/internal.h"
#include <cstring>

namespace xmn::game {
namespace {
constexpr uint32_t kFrontEnd = 32;               // in the names at 0x824678
constexpr size_t kLongestName = 127;              // both functions copy into 128 bytes

void check_name(guest::addr& name) {
    if (!name || ::strnlen(guest::ptr<char>(name), kLongestName + 1) <= kLongestName) return;
    log::error(log::Cat::Filesystem, "the game cannot open a file whose name is longer than {} characters: {}", kLongestName, guest::ptr<char>(name));
    static const guest::addr refused = guest::strdup("?"); // no such file: the game takes its own way out
    name = refused;
}
void open_file(guest::Call& c) { check_name(c.args[1]); }        // 0x406770(name, ...)
void open_windows_file(guest::Call& c) { check_name(c.args[2]); } // 0x48f830(file, name, ...)

// After GetFileSize of Data.Dat: edi = its size, eax + 4 = the right one. The original closed the file and then read from it.
void check_save_size(guest::Call& c) {
    if (c.r.edi == c.r.eax + 4) return;
    log::error(log::Cat::Saves, "Data.Dat has {} bytes instead of {}; it is not loaded", c.r.edi, c.r.eax + 4);
    guest::call(global<guest::addr>(0x7aa114), {c.r.esi}); // CloseHandle
    c.r.edi = c.args[0];                          // undo two pushes and take the way of a file that cannot be opened
    c.r.ebx = c.args[1];
    c.r.esp += 8;
    c.r.eip = 0x47f78c;
}
// "Fes.Fes" is the front end of the console version: a level without a character, not one to play. -1: no such name.
bool playable(uint32_t level) { return level != kFrontEnd && int32_t(level) >= 0; }
// The parser stores the number of the level; -1 would index the tables of levels.
void check_level(guest::Call& c) {
    if (playable(c.r.eax)) return;
    log::error(log::Cat::Missions, "there is no playable level of the name given with -Level; the game starts with its menu");
    c.r.eax = 0;
}
// The developers' list of levels, which the menu shows after a game that was started with -Level. It also offers "Fes.Fes".
void check_chosen_level(guest::Call& c) {
    if (playable(c.r.eax)) return;
    log::warn(log::Cat::Missions, "the front end of the console version cannot be started as a level; the list opens again");
    guest::call(0x4cea00, {1});                   // enters the state menu once more: after a choice the list accepts no input
    c.r.esp += 4;                                 // an argument that is already pushed
    c.r.eip = 0x612e38;                           // the end of the function
}
// Before the character of a level is stored. 0x4da520 creates Wolverine, Nightcrawler or Iceman and takes an uninitialised pointer
// for anything else, such as 9, when the data of the level name nobody.
void check_character(guest::Call& c) {
    if (c.r.eax == 0 || c.r.eax == 2 || c.r.eax == 7) return;
    log::error(log::Cat::Missions, "the level names no character that can be played ({}); it starts with Wolverine", c.r.eax);
    c.r.eax = 0;
}
// Closing the window during the film before a mission: the objects of the menu are deleted after the heap 0x4a56800, and marking one
// as changed asks that heap for the first block of a list. Nobody reads the list any more.
void check_heap(guest::Call& c) {
    const guest::addr heap = global<guest::addr>(0x4ab1088 + 4);
    if (global<guest::addr>(heap + 0x70) == 0) c.r.eip = 0x46b980; // no memory: the heap is gone; the end of the function
}
} // namespace

void plan_guards(Plan& plan) {
    plan.before(0x406770, "8b44240c8b4c2408", "open file", &open_file);
    plan.before(0x48f830, "8b4424088d542480", "open Windows file", &open_windows_file);
    // 0x48f940 asks for a completion call even when it waits for the data itself. That call comes with the next picture and then
    // reports whatever request was made last, too early or twice. A read that waits gets a completion that does nothing.
    plan.operand(0x48fa16, "68c0ed4800", place_code("c20c00"));
    plan.before(0x47f6e1, "8b1d14a17a00", "size of the saved game", &check_save_size);
    plan.before(0x4cb0cc, "a3fcd98b00", "level option", &check_level);
    plan.before(0x612df6, "a3fcd98b00", "chosen level", &check_chosen_level);
    plan.before(0x4d5d7d, "a300da8b00", "character of the level", &check_character);
    plan.before(0x46b952, "b98810ab04", "changed object", &check_heap);
}
} // namespace xmn::game
