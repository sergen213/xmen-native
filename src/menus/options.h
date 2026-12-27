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
    struct { float start = 0, size = 1; } screens;          // where across the window the 4:3 screens are; for names of keys that stand at a fixed place
    bool front_end_keeps_shape = false;                     // the front end stays 4:3 in the middle of the window; the original stretches it
};
Options& options();
} // namespace xmn::menus
