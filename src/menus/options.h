#pragma once
// What the host decides about the menus and displays. As it stands here everything is as in the original program.
#include "menus/slot.h"

namespace xmn::menus {
struct Size { float width, height; bool operator==(const Size&) const = default; };
constexpr Size kCanvas{600, 450};                           // units of the displays in a 4:3 window; the original has 800x450 for 16:9
enum class Subtitles : uint8_t { AsInProfile, Off, On };
struct Options {
    Size canvas = kCanvas;                                  // units of the displays; another shape than 4:3 also needs the switch "wide" of the original
    Subtitles subtitles = Subtitles::AsInProfile;
};
Options& options();
} // namespace xmn::menus
