#include "game/rules.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace xmn::game {
StepClock::Pass StepClock::next(double now, bool draw_once) {
    if (now - booked > kLate) booked = uint32_t(std::max(now - kDue, 0.0)); // a long pause is dropped, as in the original
    if (now - booked >= kDue) {
        booked += 33;
        drawn = false;
        return Pass::Step;
    }
    if (draw_once && drawn) return Pass::Wait;
    drawn = true;
    return Pass::Picture;
}

float material_factor(double elapsed_ms) { return float(std::clamp(elapsed_ms, 0.0, 100.0) * 60 / 1000); }

namespace {
// Of the 600x450 units, in a window of this shape. One narrower than 4:3 keeps the full width of the canvas and gets more height.
std::pair<double, double> units(int width, int height) {
    if (width <= 0 || height <= 0) return {600, 450};
    const double ratio = double(width) / height;
    return {std::max(600.0, 450 * ratio), std::max(450.0, 600 / ratio)};
}
} // namespace
Size hud_canvas(int width, int height, double hud_scale) {
    const auto [w, h] = units(width, height);
    // In quarters, so that sums of positions stay exact: the game recognises some texts by their place (0x4a14f2).
    return {float(std::round(w / hud_scale * 4) / 4), float(std::round(h / hud_scale * 4) / 4)};
}
double fitting_hud_scale(int width, int height, double wanted) { return std::clamp(wanted, 0.5, std::min(units(width, height).first / 540, 2.0)); }

Rect menu_area(int width, int height) {
    const float w = float(std::min(double(width), height * 4.0 / 3)), h = float(std::min(double(height), width * 3.0 / 4));
    return {(float(width) - w) / 2, (float(height) - h) / 2, w, h};
}

Size film_size(int width, int height) {
    // 0x44af10 and 0x4d86e0: at 4:3 the picture has this part of the window's height.
    const double shape = 4.0 / 3 / (height > 511 ? 0.73 * 1.06667 : 0.73), w = std::min(double(width), height * shape);
    return {float(w), float(w / shape)};
}

uint16_t scaled_fov(uint16_t fov, double factor) {
    if (factor == 1 || fov == 0 || fov >= 0x8000) return fov;
    return uint16_t(std::clamp(fov * factor, 0x71c.0p0, 0x6aaa.0p0)); // 10 to 150 degrees
}
} // namespace xmn::game
