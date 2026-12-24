// Protection against faults of the original; docs/engine.md, "Suspicious code".
#include "core/log.h"
#include "game/internal.h"
#include <cstring>

namespace xmn::game {
namespace {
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
// The parser stores the number of the level; -1 for an unknown name would index the tables of levels.
void check_level(guest::Call& c) {
    if (int32_t(c.r.eax) >= 0) return;
    log::error(log::Cat::Missions, "there is no level of the name given with -Level; the game starts with its menu");
    c.r.eax = 0;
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
}
} // namespace xmn::game
