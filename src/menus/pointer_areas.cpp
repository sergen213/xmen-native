// What of the game's menus lies under the mouse, and what a click there presses. The menus are scripts that know nothing of a mouse: it becomes
// buttons and directions of the first pad.
#include "menus/key_page.h"
#include "menus/original.h"
#include "menus/original_key_page.h"
#include <algorithm>
#include <cmath>

namespace xmn::menus::keys {
namespace {
using input::Packet;
using menus::original::page_of_mouse, menus::original::window_width, menus::original::window_height;
// The page of the menus that shows, by the areas that it has for the mouse. Other numbers: none.
enum Layout : uint32_t { Pause = 1, SecondPause, ThreeLinesOfChoices, OnlyBack, Sliders, TwoLinesOfChoices, AfterThreeLines, AfterTwoLines, Question };
// Places in `over_buttons`: each layout has its own way back and, mostly, its own way on.
enum Over : uint32_t { PauseBack, PauseOn, SecondBack, ChoicesBack, ChoicesOn, Yes, No, kButtons };
enum Trigger : uint32_t { A, B };                          // of a pad
constexpr uint8_t kPressed = 0xff;
constexpr int32_t kStepsOfSlider = 20;                     // added to the pips under the mouse: a slider is set, not moved by one

int32_t to_640(int32_t x) { return int32_t(x87(640.0f) / x87(window_width()) * x87(x)); }
int32_t to_480(int32_t y) { return int32_t(x87(480.0f) / x87(window_height()) * x87(y)); }
void step(uint16_t direction) {
    original::last_packet().buttons |= direction;
    page_of_mouse().steps_across = 1;
}
// An area of the picture of the window itself.
bool hits(const Area& area, Over button, int32_t x, int32_t y) {
    if (!area_holds(&area, x, y)) return false;
    original::over_buttons()[button] = 1;
    return true;
}
void find_line(const Area* lines, int32_t count, int32_t x, int32_t y) {
    for (int32_t i = 0; i < count; ++i) if (area_holds_scaled(&lines[i], x, y)) page_of_mouse().line_under_mouse = i + 1;
}
// The places left and right within the lines.
void find_place(const Area* places, int32_t count, int32_t x, int32_t y) {
    if (count <= 0) return;
    const int32_t across = to_640(x), down = to_480(y);
    for (int32_t i = 0; i < count; ++i) if (area_holds(&places[i], across, down)) page_of_mouse().place_under_mouse = i + 1;
}
// The first of them that holds the place in the window; -1: none.
int32_t first_holding(const Area* areas, int32_t count, int32_t x, int32_t y) {
    if (count <= 0) return -1;
    const int32_t across = to_640(x), down = to_480(y);
    for (int32_t i = 0; i < count; ++i) if (area_holds(&areas[i], across, down)) return i;
    return -1;
}
} // namespace

uint8_t area_holds(const Area* a, int32_t x, int32_t y) { return x >= a->left && x <= a->right && y >= a->top && y <= a->bottom; }
uint8_t area_holds_scaled(const Area* a, int32_t x, int32_t y) { return area_holds(a, to_640(x), to_480(y)); }
int32_t pips_at(const Area* a, int32_t x, int32_t) {
    constexpr float kPicture = 1 / 640.0f, kPip = 1 / 21.0f;
    const int32_t across = int32_t(x87(x) / (x87(window_width()) * x87(kPicture)));
    const auto pips = double(x87(across - a->left) / (x87(a->right - a->left) * x87(kPip)));
    return int32_t(std::floor(pips));
}

void forget_buttons() { std::fill_n(original::over_buttons(), uint32_t(kButtons), uint8_t(0)); }

void look_for_buttons(int32_t x, int32_t y) {
    const auto back_or_on = [&](const Area& back, Over back_button, const Area& on, Over on_button) {
        if (!hits(back, back_button, x, y)) hits(on, on_button, x, y);
    };
    switch (original::mouse_layout()) {
    case Pause: {
        const auto& a = original::pause_areas();
        find_line(a.all.data(), a.rows, x, y);
        back_or_on(a.all[4], PauseBack, a.all[5], PauseOn);
        break;
    }
    case SecondPause: {
        const auto& a = original::more_pause_areas();
        find_line(a.all.data(), a.rows, x, y);
        back_or_on(a.all[4], SecondBack, a.all[5], PauseOn);
        break;
    }
    case ThreeLinesOfChoices: {
        const auto& a = original::areas_11();
        find_line(a.all.data(), a.rows, x, y);
        find_place(&a.all[3], a.places, x, y);
        back_or_on(a.all[9], ChoicesBack, a.all[10], ChoicesOn);
        break;
    }
    case OnlyBack: hits(original::options_areas().all[0], SecondBack, x, y); break;
    case Sliders: {                                          // lines on the left, sliders on the right
        const auto& a = original::options_areas();
        find_line(&a.all[1], a.rows, x, y);
        page_of_mouse().pips_under_mouse = 0;
        if (a.right_rows > 0) {
            const int32_t across = to_640(x), down = to_480(y);
            for (int32_t i = 0; i < a.right_rows; ++i)
                if (area_holds(&a.all[4 + i], across, down)) page_of_mouse().pips_under_mouse = pips_at(&a.all[4 + i], x, y);
        }
        back_or_on(a.all[7], ChoicesBack, a.all[8], ChoicesOn);
        break;
    }
    case TwoLinesOfChoices: {
        const auto& a = original::areas_8();
        find_line(a.all.data(), a.rows, x, y);
        find_place(&a.all[2], a.places, x, y);
        back_or_on(a.all[6], ChoicesBack, a.all[7], ChoicesOn);
        break;
    }
    case AfterThreeLines: back_or_on(original::areas_after_11()[0], Yes, original::areas_after_11()[1], No); break;
    case AfterTwoLines: back_or_on(original::areas_after_8()[0], Yes, original::areas_after_8()[1], No); break;
    case Question: back_or_on(original::areas_of_answers()[0], Yes, original::areas_of_answers()[1], No); break;
    default: break;
    }
}

void click_buttons() {
    Packet& pad = original::last_packet();
    auto& page = page_of_mouse();
    const uint8_t* const over = original::over_buttons();
    const auto press = [&](Over where, Trigger what) { if (over[where]) pad.triggers[what] = kPressed; };
    const uint32_t layout = original::mouse_layout();
    switch (layout) {
    case Pause:
    case SecondPause:
        press(layout == Pause ? PauseBack : SecondBack, B);
        if (over[PauseOn] || page.line_under_mouse > 0) pad.triggers[A] = kPressed;
        break;
    case ThreeLinesOfChoices:
    case TwoLinesOfChoices: {
        press(ChoicesBack, B);
        press(ChoicesOn, A);
        const int32_t places = layout == ThreeLinesOfChoices ? 6 : 4, place = page.place_under_mouse;
        if (place > 0 && place <= places) step(place & 1 ? Packet::Left : Packet::Right);
        break;
    }
    case OnlyBack: press(SecondBack, B); break;
    case Sliders:
        press(ChoicesBack, B);
        press(ChoicesOn, A);
        if (page.pips_under_mouse > 0 && page.line_under_mouse >= 1 && page.line_under_mouse <= 3) {
            pad.buttons |= Packet::Left;
            page.steps_across = page.pips_under_mouse + kStepsOfSlider;
        }
        break;
    case AfterThreeLines:
    case AfterTwoLines:
    case Question:
        press(Yes, A);
        press(No, B);
        break;
    default: break;
    }
}

// As many presses up or down as it takes from the line that is chosen to the one under the mouse.
void turn_lines() {
    auto& page = page_of_mouse();
    int32_t by = page.line_under_mouse;
    if (by > 0) page.lines_to_turn = by -= page.line;
    else by = page.lines_to_turn;
    if (by > 0) original::last_packet().buttons |= Packet::Down;
    else if (by < 0) original::last_packet().buttons |= Packet::Up;
}

// The button went down on a place of a line: the choice on the left or right, or the slider.
void click_places(int32_t x, int32_t y) {
    auto& page = page_of_mouse();
    switch (original::mouse_layout()) {
    case ThreeLinesOfChoices: {                              // every place that holds it, not only the first
        const auto& a = original::areas_11();
        if (a.places <= 0) break;
        const int32_t across = to_640(x), down = to_480(y);
        for (int32_t i = 0; i < a.places; ++i) {
            if (!area_holds(&a.all[3 + i], across, down)) continue;
            page.place_under_mouse = i + 1;
            if (i < 6) step(i & 1 ? Packet::Right : Packet::Left);
        }
        break;
    }
    case Sliders: {
        const auto& a = original::options_areas();
        const int32_t i = first_holding(&a.all[4], a.right_rows, x, y);
        if (i < 0) break;
        page.pips_under_mouse = pips_at(&a.all[4 + i], x, y);
        if (page.line_under_mouse >= 1 && page.line_under_mouse <= 3) {
            original::last_packet().buttons |= Packet::Left;
            page.steps_across = page.pips_under_mouse + kStepsOfSlider;
        }
        break;
    }
    case TwoLinesOfChoices: {
        const auto& a = original::areas_8();
        const int32_t i = first_holding(&a.all[2], a.places, x, y);
        if (i < 0) break;
        page.place_under_mouse = i + 1;
        if (i < 4) step(i & 1 ? Packet::Right : Packet::Left);
        break;
    }
    default: break;
    }
}
} // namespace xmn::menus::keys
