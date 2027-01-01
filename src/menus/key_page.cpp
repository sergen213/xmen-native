#include "menus/original_key_page.h"
#include "zge/picture_textures.h"
#include "zge/device.h"
#include "zge/memory.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace xmn::menus::keys {
namespace device = zge::device;
using input::platform_text;
namespace {
constexpr uint32_t kFormat = 0x144, kVerticesPerCell = 6;
int16_t low(uint32_t v) { return int16_t(v); }
int16_t high(uint32_t v) { return int16_t(v >> 16); }
template <class T> T* room() { return static_cast<T*>(zge::c_malloc(sizeof(T))); }
template <class... A> void tell(Item* i, Item::Method m, A... args) { port::virtual_call<void>(i, m, args...); }
struct PartOfPicture { float top, bottom; };                 // of the look of a cell
} // namespace

// ---- list of actions with their keys ----------------------------------------------------------------------------------------------------
ControlList* ControlList::construct(Window* w, uint32_t kind_, const char* picture_, const char* mouse, const char* pad1, const char* pad2, const char* pad3, const char* pad4) {
    Item::construct(w, kind_);
    table = original::kControlListTable;
    set = 0, only_cleared = 0, is_chosen_with_mouse = 0;
    title_alignment = key_alignment = 4, row_alignment = 3;
    title_colour = row_colour = key_colour = ~0u, none_colour = 0xffff0000;
    devices = zge::ptr_to(original::devices());
    zge::make_picture_texture_from_file(w->device, picture_, zge::PictureUse::AsStored, &picture);
    const char* const files[] = {mouse, pad1, pad2, pad3, pad4};
    for (uint32_t i = 0; i < 5; ++i) zge::make_picture_texture_from_file(w->device, files[i], zge::PictureUse::AsStored, &device_pictures[i]);
    vertex_room = 160;
    device::create_vertex_buffer(uint32_t(vertex_room) * sizeof(Vertex), kFormat, &corners);
    bar = {};
    margin = int32_t(x87(w->scale_x) + w->scale_x);
    chosen_row = chosen_column = -1;
    first = count = 0, rows = {}, columns = 2, vertex_count = 0;
    set_titles("Action", "Primary", "Secondary", "Tertiary");
    title_height = int32_t(x87(w->scale_y) * 20.0f);
    row_height = int32_t(x87(w->scale_y) * 16.0f);
    parts[0] = 0.7f, parts[1] = parts[2] = parts[3] = 0.1f;
    build();
    pad_row = pad_column = 0;
    return this;
}
void ControlList::clear_rows() {
    for (Row* r = rows.get(); r;) {
        Row* const next = r->next.get();
        zge::c_free(r);
        r = next;
    }
}
void ControlList::destruct() {
    table = original::kControlListTable;
    clear_rows();
    for (addr& p : device_pictures) {
        if (p) device::release(p);
        p = 0;
    }
    Item::destruct();
}
void ControlList::add(int32_t number, int32_t needed, const char* name) {
    auto* const r = room<Row>();
    *r = {};
    r->number = number, r->needed = needed;
    std::strcpy(r->text, name);
    ++count;
    Ptr<Row>* place = &rows;
    while (*place) place = &(*place)->next;
    *place = zge::ptr_to(r);
}
ControlList::Row* ControlList::row_with(int32_t number) const {
    Row* r = rows.get();
    while (r && r->number != number) r = r->next.get();
    return r;
}
ControlList::Row* ControlList::row_that_waits() const {
    if (chosen_column < 0) return nullptr;
    Row* r = rows.get();
    for (int32_t i = 0; r && i != chosen_row; ++i) r = r->next.get();
    return r;
}
void ControlList::set_actions(const input::Action* actions, int32_t count_) {
    clear_rows();
    count = 0, rows = {};
    for (const input::Action& a : std::span(actions, size_t(std::max(count_, 0)))) {
        add(a.row, a.needed_row, a.name);
        Row* const r = row_with(a.row);
        for (uint32_t s = 0; s < kSets; ++s)
            for (uint32_t k = 0; k < 2; ++k) r->places[s][k].device = a.keys[s][k].device, r->places[s][k].code = uint32_t(int32_t(a.keys[s][k].code)), r->places[s][k].is_fixed = a.is_fixed[s][k];
    }
}
void ControlList::store(input::Action* to) const {
    for (const Row* r = rows.get(); r; r = r->next.get(), ++to)
        for (uint32_t s = 0; s < kSets; ++s)
            for (uint32_t k = 0; k < 2; ++k) to->keys[s][k] = {int16_t(r->places[s][k].code), uint16_t(r->places[s][k].device)};
}
void ControlList::set_text_of(int32_t row, const char* t) {
    if (Row* const r = row_with(row); r && t && *t) std::strcpy(r->text, t);
}
void ControlList::set_titles(const char* action, const char* first_, const char* second, const char* third) {
    const char* const all[] = {action, first_, second, third};
    for (uint32_t i = 0; i < 4; ++i) std::strcpy(titles[i], all[i]);
}
void ControlList::set_columns(uint32_t n) {
    if (int32_t(n) < 1 || int32_t(n) > int32_t(kPlaces)) return;
    columns = int32_t(n);
    keys::tell(this, Build);
}
void ControlList::set_heights(int32_t title, int32_t row) {
    title_height = int32_t(x87(title) * window->scale_y);
    row_height = int32_t(x87(row) * window->scale_y);
}

// ---- which key belongs to what ----------------------------------------------------------------------------------------------------------
bool ControlList::is_fixed(uint32_t key) const {
    for (const Row* r = rows.get(); r; r = r->next.get())
        for (const auto& s : r->places)
            for (const Place& p : s)
                if (p.is_fixed && p.device == input::Keyboard && p.code == key) return true;
    return false;
}
void ControlList::forget(uint32_t device, uint32_t code) {
    for (Row* r = rows.get(); r; r = r->next.get())
        for (auto& s : r->places)
            for (Place& p : s)
                if (p.device == device && p.code == code) p.device = 0, p.code = kNone;
}
void ControlList::forget_set(int32_t set_, uint32_t device) {
    for (Row* r = rows.get(); r; r = r->next.get())
        for (Place& p : r->places[set_])
            if (p.device == device) p.device = 0, p.code = kNone;
}
void ControlList::forget_other_sets(uint32_t device) {
    for (int32_t s = 0; s < int32_t(kSets); ++s)
        if (s != set) forget_set(s, device);
}
void ControlList::give(Row* r, uint32_t device, uint32_t code) {
    forget(device, code);
    Place& p = r->place(set, chosen_column);
    p.device = device, p.code = code;
}
void ControlList::give_direction(Row* r, uint32_t device, uint32_t code) {
    give(r, device, code);
    const uint32_t opposite = (code - 1) % 2 ? code - 1 : code + 1;
    if (!r->needed) return;
    if (Row* const other = row_with(r->needed)) give(other, device, opposite);
}
void ControlList::end_choice() {
    chosen_row = chosen_column = -1;
    is_chosen_with_mouse = 0;
    keys::tell(this, Build);
    store(actions_of_page());
}
void ControlList::listen() {
    Row* const r = row_that_waits();
    if (!r) return;
    constexpr uint32_t kKeys = 0xed, kEscape = 1, kPads = 4;
    constexpr uint32_t kPause = 200;
    input::Devices& d = *devices;
    bool found = false;
    for (uint32_t key = 0; key < kKeys && !found; ++key) {
        if (!d.is_down(key)) continue;
        if (key != kEscape && !is_fixed(key) && !input::is_key_without_name(key)) give(r, input::Keyboard, key);
        end_choice();
        wait(kPause);
        found = true;
    }
    for (uint32_t button = input::RightButton; button <= input::MiddleButton + 5 && !found; ++button) {
        if (d.mouse_value(button, 0) == 0) continue;
        give(r, input::Mouse, button);
        end_choice();
        forget_other_sets(input::Mouse);
        break;
    }
    // A button of the mouse does not end the search: with the wheel in the same step the original writes in front of the first place.
    for (uint32_t wheel = input::WheelUp; wheel <= input::WheelDown && !found; ++wheel) {
        if (d.mouse_value(wheel, 0) == 0) continue;
        give_direction(r, input::Mouse, wheel);
        end_choice();
        forget_other_sets(input::Mouse);
        break;
    }
    for (uint32_t pad = 0; pad < kPads && pad < d.pad_count() && !found; ++pad) {
        const uint32_t device = input::FirstPad + pad;
        const auto moved = [&](uint32_t code, double least) {
            const auto now = float(d.pad_value(pad, code));
            const x87 before = d.pad_value_before(pad, code);
            return now != 0 && std::fabs(now - before) > least;
        };
        for (uint32_t code = input::FirstAxis; code <= input::LastDirection && !found; ++code) {
            if (!moved(code, 0.15)) continue;
            give_direction(r, device, code);
            wait(kPause);
            end_choice();
            found = true;
        }
        for (uint32_t code = input::FirstButton; code <= input::LastButton && !found; ++code) {
            if (!moved(code, 0.5)) continue;
            give(r, device, code);
            wait(kPause);
            end_choice();
            found = true;
        }
        if (found) forget_other_sets(device);
    }
}

// ---- where the player is ----------------------------------------------------------------------------------------------------------------
void ControlList::cell_at(int32_t x, int32_t y, int32_t* row, int32_t* column) const {
    *row = *column = -1;
    if (y <= title_height) return;
    const int32_t r = (y - title_height) / row_height + first;
    if (r > count) return;
    *row = r;
    const int32_t width = area.right - area.left + 1;
    for (int32_t i = 0; i < 4; ++i) {
        const auto w = int32_t(x87(width) * parts[i]);
        if (x <= w) {
            if (i) *column = i - 1;
            return;
        }
        x -= w;
    }
}
void ControlList::choose(int32_t row, int32_t column) {
    original::focus_is_new() = original::pad_has_focus() = 1;
    Row* r = rows.get();
    for (int32_t i = 0; r && i != row; ++i) r = r->next.get();
    if (!r || r->place(set, column).is_fixed) {
        end_choice();
        return;
    }
    chosen_row = row, chosen_column = column;
    keys::tell(this, Build);
}
void ControlList::go_to(int32_t row, int32_t column, int32_t moved_by_bar) {
    row = row >= count ? count - 1 : std::max(row, 0);
    column = column > columns - 1 ? columns - 1 : std::max(column, 0);
    const int32_t before = first;
    pad_row = row, pad_column = column;
    if (!is_chosen_with_mouse) {
        const int32_t n = shown(), middle = row - n / 2, last = count - n;
        first = middle > last ? last : std::max(middle, 0);
        if (bar && first - before != moved_by_bar) bar->set_position(float(x87(first - before) * bar->step + bar->position));
    }
    keys::tell(this, Build);
}
void ControlList::set_bar(ScrollBar* b) {
    bar = zge::ptr_to(b);
    b->callback = {original::kBarMoved};
    b->context = {guest::to_guest(this)};
    keys::tell(this, Build);
}
void ControlList::update_bar() {
    const int32_t n = shown();
    ScrollBar* const b = bar.get();
    if (!b || count <= 0) return;
    float part = float(x87(n) / count);
    if (part > 1) part = 1;
    b->set_part(part);
    const auto rest = float(x87(1.0f) - part);
    b->step = float(rest / x87(count - n));
    b->page = float(rest / x87(count - n) * 3.0f);
}
void bar_moved(Item* bar, uint32_t, void* context) {
    auto* const list = static_cast<ControlList*>(context);
    const x87 place = x87(static_cast<const ScrollBar*>(bar)->position) * list->count;
    const auto row = int32_t(place < 0 ? place - 0.5f : place + 0.5f);
    if (row >= list->count || row < 0) return;
    list->first = row;
    tell(list, Item::Build);
}
bool ControlList::hear(uint32_t message, uint32_t keys, uint32_t place) {
    if (message == MouseWheel) {
        if (row_that_waits()) return false;
        const int32_t turned = high(keys);
        if (bar && turned) bar->set_position(float(bar->pages(-turned)));
        return true;
    }
    if (message != LeftDown) return false;
    if (Row* const r = row_that_waits()) {
        give(r, input::Mouse, input::LeftButton);
        end_choice();
        forget_other_sets(input::Mouse);
        return true;
    }
    int32_t row, column;
    cell_at(low(place), high(place), &row, &column);
    if (row >= 0 && column >= 0) {
        is_chosen_with_mouse = 1;
        go_to(row, column, 0);
        choose(row, column);
    }
    return true;
}

// ---- drawing ----------------------------------------------------------------------------------------------------------------------------
void ControlList::build() {
    const int32_t n = shown(), rest = count - first;
    if (const int32_t needed = (n + 1) * (columns + 1) * int32_t(kVerticesPerCell); vertex_room < needed) {
        if (corners) device::release(corners);
        vertex_room = needed;
        device::create_vertex_buffer(uint32_t(needed) * sizeof(Vertex), kFormat, &corners);
    }
    auto* const start = static_cast<Vertex*>(device::lock(corners, 0, uint32_t((n + 1) * (columns + 1)) * kVerticesPerCell * sizeof(Vertex)));
    Vertex* to = start;
    int32_t widths[4];
    for (uint32_t i = 0; i < 4; ++i) widths[i] = int32_t(x87(area.right - area.left + 1) * parts[i]);
    const auto cell = [&to](int32_t x, int32_t y, int32_t width, int32_t height, PartOfPicture p) { // two triangles
        const float left = float(x), right = float(x + width - 1), top = float(y), bottom = float(y + height - 1);
        const Vertex c[] = {{left, top, 0.2f, 1, ~0u, 0, p.top}, {left, bottom, 0.2f, 1, ~0u, 0, p.bottom}, {right, top, 0.2f, 1, ~0u, 1, p.top}, {right, bottom, 0.2f, 1, ~0u, 1, p.bottom}};
        for (const uint32_t i : {0, 1, 2, 1, 2, 3}) {
            *to = c[i];
            place_on_screen(*to++);
        }
    };
    constexpr PartOfPicture kTitle{0.25f, 0.5f}, kWaiting{0.75f, 1}, kFixed{0, 0.25f}, kUnderPad{0.5f, 0.75f}, kUsual{0, 0.25f};
    int32_t x = area.left, y = area.top;
    for (int32_t c = 0; c <= columns; x += widths[c++]) cell(x, y, widths[c], title_height, kTitle);
    y += title_height;
    Row* r = rows.get();
    for (int32_t i = 0; i < first; ++i) r = r->next.get();
    for (int32_t i = 0; i < n && i < rest; ++i, y += row_height, r = r->next.get()) {
        x = area.left;
        for (int32_t c = 0; c <= columns; x += widths[c++])
            cell(x, y, widths[c], row_height, i + first == chosen_row && c == chosen_column + 1 ? kWaiting : r->place(set, c - 1).is_fixed ? kFixed
                : i + first == pad_row && c == pad_column + 1 && original::pad_has_focus() ? kUnderPad : kUsual);
    }
    vertex_count = int32_t(to - start);
    device::unlock(corners);
    update_bar();
}
void ControlList::draw() {
    use_picture(picture, true, false);
    device::use_vertices(corners, sizeof(Vertex));
    constexpr uint32_t kTriangles = 4;
    device::draw_vertices(kTriangles, 0, uint32_t(vertex_count / 3));
    const int32_t rest = count - first;
    int32_t widths[4];
    for (uint32_t i = 0; i < 4; ++i) widths[i] = int32_t(x87(area.right - area.left + 1) * parts[i]);
    constexpr float kLarger = 1.4f;
    int32_t x = area.left, y = area.top;
    for (int32_t c = 0; c <= columns; x += widths[c++])
        draw_text_in(titles[c], {x, y, x + widths[c] - 1, y + title_height - 1}, title_colour, title_alignment, {float(x87(scale.x) * kLarger), float(x87(scale.y) * kLarger)});
    y += title_height;
    const Row* r = rows.get();
    for (int32_t i = 0; i < first; ++i) r = r->next.get();
    const int32_t n = shown();
    for (int32_t i = 0; i < n && i < rest; ++i, y += row_height, r = r->next.get()) {
        x = area.left;
        for (int32_t c = 0; c <= columns; x += widths[c++]) {
            Area a{x + margin, y + margin, widths[c] - margin + x - 1, y - margin + row_height - 1};
            if (!c) {
                draw_text_in(r->text, a, row_colour, row_alignment, scale);
                continue;
            }
            if (first + i == chosen_row && c == chosen_column + 1) {
                draw_text_in(original::kWaitsForKey, a, key_colour, key_alignment, scale);
                continue;
            }
            const Place& p = r->places[set][c - 1];
            const char* const name = devices->name_of(p.device, p.code);
            if (!name || !*name) {
                draw_text_in(platform_text("NONE"), a, none_colour, key_alignment, scale);
                continue;
            }
            if (p.device != input::Keyboard) {              // a picture of the device in front of the name
                const int32_t left = a.left - int32_t(x87(a.right - a.left) * -0.1f), right = left - a.top + a.bottom;
                if (p.device >= input::Mouse && p.device - input::Mouse < std::size(device_pictures)) window->draw_picture(device_pictures[p.device - input::Mouse], {left, a.top, right, a.bottom}, 0.2f);
                a.left = margin + right;
            }
            draw_text_in(name, a, key_colour, key_alignment, scale);
        }
    }
}

// ---- the whole page ---------------------------------------------------------------------------------------------------------------------
KeyMenu* KeyMenu::construct() {
    table = original::kKeyMenuTable;
    window = {}, owned = {}, is_over = 0;
    return this;
}
void KeyMenu::remove() {
    if (Window* const w = window.get()) {
        original::destruct_font(w->font);
        w->destruct();
        zge::c_free(w);
    }
    window = {};
    if (void* const p = owned.get()) port::virtual_call<void>(p, 0, 1u);
    owned = {};
}
void KeyMenu::destruct() {
    table = original::kKeyMenuTable;
    remove();
}
void KeyMenu::run() {
    port::virtual_call<void>(this, Method2);
    while (!is_over && show()) {}
    port::virtual_call<void>(this, Close);
}
void KeyMenu::fill() {
    const int32_t before = list->count, now = action_count_of_page();
    list->set_actions(actions_of_page(), now);
    for (const input::Action& a : std::span(actions_of_page(), size_t(now))) list->set_text_of(a.row, platform_text(a.name));
    list->go_to(list->pad_row, list->pad_column, now - before);
}
void KeyMenu::close() {
    list->store(actions_of_page());
    original::key_page_is_open() = 0;
}
void KeyMenu::open(uint8_t in_mission) {
    if (Window* const w = window.get()) {
        original::destruct_font(w->font);
        w->destruct();
        zge::c_free(w);
    }
    window = zge::ptr_to(room<Window>()->construct(original::window(), original::device()));
    const int32_t across = original::window_width(), down = original::window_height();
    const auto of_width = [across](float part) { return int32_t(x87(across) * part); };
    const auto of_height = [down](float part) { return int32_t(x87(down) * part); };

    auto* const usual = room<Button>()->construct(window.get(), 0, "IGUI\\Igbutton.png");
    const int32_t width = across / 3;
    tell(usual, Item::Place, across / 2 - width / 2, of_height(in_mission ? 0.82f : 0.835f), width, down / 20);
    tell(usual, Item::SetText, platform_text("BX_DEFAULT"));
    constexpr uint32_t kCentre = 4;
    tell(usual, Item::SetAlignment, kCentre);
    tell(usual, Item::SetColour, 0xff9db7d2u);
    usual->callback = {original::kButtonClicked};
    usual->context = {guest::to_guest(list.get())};

    const int32_t left = of_width(0.08f), top = of_height(in_mission ? 0.37f : 0.32f), list_width = of_width(0.815f), list_height = of_height(0.463f);
    list = zge::ptr_to(room<ControlList>()->construct(window.get(), 0xe, "IGUI\\controllist.png", "IGUI\\mouse.png", "IGUI\\joy1.png", "IGUI\\joy2.png", "IGUI\\joy3.png", "IGUI\\joy4.png"));
    ControlList& l = *list;
    l.set_columns(2);
    l.set_titles(platform_text("ACTIONS"), platform_text("PRIMARY"), platform_text("SECONDARY"), "");
    l.parts[0] = 0.4f, l.parts[1] = l.parts[2] = 0.3f, l.parts[3] = 0;
    l.set_heights(of_height(0.08f), of_height(0.064f));
    tell(&l, Item::Place, left, top, list_width, list_height);
    l.title_colour = l.row_colour = l.key_colour = 0xffb3b5b9, l.none_colour = 0xffff0000;
    fill();
    auto* const bar = room<ScrollBar>()->construct(window.get(), 0xf, "IGUI\\scrollbar.png");
    tell(bar, Item::Place, list_width + left, top, int32_t(x87(list_width) * 0.025f), list_height);
    l.set_bar(bar);
    l.devices->name_mouse(platform_text("BX_MOUSE_LEFT"), platform_text("BX_MOUSE_RIGHT"), platform_text("BX_MOUSE_MIDDLE"), platform_text("BX_MOUSE_BUTTON"), platform_text("BX_MOUSE_AXIS"),
        platform_text("BX_MOUSE_WHEELUP"), platform_text("BX_MOUSE_WHEELDOWN"));
    l.devices->name_pads(platform_text("BX_AXIS"), platform_text("BX_POV"), platform_text("BX_BUTTON"));
    name_keys();
    l.choose(-1, -1);
}
void KeyMenu::name_keys() {
    constexpr struct { uint8_t key; const char* text; } kNames[] = {{0x01, "ESC_KEY"}, {0x0e, "BACKSPACE_KEY"}, {0x0f, "TAB_KEY"}, {0x1c, "RETURN_KEY"}, {0x9d, "RCTRL_KEY"}, {0x1d, "LCTRL_KEY"},
        {0x2a, "LSHIFT_KEY"}, {0x36, "RSHIFT_KEY"}, {0x39, "SPACE_KEY"}, {0x3a, "CAPSLOCK_KEY"}, {0x46, "SCROLLLOCK_KEY"}, {0x38, "LALT_KEY"}, {0xb8, "RALT_KEY"}, {0xc5, "PAUSE_KEY"}, {0xc7, "HOME_KEY"},
        {0xc9, "PAGEUP_KEY"}, {0xd1, "PAGEDOWN_KEY"}, {0xc8, "UP_KEY"}, {0xcb, "LEFT_KEY"}, {0xd0, "DOWN_KEY"}, {0xcd, "RIGHT_KEY"}, {0xd3, "DELETE_KEY"}, {0xd2, "INSERT_KEY"}, {0xcf, "END_KEY"},
        {0xb3, "KPCOMMA_KEY"}, {0x53, "KPDOT_KEY"}, {0x9c, "KPENTER_KEY"}, {0x45, "NUMLOCK_KEY"}, {0xb5, "KPSLASH_KEY"}, {0x4a, "KPMINUS_KEY"}, {0x4e, "KPPLUS_KEY"}, {0x37, "KPMUL_KEY"}, {0x52, "KP0_KEY"},
        {0x4f, "KP1_KEY"}, {0x50, "KP2_KEY"}, {0x51, "KP3_KEY"}, {0x4b, "KP4_KEY"}, {0x4c, "KP5_KEY"}, {0x4d, "KP6_KEY"}, {0x47, "KP7_KEY"}, {0x48, "KP8_KEY"}, {0x49, "KP9_KEY"}, {0x3b, "F1"}, {0x3c, "F2"},
        {0x3d, "F3"}, {0x3e, "F4"}, {0x3f, "F5"}, {0x40, "F6"}, {0x41, "F7"}, {0x42, "F8"}, {0x43, "F9"}, {0x44, "F10"}, {0x57, "F11"}, {0x58, "F12"}, {0x64, "F13"}, {0x65, "F14"}, {0x66, "F15"}};
    for (const auto& n : kNames) list->devices->name_key(n.key, platform_text(n.text));
}
void button_clicked(Item*, uint32_t event, void*) {         // the usual keys again
    if (event != Clicked) return;
    const uint32_t page = original::key_page_is_open();
    input::copy_actions(actions_of_page(), input::default_actions(page), uint32_t(action_count_of_page()) - input::kShared);
    original::key_menu().fill();
}
void open_page(uint8_t in_mission) {
    auto& page = original::key_page_controls();
    page.kept = original::devices()->controls[0];
    original::devices()->use(0, page.of_page.get());
    original::key_menu().open(in_mission);
}
void leave_page() {
    original::key_page_is_open() = 0;
    original::devices()->use(0, original::key_page_controls().kept.get());
    original::is_over_key_page() = 0;
}
void wait(uint32_t milliseconds) {
    original::KeyPageTimes& t = original::key_page_times();
    t.waits_from = original::call_windows<uint32_t>(original::kTicks);
    t.waits = milliseconds;
}
bool waits() {
    const original::KeyPageTimes& t = original::key_page_times();
    return original::call_windows<uint32_t>(original::kTicks) < t.waits_from + t.waits;
}
bool was_just_closed() { return original::call_windows<uint32_t>(original::kTicks) < original::key_page_times().closed + 500; }
void note_closed() { original::key_page_times().closed = original::call_windows<uint32_t>(original::kTicks); }
input::Action* actions_of_page() {
    switch (input::KeyPageOf(original::key_page_is_open())) {
    case input::KeyPageOf::Iceman: return original::actions_of_iceman();
    case input::KeyPageOf::Nightcrawler: return original::actions_of_nightcrawler();
    case input::KeyPageOf::Wolverine: return original::actions_of_wolverine();
    default: return nullptr;
    }
}
int32_t action_count_of_page() {
    using namespace input;
    switch (KeyPageOf(original::key_page_is_open())) {
    case KeyPageOf::Iceman: return kShared + kIcemans;
    case KeyPageOf::Nightcrawler: return kShared + kNightcrawlers;
    case KeyPageOf::Wolverine: return kShared + kWolverines;
    default: return 0;
    }
}
} // namespace xmn::menus::keys
