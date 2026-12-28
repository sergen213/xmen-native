#include "menus/components.h"
#include "menus/options.h"
#include "menus/original.h"
#include "world/objectives.h"
#include "menus/script.h"
#include "menus/settings.h"
#include "menus/start.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <span>
#include <utility>

namespace xmn::menus {
namespace {
constexpr float kLineSpacing = 1;

struct Look {                                               // what all texts have
    const zge::Vector& scale;
    int32_t alignment;
    Colour colour;
    float spacing, tracking;
    int32_t monospace;
    float angle;
};
void fill(TextStyle& s, const zge::Vector& at, const Look& l) {
    constexpr uint32_t kMonospace = 0x10;
    const float* const unit = application()->pixels_per_unit;
    s.x = unit[0] * at.x;
    s.y = unit[1] * at.y;
    s.z = unit[2] * at.z;
    s.w = 0;
    s.scale[0] = unit[0] * l.scale.x;
    s.scale[1] = unit[1] * l.scale.y;
    s.scale[2] = unit[2] * l.scale.z;
    s.colour = l.colour;
    s.spacing = l.spacing;
    s.tracking = l.tracking;
    s.alignment = uint32_t(l.alignment);
    s.flags = l.monospace ? kMonospace : 0;
    s.angle = l.angle;
}

// Labels that the PC version treats on their own, found by the hash of their names.
enum Special : uint32_t { FirstPrompt = 0xf76ffec, SecondPrompt = 0xec83f3c, NotDrawn = 0x1358e77, ControllerItem = 0x7a8702c };
constexpr uint32_t kCentred = 1, kRight = 2;

// The key that stands for a button, and where it goes. Some prompts are recognised by their place on the pause screens.
struct Prompt { float at_x, at_y; float x; bool is_lower; };// x: in 640ths of the window
constexpr Prompt kBackPrompts[] = {{258, 392, 305, false}, {398, 392, 455, false}, {347, 271, 400, true}}, kAcceptPrompts[] = {{398, 392, 455, false}, {165.25f, 271, 210, true}};
void place_prompt(TextStyle& s, const zge::Vector& at, std::span<const Prompt> prompts) {
    constexpr float kPart = 1 / 640.0f, kLower = 1.014999986f;
    const Options& o = options();
    const float shift_x = (o.canvas.width - kCanvas.width) / 2, shift_y = (o.canvas.height - kCanvas.height) / 2;
    for (const Prompt& p : prompts) if (at.x == p.at_x + shift_x && at.y == p.at_y + shift_y) {
        s.x = float(original::window_width()) * kPart * (o.screens.start * 640 + p.x * o.screens.size);
        if (p.is_lower) s.y *= kLower;
        return;
    }
}
} // namespace

const char* Application::expanded(const char* from) {
    if (!from) return original::kNothing;
    const Ptr<zge::TextTable> kept = std::exchange(original::texts_in_use(), texts);
    zge::insert_texts(original::expanded_text(), from);
    original::texts_in_use() = kept;
    return original::expanded_text();
}

// ---- one line -------------------------------------------------------------------------------------------------------------------
void Label::rebuild(uint32_t a) {
    font.look_for_asset();
    if (const addr f = font.font()) {
        const world::Local<TextStyle> style;
        const port::Temporary<TextBox> box;
        fill(*style, {}, {scale.value, alignment.value, colour.current(), spacing.value, tracking.value, monospace.value, angle.value});
        measure_text(guest::ptr<const Font>(f), &*style, application()->expanded(text.Slot::text()), &*box, nullptr);
        own_width.value = box->right - box->left;           // in pixels, unlike after draw()
        own_height.value = box->bottom - box->top;
    }
    Component::rebuild(a);
}
void Label::draw(const zge::Vector* at) {
    addr f = font.font();
    if (!f) return Component::draw(at);
    const world::Local<TextStyle> style;
    fill(*style, *at, {scale.value, alignment.value, colour.current(), spacing.value, tracking.value, monospace.value, angle.value});
    if (name == FirstPrompt || name == SecondPrompt) {
        constexpr float kSmaller = 0.8f, kPartOfHeight = 1 / 480.0f;
        style->scale[0] *= kSmaller;
        style->scale[1] *= kSmaller;
        style->x = float(original::window_width()) * 0.5f;
        if (name == FirstPrompt) style->y = float(original::window_height()) * kPartOfHeight * 2.0f + style->y;
        style->alignment = kCentred;
    }
    if (std::strcmp(original::file_of_font(f), "fontbuttonxbox_t0.zmp") == 0) { // pictures of buttons, which the PC does not have
        constexpr float kSmaller = 0.5f, kLower = 1.014999986f;
        open_library();
        load_library_file(original::menu_library(), original::kPromptLibrary, original::kPromptLibraryPath, nullptr, original::kReadLibrary);
        f = static_cast<const AssetItem*>(menus::find(original::menu_library(), "HUDFONT.AdvSub_30OL"))->object_of(AssetItem::Font);
        close_library();
        application()->expanded(text.Slot::text());
        style->scale[0] *= kSmaller;
        style->scale[1] *= kSmaller;
        style->y *= kLower;
        const char* const button = application()->expanded(text.Slot::text());
        const bool is_back = std::strcmp(button, "B") == 0;
        if (is_back || std::strcmp(application()->expanded(text.Slot::text()), "D") == 0) {
            place_prompt(*style, *at, is_back ? std::span<const Prompt>(kBackPrompts) : kAcceptPrompts);
            style->alignment = kRight;
            original::prompt_is_drawn() = 1;
            draw_text(guest::ptr<Font>(f), &*style, input::platform_text(is_back ? original::kEscapeKey : original::kReturnKey), nullptr);
            original::prompt_is_drawn() = 0;
        }
    } else if (name != NotDrawn) {
        const char* shown = nullptr;
        if (name == ControllerItem) {
            const char* const own = text.Slot::text();
            const char* const replaced = input::platform_text(original::kPauseController);
            if (std::strcmp(application()->expanded(own), replaced) == 0) shown = input::platform_text(original::kPauseControls);
        }
        if (!shown) shown = world::with_controls(application()->expanded(text.Slot::text()));
        draw_text(guest::ptr<Font>(f), &*style, shown, nullptr);
    }
    if (name == NotDrawn) port::garbage(&own_width.value, 4), port::garbage(&own_height.value, 4); // nobody has measured it
    own_width.value = style->width / application()->pixels_per_unit[0];
    own_height.value = style->height / application()->pixels_per_unit[1];
    Component::draw(at);
}

// ---- several lines -------------------------------------------------------------------------------------------------------------
void TextArea::draw_lines(const zge::Vector& at, uint32_t draws) {
    const addr f = font.font();
    if (!f) return;
    const world::Local<TextStyle> style;
    const port::Temporary<int32_t> lines;
    const float* const unit = application()->pixels_per_unit;
    fill(*style, at, {scale.value, alignment.value, colour.current(), spacing.value, tracking.value, monospace.value, angle.value});
    const float width = unit[0] * own_width.value, height = auto_height.value ? -1 : unit[1] * own_height.value;
    draw_lines_of_text(application()->expanded(text.Slot::text()), guest::ptr<Font>(f), &*style, width, height, line_offset.value, &*lines, draws != 0);
    if (auto_height.value) own_height.value = style->height; // in pixels
    line_count.value = *lines;
}
void TextArea::rebuild(uint32_t a) {
    font.look_for_asset();
    draw_lines({}, 0);
    Component::rebuild(a);
}
void TextArea::draw(const zge::Vector* at) {
    draw_lines(*at, 1);
    Component::draw(at);
}

// ---- lines to choose from --------------------------------------------------------------------------------------------------------
void set_opacity(Slot* s, float v) {
    if (!s) return;
    for (const char* const part : {"TopLeftColor", "BottomLeftColor", "TopRightColor", "BottomRightColor", "Color"})
        if (Slot* const p = find(s, part); p && p->table == original::kColourTable) static_cast<ColourProperty*>(p)->value.alpha = uint8_t(int32_t(v * 255.0f));
}
namespace {
bool is_hidden(const char* line) { return line[0] == '!' && line[1] == '!'; }
}

Menu::Range Menu::range() const {
    if (!items.count) return {};
    Range r{10000, -10000, -1, 10000};
    for (int32_t i = 0; i < items.count; ++i) {
        if (is_hidden(items.items.get()[i]->Slot::text())) continue;
        r.first = std::min(r.first, i);
        r.last = std::max(r.last, i);
        if (i > r.before && i < selected.value) r.before = i;
        if (i < r.after && i > selected.value) r.after = i;
    }
    return r;
}
void Menu::give_text_of_selected() { assign_as_class(&selected_text, items.text_of(selected.value)); }
void Menu::rebuild(uint32_t a) {
    if (selected.value > -1 && selected.value < items.count) give_text_of_selected();
    font.look_for_asset();
    Component::rebuild(a);
}
void Menu::get_focus() {
    tried_too_far = 0;
    start_arrow_fades = end_arrow_fades = 0;
    if (selected.value == -1) scroll_offset.value = 0, selected.value = 0, last_selected = -1;
    const Range r = range();
    if (selected.value < r.first) selected.value = r.first;
    if (selected.value > r.last) selected.value = r.last;
    const auto show_arrow = [&](ReferenceProperty& arrow, bool on) {
        if (arrow.is_empty()) return;
        if (Component* const c = arrow.component()) {
            c->visible.value = on;
            set_opacity(c, 1);
        }
    };
    show_arrow(start_arrow, wraps.value || selected.value != r.first || !items.count);
    show_arrow(end_arrow, !wraps.value && selected.value != r.last && items.count);
    if (items.count) {
        last_selected = selected.value;
        give_text_of_selected();
    }
    on_get_focus.run_now();
}
void Menu::lose_focus() {
    if (hides_selection.value) for (ReferenceProperty* const arrow : {&start_arrow, &end_arrow}) if (Component* const c = arrow->component()) c->visible.value = 0;
    on_lost_focus.run_now();
}
void Menu::draw(const zge::Vector* at) {
    if (!items.count) return Component::draw(at);
    const float* const unit = application()->pixels_per_unit;
    if (selected.value < 0) selected.value = 0;
    own_width.value = own_height.value = 0;
    bool has_focus = false;
    for (const Ptr<Component>& p : application()->focus) has_focus |= p.get() == this;
    const auto fade = [&](float& left, ReferenceProperty& arrow) {
        constexpr float kStep = 0.2f;
        if (!(left > 0)) return;
        left -= kStep;
        if (0 > left) left = 0;
        set_opacity(arrow.component(), 1.0f - left);
    };
    fade(start_arrow_fades, start_arrow);
    fade(end_arrow_fades, end_arrow);

    const zge::Vector origin{unit[0] * at->x, unit[1] * at->y, unit[2] * at->z, 0};
    const float scale_x = scale.value.x, scale_y = scale.value.y;
    const auto height_of = [](addr f) { return float(guest::ref<uint8_t>(f)); };
    if (addr f = font.font(); f && visible_count.value > 0) {
        zge::Vector place = origin;
        const float line = height_of(f) * spacing.value;
        if (const Alignment a{uint32_t(alignment.value)}; a.down() == Alignment::End) place.y = origin.y - line * scale_y * float(visible_count.value) * unit[1];
        else if (a.down() == Alignment::Middle) place.y = origin.y - line * float(visible_count.value - 1) * scale_y * unit[1] * 0.5f;
        int32_t shown = 0;                                  // lines that are not hidden in front of the selected one
        for (int32_t i = 0; i < items.count && i != selected.value; ++i) shown += !is_hidden(items.text_of(i));
        const int32_t room = visible_count.value;
        if (shown >= scroll_offset.value + room) scroll_offset.value = shown - room + 1;
        if (shown > -1 && shown < scroll_offset.value) scroll_offset.value = shown;

        float widest = 0;
        const auto choose_font = [&] { font.look_for_asset(), f = font.font(); };
        const int32_t end = scroll_offset.value + room;
        for (int32_t i = scroll_offset.value; i < items.count && i < end; ++i) {
            const char* t = items.text_of(i);
            if (is_hidden(t)) continue;
            const world::Local<TextStyle> style;
            if (i == shown && (has_focus || !hides_selection.value)) {
                if (*t == '!') {
                    ++t;
                    const Colour c = disabled_colour.current();
                    style->colour = {uint8_t(c.red >> 1), uint8_t(c.green >> 1), uint8_t(c.blue >> 1), c.alpha};
                } else style->colour = selected_colour.current();
                selected_place.value.x = place.x - origin.x;
                selected_place.value.y = place.y - origin.y;
                selected_place.value.z = place.z - origin.z;
                if (on_item_focus.run_now()) choose_font();
            } else {
                if (on_item_unfocus.run_now()) choose_font();
                style->colour = colour.current();
            }
            style->x = place.x;
            style->y = place.y;
            style->z = place.z;
            style->scale[0] = unit[0] * scale.value.x;
            style->scale[1] = unit[1] * scale.value.y;
            style->scale[2] = unit[2] * scale.value.z;
            style->spacing = kLineSpacing;
            style->tracking = tracking.value;
            style->alignment = uint32_t(alignment.value);
            if (!f) continue;
            draw_text(guest::ptr<Font>(f), &*style, application()->expanded(t), nullptr);
            if (!horizontal.value) {
                if (const float w = style->width / unit[0]; w > widest) widest = w;
                place.y = unit[1] * spacing.value * height_of(f) * scale_y + place.y;
                own_height.value = height_of(f) * spacing.value * scale_y + own_height.value;
            } else {
                if (const float h = style->height / unit[1]; h > own_height.value) own_height.value = h;
                place.x = horizontal_spacing.value * unit[0] * scale_x + place.x;
                if (*t) own_width.value = horizontal_spacing.value * scale_x + own_width.value;
            }
        }
        if (!horizontal.value) {
            own_height.value = height_of(f) * spacing.value * float(visible_count.value);
            own_width.value = widest / scale_x;
        }
        if (on_item_unfocus.run_now() && !font.look_for_asset()) font.look_for_asset();
    }
    if (on_item_unfocus.run_now() && !font.look_for_asset()) font.look_for_asset();

    if (last_selected != selected.value) {
        const Range r = range();
        Component* const arrow = start_arrow.is_empty() ? nullptr : selected.value == r.first && !wraps.value ? start_arrow.component() : has_focus ? start_arrow.component() : nullptr;
        if (arrow) arrow->visible.value = !(selected.value == r.first && !wraps.value);
        if (selected.value == -1) selected_place.value.x = selected_place.value.y = selected_place.value.z = 10000;
        else {
            last_selected = selected.value;
            give_text_of_selected();
        }
    }
    Component::draw(at);
}
void Menu::take_input(uint32_t held, uint32_t changed) {
    const Input keys{held, changed};
    const Application& app = *application();
    if (!items.count) {
        if (keys.pressed(app.cancel_keys)) on_cancel.run_now() ? play_back(this) : play_refused(this);
        return;
    }
    const Range r = range();
    if (held & changed & (horizontal.value ? Up | Down : Left | Right)) on_change.run_now();

    const auto select = [&](int32_t line, float& fades) {
        selected.value = line;
        tried_too_far = 0;
        fades = 1;
        play_move(this);
        on_move.run_now();
    };
    const auto leave = [&](ScriptProperty& script) {
        if (script.run_now()) play_move(this);
        else if (!tried_too_far) {
            play_refused(this);
            tried_too_far = 1;
        }
    };
    const auto show_if_there = [](ReferenceProperty& arrow, bool on) {
        if (arrow.is_empty()) return;
        if (Component* const c = arrow.component()) c->visible.value = on;
    };
    if (keys.pressed(horizontal.value ? Left : Up)) {
        if (selected.value > r.first) {
            if (selected.value == r.last && !wraps.value) show_if_there(end_arrow, true);
            select(r.before, start_arrow_fades);
            show_if_there(start_arrow, r.before != r.first || wraps.value);
        } else if (wraps.value) select(r.last, start_arrow_fades);
        else leave(on_first_left);
    } else if (keys.pressed(horizontal.value ? Right : Down)) {
        if (selected.value < r.last) {
            select(r.after, end_arrow_fades);
            show_if_there(end_arrow, r.after != r.last || wraps.value);
        } else if (wraps.value) select(r.first, end_arrow_fades);
        else leave(on_last_left);
    }
    give_text_of_selected();
    const bool is_enabled = *selected_text.Slot::text() != '!';
    if (keys.pressed(app.accept_keys)) {
        if (!is_enabled) play_refused(this);
        else if (on_item_select.run_now()) play_accept(this);
    } else if (keys.pressed(app.cancel_keys)) on_cancel.run_now() ? play_back(this) : play_refused(this);
}
void MenuPlus::take_input(uint32_t held, uint32_t changed) {
    give_text_of_selected();
    const bool is_allowed = *selected_text.Slot::text() != '!' || allows_disabled.value;
    const Input keys{held, changed};
    const Application& app = *application();
    const bool across = horizontal.value != 0;
    if (keys.pressed(across ? Up : Left)) {
        if (is_allowed && on_left.run_now()) play_move(this);
        return;
    }
    if (keys.pressed(across ? Down : Right)) {
        if (is_allowed && on_right.run_now()) play_move(this);
        return;
    }
    const struct { uint32_t key; ScriptProperty& script; } others[] = {{app.option_keys, on_option_1}, {app.option_2_keys, on_option_2}, {app.start_keys, on_start}, {SelectKey, on_select}, {L1, on_l1}, {L2, on_l2},
        {L3, on_l3}, {R1, on_r1}, {R2, on_r2}, {R3, on_r3}};
    for (const auto& o : others) if (keys.pressed(o.key)) {
        if (is_allowed && o.script.run_now()) play_accept(this);
        return;
    }
    Menu::take_input(held, changed);
}

// ---- letters to choose from ----------------------------------------------------------------------------------------------------
int32_t Keyboard::all_letters(char (&to)[256]) const {
    std::strcpy(to, const_cast<Keyboard*>(this)->letters.Slot::text());
    auto n = int32_t(std::strlen(to));
    const auto add = [&](const BoolProperty& on, Special c) { if (on.value) to[n++] = char(c), to[n] = 0; };
    add(shows_space, Space);
    add(shows_delete, Delete);
    add(shows_cancel, Cancel);
    add(shows_end, Done);
    return n;
}
void Keyboard::rebuild(uint32_t a) {
    font.look_for_asset();
    Component::rebuild(a);
}
void Keyboard::draw(const zge::Vector* at) {
    const addr f = font.font();
    if (!f || per_row.value <= 0) return Component::draw(at);
    selected_place.value.x = float(selected.value % per_row.value) * across.value;
    const int32_t chosen_row = selected.value / per_row.value;
    selected_place.value.y = float(chosen_row) * down.value;
    selected_place.value.z = at->z;
    char all[256];
    all_letters(all);
    float x = across.value * 0.5f + at->x, y = at->y;
    int32_t row = 0, column = 0;
    bool told_focus = false;
    for (int32_t i = 0; all[i]; ++i, ++column) {
        if (column >= per_row.value) x = across.value * 0.5f + at->x, y = down.value + y, column = 0, ++row;
        const world::Local<TextStyle> style;
        if (i == selected.value) {
            if (on_item_focus.run_now()) told_focus = true;
            style->colour = selected_colour.current();
        } else {
            if (told_focus) on_item_unfocus.run_now();
            told_focus = false;
            style->colour = colour.current();
        }
        constexpr uint32_t kMiddle = 0x11;
        style->x = x, style->y = y, style->z = at->z; // not in pixels
        style->scale[0] = scale.value.x, style->scale[1] = scale.value.y, style->scale[2] = scale.value.z;
        style->spacing = kLineSpacing;
        style->alignment = kMiddle;
        const auto word_for_key = [&](const char* text, float narrower) {
            style->scale[0] *= narrower;
            style->tracking = -30;
            return application()->expanded(text);
        };
        const port::Temporary<std::array<char, 2>> letter;
        (*letter)[0] = all[i];
        const char* t = letter->data();
        switch (uint8_t(all[i])) {
            case Space: t = word_for_key(original::kSpaceKey, 0.7f); break;
            case Delete: t = word_for_key(original::kDeleteKey, 0.7f); break;
            case Cancel: t = word_for_key(original::kBackKey, 0.6f); break;
            case Done: t = word_for_key(original::kEndKey, 0.7f); break;
            default: break;
        }
        draw_text(guest::ptr<Font>(f), &*style, t, nullptr);
        x = across.value + x;
    }
    own_width.value = float(per_row.value) * across.value;
    own_height.value = (down.value + 1.0f) * float(row);
    if (told_focus) on_item_unfocus.run_now();
    Component::draw(at);
}
void Keyboard::take_input(uint32_t held, uint32_t changed) {
    const Input keys{held, changed};
    char all[256];
    const int32_t count = all_letters(all), wide = per_row.value, rows = (wide + count - 1) / wide;
    int32_t& s = selected.value;
    const auto moved = [&] {
        selected_place.value.x = float(s % wide) * across.value;
        const int32_t chosen_row = s / wide;
        selected_place.value.y = float(chosen_row) * down.value;
        selected_place.value.z = 0;
        on_change.run_now();
        play_move(this);
    };
    if (keys.pressed(Up)) {
        int32_t i = s;
        do {
            if (i >= wide) i -= wide;
            else for (i = (rows - 1) * wide + i % wide; i >= count;) i -= wide;
        } while (all[i] == ' ');
        s = i;
        moved();
    }
    if (keys.pressed(Down)) {
        int32_t i = s;
        do i = i + wide < count ? i + wide : i % wide;
        while (all[i] == ' ');
        s = i;
        moved();
    }
    if (keys.pressed(Left)) {
        do {
            --s;
            if (s % wide == wide - 1) for (s += wide; s >= count;) --s;
            if (s < 0) s = wide - 1;
        } while (all[s] == ' ');
        moved();
    }
    if (keys.pressed(Right)) {
        int32_t i = s;
        do {
            ++i;
            if (i % wide == 0) i -= wide;
            if (i >= count) i -= i % wide;
        } while (all[i] == ' ');
        s = i;
        moved();
    }

    const Application& app = *application();
    const auto length = [&] { return int32_t(std::strlen(text.Slot::text())); };
    const auto drop_last = [&] { const_cast<char*>(text.Slot::text())[length() - 1] = 0; };
    if (keys.pressed(app.option_keys) && has_delete_key.value) {
        if (length()) {
            drop_last();
            on_cancel.run_now();
            play_back(this);
        } else play_refused(this);
    }
    if (keys.pressed(app.accept_keys)) {
        struct Room { char letter[4]; char text[256]; };
        const port::Temporary<Room> room;
        room->letter[0] = all[s];
        assign_as_class(&selected_letter, room->letter);
        switch (uint8_t(all[s])) {
            case Done: if (on_ok.run_now()) play_accept(this); return;
            case Cancel: if (on_cancel.run_now()) play_back(this); return;
            case Delete:
                if (!length()) return play_refused(this);
                drop_last();
                on_select.run_now();
                return play_back(this);
            case Space: room->letter[0] = ' '; break;
            default: break;
        }
        if (const int32_t n = length()) {
            if (n >= most_letters.value) return play_refused(this);
            zge::append_text(zge::copy_text(room->text, text.Slot::text()), room->letter);
            assign_as_class(&text, room->text);
        } else assign_as_class(&text, room->letter);
        on_select.run_now();
        play_accept(this);
    } else if (keys.pressed(app.cancel_keys)) on_cancel.run_now() ? play_back(this) : play_refused(this);
}
} // namespace xmn::menus
