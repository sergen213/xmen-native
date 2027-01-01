// Components that take keys. The menus are in texts.cpp.
#include "menus/components.h"
#include "menus/original_input.h"
#include "menus/original.h"
#include <cmath>

namespace xmn::menus {
// ---- keys for scripts ----------------------------------------------------------------------------------------------------------
// The pages for the keys of the PC version, by number (0: none of them). Where a mouse or a key leads from each line of them:
namespace {
void show_page(uint32_t page, int32_t line) {
    original::page_of_mouse().line = line;
    input::original::mode_of_main_program() = page;
}
}
int32_t lines_of_mouse_page() {
    switch (input::original::mode_of_main_program()) {
    case 1: case 2: return 4;
    case 3: case 5: return 3;
    case 4: return 1;
    case 6: return 2;
    default: return 0;
    }
}
void accept_on_mouse_page() {
    auto& page = original::page_of_mouse();
    uint32_t& shown = input::original::mode_of_main_program();
    switch (shown) {
    case 1:
        if (page.line == 2) shown = 7;
        else if (page.line == 4) shown = 8;
        else if (page.line == 3) show_page(2, page.came_from ? page.came_from : 1);
        break;
    case 2: {
        const int32_t line = page.line;
        if (line < 1 || line > 4) break;
        page.came_from = line;
        show_page(uint32_t(line) + 2, line == 2 ? 2 : 1);
        break;
    }
    case 3: show_page(2, 1); break;
    case 5: show_page(2, 3); break;
    case 6: show_page(2, 4); break;
    default: break;
    }
}
void back_on_mouse_page() {
    uint32_t& shown = input::original::mode_of_main_program();
    switch (shown) {
    case 2: show_page(1, 3); break;
    case 3: case 4: case 5: case 6: show_page(2, int32_t(shown) - 2); break;
    case 7: case 8: shown = 1; break;
    default: break;
    }
}

namespace {
constexpr uint32_t kUnknownKey40000 = 0x40000, kUnknownKey80000 = 0x80000;
// The page for keys of the PC version has a mouse: its wheel stands for several steps up or down, and `line` follows the selected line.
bool page_is_open() { return original::page_takes_input() && input::original::mode_of_main_program(); }
void step(ScriptProperty& script, int32_t direction) {
    if (!page_is_open()) {
        script.run_now();
        return;
    }
    auto& page = original::page_of_mouse();
    const int32_t lines = lines_of_mouse_page();
    const auto move_line = [&] {
        if (direction < 0) page.line = page.line > 1 ? page.line - 1 : lines;
        else page.line = page.line < lines ? page.line + 1 : 1;
    };
    if (page.lines_to_turn) {
        while (page.lines_to_turn * direction > 0 && (page.line >= 1 || page.line <= lines)) {
            script.run_now();
            page.lines_to_turn -= direction;
            move_line();
        }
        page.line_under_mouse = 0;
    } else {
        script.run_now();
        move_line();
    }
}
}
void KeySniffer::draw(const zge::Vector* at) {
    connected.value = 0;
    const Application& app = *application();
    for (uint32_t i = 0; i < Application::kPlayers; ++i) {
        const PlayerInput& input = app.inputs[i];
        if ((!active.value && app.focus[i].get() != this) || !input.pad) continue;
        if (!original::sniffer_may_work()) {                // later, when the keys of this frame are known
            original::waiting_sniffer() = {guest::to_guest(this)};
            return;
        }
        const Pad& pad = *input.pad;
        current.value = int32_t(i);
        Input keys{input.held, input.changed};
        if (uses_sticks.value) keys.held |= input.stick_held, keys.changed |= input.stick_changed;

        const auto stick = [](VectorProperty& known, ScriptProperty& script, float x, float y) {
            constexpr float kNothing = 1e-5f;
            if (std::fabs(x) < kNothing && std::fabs(y) < kNothing && known.value.x == 0 && known.value.y == 0) return;
            known.value = {x, y, 0, port::undefined_number()};
            script.run_now();
        };
        stick(left_axis, on_left_move, pad.axis(0), pad.axis(1));
        stick(right_axis, on_right_move, pad.axis(2), pad.axis(3));
        if (keys.pressed(app.accept_keys)) {
            if (page_is_open()) accept_on_mouse_page();
            on_accept.run_now();
        }
        if (keys.pressed(app.cancel_keys)) {
            if (page_is_open()) back_on_mouse_page();
            on_cancel.run_now();
        }
        const auto run_for = [&](uint32_t key, ScriptProperty& script) { if (keys.pressed(key)) script.run_now(); };
        run_for(app.option_keys, on_option);
        run_for(app.option_2_keys, on_option_2);
        run_for(L1, on_l1);
        run_for(L2, on_l2);
        run_for(L3, on_l3);
        run_for(R1, on_r1);
        run_for(R2, on_r2);
        run_for(R3, on_r2);                                 // not on_r3
        run_for(StartKey, on_start);
        run_for(SelectKey, on_select);
        if (keys.pressed(Up)) step(on_up, -1);
        if (keys.pressed(Down)) step(on_down, 1);
        int32_t& across = original::page_of_mouse().steps_across;
        if (keys.pressed(Left)) {
            constexpr int32_t kMost = 20;
            if (page_is_open() && across == 1) do on_left.run_now(); while (--across);
            else if (page_is_open() && across >= kMost) {
                for (int32_t n = 0; n < kMost; ++n, --across) on_left.run_now();
                if (across) keys = {Right, Right};
            } else on_left.run_now();
        }
        if (keys.pressed(Right)) {
            if (page_is_open() && across > 0) do on_right.run_now(); while (--across);
            else on_right.run_now();
        }
        const uint32_t player = 1u << i;
        const bool is_connected = input.pad->flags & Pad::Connected;
        if (keys.pressed(kUnknownKey40000) || keys.pressed(kUnknownKey80000) || (uint32_t(connected.value) & player && is_connected)) on_special.run_now();
        if (input.pad->flags & Pad::Connected) connected.value |= int32_t(player);
    }
    Component::draw(at);
}

// ---- buttons ---------------------------------------------------------------------------------------------------------------------
void Button::take_input(uint32_t held, uint32_t changed) {
    const Input keys{held, changed};
    const Application& app = *application();
    if (keys.pressed(app.accept_keys)) {
        if (on_accept.run_now()) play_accept(this);
        return;
    }
    if (keys.pressed(app.cancel_keys)) {
        if (on_cancel.run_now()) play_back(this);
        return;
    }
    const struct { uint32_t key; ScriptProperty& script; } others[] = {{app.start_keys, on_start}, {SelectKey, on_select}, {L1, on_l1}, {L2, on_l2}, {L3, on_l3}, {R1, on_r1}, {R2, on_r2}, {R3, on_r3}};
    for (const auto& o : others) if (keys.pressed(o.key)) {
        if (o.script.run_now()) play_accept(this);
        return;
    }
}

// ---- numbers to choose ------------------------------------------------------------------------------------------------------------
void Toggler::get_focus() {
    tried_too_far = 0;
    on_get_focus.run_now();
}
void Toggler::take_input(uint32_t held, uint32_t changed) {
    const Input keys{held, changed};
    const auto stop_at = [&](float end) {
        if (!tried_too_far) {
            play_refused(this);
            tried_too_far = 1;
        }
        value.value = end;
        direction.value = 0;
    };
    const auto moved = [&] {
        tried_too_far = 0;
        play_change(this);
    };
    if (keys.pressed(Left)) {
        direction.value = -1;
        float v = value.value -= step.value;
        if (wraps.value) {
            if (least.value > v) value.value = most.value - least.value + v + 1.0f;
            moved();
        } else if (least.value > v) stop_at(least.value);
        else moved();
        if (int32_t(direction.value)) on_change.run_now();
    } else if (keys.pressed(Right)) {
        const float v = step.value + value.value;
        direction.value = 1;
        value.value = v;
        if (wraps.value) {
            if (v > most.value) value.value = v - (most.value - least.value) + 1.0f;
            moved();
        } else if (v > most.value) stop_at(most.value);
        else moved();
        if (int32_t(direction.value)) on_change.run_now();
    }
    const Application& app = *application();
    if (keys.pressed(app.accept_keys)) {
        if (!(flags & IgnoresAccept) && on_accept.run_now()) play_accept(this);
    } else if (keys.pressed(app.cancel_keys)) {
        if (on_cancel.run_now()) play_back(this);
    } else if (keys.pressed(app.option_keys)) {
        if (on_option_1.run_now()) play_accept(this);
    } else if (keys.pressed(app.option_2_keys)) {
        if (on_option_2.run_now()) play_accept(this);
    }
}

// ---- groups -------------------------------------------------------------------------------------------------------------------------
// The original never got as far as to look into component_list, so a group has no current child. The scripts of the game have no groups.
void InputGroup::find_current() {
    if (selected.value < 0) selected.value = 0;
    current.reader = {};
    current.path = {};
    shown = selected.value;
}
void InputGroup::get_focus() {
    find_current();
    on_get_focus.run_now();
}
void InputGroup::draw(const zge::Vector* at) {
    if (shown != selected.value) find_current();
    Component::draw(at);
}
void InputGroup::take_input(uint32_t held, uint32_t changed) {
    const Input keys{held, changed};
    const auto go_to = [&](bool there, int32_t next, int32_t around) {
        if (there || wraps.value) {
            selected.value = there ? next : around;
            play_move(this);
        } else play_refused(this);
    };
    const Application& app = *application();
    if (keys.pressed(Up)) go_to(selected.value > 0, selected.value - 1, -1);
    else if (keys.pressed(Down)) go_to(selected.value < -1, selected.value + 1, 0);
    else if (keys.pressed(app.accept_keys)) {
        if (on_accept.run_now()) play_accept(this);
    } else if (keys.pressed(app.cancel_keys)) {
        if (on_cancel.run_now()) play_back(this);
    } else {
        current.reader = {};
        current.path = {};
        if (Component* const c = current.component()) c->take_input(held, changed);
    }
}
} // namespace xmn::menus
