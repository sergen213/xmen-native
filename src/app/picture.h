#pragma once
// Sizes: the game's picture for a window, and where a point of the window lies in it.
#include <algorithm>
#include <cmath>
#include "core/config.h"
#include "render/renderer.h"

namespace xmn::app {
struct Size { int width = 0, height = 0; bool operator==(const Size&) const = default; };

// The largest size of the chosen shape inside `space`, or `space` itself when every shape is fine.
inline Size fit(Size space, Aspect aspect) {
    if (aspect == Aspect::Window) return space;
    const double shape = aspect == Aspect::Original ? 4.0 / 3 : 16.0 / 9;
    if (space.width > space.height * shape) space.width = int(std::lround(space.height * shape));
    else space.height = int(std::lround(space.width / shape));
    return space;
}
// The size of the game's screen and back buffer. A window of any shape is allowed; the game needs an even size of some extent.
inline Size game_size(const Settings& s, Size window) {
    Size out = window;
    if (s.render_width > 0 && s.render_height > 0) out = {s.render_width, s.render_height};
    else if (s.render_height > 0) out = {int(std::lround(double(window.width) * s.render_height / std::max(window.height, 1))), s.render_height};
    else if (s.render_width > 0) out = {s.render_width, int(std::lround(double(window.height) * s.render_width / std::max(window.width, 1)))};
    out = fit(out, s.aspect);
    return {std::max(out.width, 320) & ~1, std::max(out.height, 240) & ~1};
}
// Physical pixels of the window to pixels of the game, kept inside the picture. False without a picture.
inline bool to_game(const render::PictureRect& p, double x, double y, int& gx, int& gy) {
    if (p.width <= 0 || p.height <= 0 || p.game_width <= 0 || p.game_height <= 0) return false;
    gx = std::clamp(int(std::floor((x - p.x) * p.game_width / p.width)), 0, p.game_width - 1);
    gy = std::clamp(int(std::floor((y - p.y) * p.game_height / p.height)), 0, p.game_height - 1);
    return true;
}
// The middle of a pixel of the game in physical pixels of the window.
inline void to_window(const render::PictureRect& p, int gx, int gy, double& x, double& y) {
    x = p.x + (gx + 0.5) * p.width / std::max(p.game_width, 1);
    y = p.y + (gy + 0.5) * p.height / std::max(p.game_height, 1);
}
} // namespace xmn::app
