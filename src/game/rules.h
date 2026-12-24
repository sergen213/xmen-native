#pragma once
// Arithmetic without the game, so tests can check it.
#include <cstdint>

namespace xmn::game {
// ---- main loop ------------------------------------------------------------------------------------------------
// The game's clock at 0x449840: a step is due when 33 1/3 ms have passed, but only 33 ms are booked; that gives 30.30 steps a second.
struct StepClock {
    static constexpr double kDue = 100.0 / 3, kLate = 500;
    enum class Pass { Step, Picture, Wait };
    uint32_t booked = 0;                          // ms, at 0x49cf1fc in the game
    bool drawn = false;                           // since the last step

    // now: ms since the start. draw_once: do not draw the same step twice.
    Pass next(double now, bool draw_once);
    double due_in(double now) const { return booked + kDue - now; }
};

// Rate of the animated materials for one picture, relative to the 1/60 s that players of the original had between two pictures.
float material_factor(double elapsed_ms);

// ---- picture --------------------------------------------------------------------------------------------------
struct Size { float width = 0, height = 0; bool operator==(const Size&) const = default; };
struct Rect { float x = 0, y = 0, width = 0, height = 0; bool operator==(const Rect&) const = default; };

// The in-game display places its parts on 600x450 units, which the game stretches to the window. Wider windows get a wider canvas.
inline constexpr Size kCanvas{600, 450};
Size hud_canvas(int width, int height, double hud_scale);
// The wanted scale, or the largest with which the message boxes (528 units wide) still fit.
double fitting_hud_scale(int width, int height, double wanted);
// The largest 4:3 rectangle in the window, for menus made of 640x480 units.
Rect menu_area(int width, int height);
// Films have the shape they have at 4:3 (1.712:1), as large as fits.
Size film_size(int width, int height);
// 16 bit angle of the game (65536 = 360 degrees) times a factor on the angle, kept inside what a projection can show.
uint16_t scaled_fov(uint16_t fov, double factor);
} // namespace xmn::game
