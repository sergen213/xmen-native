#include "app/own_start.h"
#include "app/start_image.h"
#include "zge/program_exit.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <vector>

// What the start-up code of the original did that the game needs, in its order (docs/port-guide.md): the one initializer of its C part (the
// texts), the constructors of its static objects, WinMain and exit(). The x87 precision of 53 bits that it set is that of every thread of
// the host already. The rest (exception frame, msvcr71's modes, run-time checks, command line) is only for the compiler and its library.
namespace xmn::app {
namespace {
using guest::addr;
constexpr addr kStartTexts = 0x6239c0, kWinMain = 0x623ef0;
// The bounds of the program's own list of atexit: -1 says that msvcr71 keeps it. Only the original's atexit reads them (XMN_PORT=original).
constexpr addr kExitListEnd = 0x4bdf108, kExitListBegin = 0x4bdf10c;
// The constructors stand at these addresses; the original's table runs from kFirst to their end and then those in front of it.
constexpr addr kLowest = 0x776fe0, kFirst = 0x77afe0, kEnd = 0x796a40;
// Six of them are Havok's and register its classes; they go with Havok.
constexpr addr kOfHavok[] = {0x795f30, 0x796290, 0x7962f0, 0x7963a0, 0x796440, 0x796950};

std::vector<addr> g_constructors;

void run_program() {
    guest::ref<uint32_t>(kExitListEnd) = guest::ref<uint32_t>(kExitListBegin) = ~0u;
    guest::call(kStartTexts);
    for (const addr construct : g_constructors) guest::call(construct);
    zge::exit_program(int32_t(guest::call(kWinMain, {0, 0, 0, 0})));
}
} // namespace

bool own_start_wanted() {
    const char* const wish = std::getenv("XMN_START");
    return wish && std::strcmp(wish, "own") == 0;
}
addr own_start(std::span<const std::span<const port::Binding>> tables) {
    // Without the program's code Havok is not there to be told of its classes (XMN_IMAGE=own).
    if (image_source() != ImageSource::Own) g_constructors.assign(std::begin(kOfHavok), std::end(kOfHavok));
    else g_constructors.clear();
    for (const auto table : tables)
        for (const port::Binding& b : table)
            if (b.module && b.at >= kLowest && b.at < kEnd) g_constructors.push_back(b.at);
    std::ranges::sort(g_constructors);
    std::ranges::rotate(g_constructors, std::ranges::lower_bound(g_constructors, kFirst));
    return guest::cdecl_thunk<&run_program>("own start");
}
} // namespace xmn::app
