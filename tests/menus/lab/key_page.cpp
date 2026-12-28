// The page for keys without a window and without a graphics card: the device and its buffers are objects in the memory of the game that note
// every call. Mouse, keys and pads come as messages and as states of the devices.
#include "lab.h"
#include "menus/original_key_page.h"
#include <array>
#include <cstring>
#include <string>

using namespace xmn;
using namespace xmn::menus;
using namespace xmn::menus::keys;
namespace own = xmn::menus::keys::original;

// ---- functions of the objects, 32-bit code. An object: 0 table, 4 count of notes, 8 what Lock and CreateVertexBuffer give, 10 notes[4096].
asm(R"(
.pushsection .rodata
.code32
.globl page_code, page_code_end
page_code:
.macro keep value
    movl 4(%eax), %ecx
    andl $4095, %ecx
    movl \value, 0x10(%eax,%ecx,4)
    incl 4(%eax)
.endm
.macro tells name, slot, count
.globl page_\name
page_\name:
    movl 4(%esp), %eax
    keep $\slot
    .set at, 8
    .rept \count
    movl at(%esp), %edx
    keep %edx
    .set at, at+4
    .endr
    xorl %eax, %eax
    ret $4+4*\count
.endm
tells simple, 1000, 0
tells begin, 41, 0
tells end, 42, 0
tells state, 57, 2
tells texture, 65, 2
tells stage, 67, 3
tells sampler, 69, 3
tells draw, 81, 3
tells format, 89, 1
tells stream, 100, 4
tells shader, 107, 1
.globl page_strip
page_strip:                           # DrawPrimitiveUP: 28 numbers
    movl 4(%esp), %eax
    movl 16(%esp), %edx
    pushl %ebx
    pushl %esi
    movl $28, %esi
1:  movl (%edx), %ebx
    keep %ebx
    addl $4, %edx
    decl %esi
    jnz 1b
    popl %esi
    popl %ebx
    xorl %eax, %eax
    ret $20
.globl page_create
page_create:                          # CreateVertexBuffer: always the same one
    movl 4(%esp), %eax
    movl 8(%esp), %edx
    keep %edx
    movl 24(%esp), %edx
    movl 8(%eax), %ecx
    movl %ecx, (%edx)
    xorl %eax, %eax
    ret $28
.globl page_lock
page_lock:
    movl 4(%esp), %eax
    movl 12(%esp), %edx
    keep %edx
    movl 16(%esp), %edx
    movl 8(%eax), %ecx
    movl %ecx, (%edx)
    xorl %eax, %eax
    ret $20
.globl page_desc
page_desc:                            # GetDesc: only the size, for the comparison of device calls
    movl 8(%esp), %edx
    movl $0x4000, 16(%edx)
    xorl %eax, %eax
    ret $8
.globl page_text
page_text:                            # draw_text of the window, thiscall: letters, place, colour, alignment, scale
    movl 8(%ecx), %eax
    movl 4(%esp), %edx
    testl %edx, %edx
    jz 1f
    movl (%edx), %edx
1:  keep %edx
    .set at, 8
    .rept 8
    movl at(%esp), %edx
    keep %edx
    .set at, at+4
    .endr
    ret $36
page_code_end:
.code64
.popsection
)");
#define PAGE_CODE(name) extern "C" const uint8_t page_##name[];
PAGE_CODE(code) PAGE_CODE(code_end) PAGE_CODE(simple) PAGE_CODE(begin) PAGE_CODE(end) PAGE_CODE(state) PAGE_CODE(texture) PAGE_CODE(stage) PAGE_CODE(sampler) PAGE_CODE(draw) PAGE_CODE(format)
PAGE_CODE(stream) PAGE_CODE(shader) PAGE_CODE(strip) PAGE_CODE(create) PAGE_CODE(lock) PAGE_CODE(desc) PAGE_CODE(text)
#undef PAGE_CODE

namespace {
FILE* out;
addr code;
template <class T> T* room(uint32_t n = 1) { return static_cast<T*>(std::memset(static_cast<void*>(zge::original::c_malloc(uint32_t(sizeof(T)) * n)), 0, sizeof(T) * n)); }
char* text(const std::string& s) { return std::strcpy(room<char>(uint32_t(s.size()) + 1), s.c_str()); }
addr place(const uint8_t* label) { return code + addr(label - page_code); }
struct Noting { addr table; uint32_t count; addr gives, unknown_0c; uint32_t notes[4096]; };
Noting *card, *vertices[8];
uint8_t* memory[8];
constexpr uint32_t kBuffer = 0x4000;

template <class R, class... A> R tell(const char* name, A... a) { return port::Original<R(A...)>::call(menu_lab::at(std::string("keys::") + name), port::Convention::Thiscall, a...); }
template <class R, class... A> R call(const char* name, A... a) { return port::Original<R(A...)>::call(menu_lab::at(std::string("keys::") + name), port::Convention::Cdecl, a...); }
uint32_t sum(const void* p, size_t bytes) { uint32_t h = 2166136261u; for (size_t i = 0; i < bytes; ++i) h = (h ^ static_cast<const uint8_t*>(p)[i]) * 16777619u; return h; }
Noting* object(std::initializer_list<std::pair<uint32_t, const uint8_t*>> functions) {
    auto* const table = room<addr>(128);
    for (const auto& [slot, label] : functions) table[slot] = place(label);
    auto* const f = room<Noting>();
    f->table = guest::to_guest(table);
    return f;
}
void make_card() {
    card = object({{26, page_create}, {41, page_begin}, {42, page_end}, {57, page_state}, {65, page_texture}, {67, page_stage}, {69, page_sampler}, {81, page_draw}, {83, page_strip}, {89, page_format},
        {100, page_stream}, {107, page_shader}});
    for (int i = 0; i < 8; ++i) {
        vertices[i] = object({{2, page_simple}, {11, page_lock}, {12, page_simple}, {13, page_desc}});
        memory[i] = room<uint8_t>(kBuffer);
        vertices[i]->gives = guest::to_guest(memory[i]);
    }
    card->gives = guest::to_guest(vertices[7]);
}
addr buffer(int i) { return guest::to_guest(vertices[i]); }
struct Page { Window* window; keys::Button* button; ControlList* list; ScrollBar* bar; Pointer* pointer; };
void show(const char* what, const Page& p) {
    std::fprintf(out, "%s: card %u %x", what, card->count, sum(card->notes, sizeof card->notes));
    for (int i = 0; i < 8; ++i) std::fprintf(out, " %u/%x", vertices[i]->count, sum(memory[i], kBuffer));
    const ControlList& l = *p.list;
    std::fprintf(out, "\n  list %d %d first %d of %d pad %d %d vertices %d/%d mouse %d kinds", l.chosen_row, l.chosen_column, l.first, l.count, l.pad_row, l.pad_column, l.vertex_count, l.vertex_room,
        l.is_chosen_with_mouse);
    for (const ControlList::Row* r = l.rows.get(); r; r = r->next.get()) std::fprintf(out, " %s:%x", r->text, sum(r->places, sizeof r->places));
    std::fprintf(out, "\n  bar %.9g %.9g %d step %.9g %.9g time %.9g held %d %d %d button %d %d %d captured %d closed %d focus %d %d over %d leaves %d\n", double(p.bar->position), double(p.bar->part), p.bar->arrow,
        double(p.bar->step), double(p.bar->page), double(p.bar->time), p.bar->held_at, p.bar->up_is_held, p.bar->down_is_held, p.button->is_under_mouse, p.button->is_pressed, p.button->is_lit,
        p.window->captured ? int(p.window->captured->kind) : -1, p.window->is_closed, own::pad_has_focus(), own::focus_is_new(), own::is_over_key_page(), own::leaves_page());
}
Page make() {
    Page p{};
    p.window = room<Window>();
    tell<Window*>("Window::construct_base", p.window, addr(0x77), guest::to_guest(card));
    auto* const table = room<addr>(4);                      // texts are noted, not drawn
    table[0] = place(page_text);
    p.window->table = guest::to_guest(table);
    p.window->x = 3, p.window->y = -2, p.window->scale_x = 1.25f;
    const auto finish = [&p](Item* i, uint32_t kind, addr of) {
        tell<Item*>("Item::construct", i, p.window, kind);
        i->table = of;
        i->picture = 0x1000 + kind;
    };
    p.button = room<keys::Button>();
    finish(p.button, 0, own::kButtonTable);
    p.button->corners = buffer(0), p.button->corners_of_light = buffer(1);
    p.list = room<ControlList>();
    finish(p.list, 0xe, own::kControlListTable);
    ControlList& l = *p.list;
    l.corners = buffer(2), l.vertex_room = 160, l.columns = 2, l.chosen_row = l.chosen_column = -1, l.margin = 2;
    l.title_alignment = l.key_alignment = 4, l.row_alignment = 3, l.none_colour = 0xffff0000;
    l.devices = zge::ptr_to(own::devices());
    for (uint32_t i = 0; i < 5; ++i) l.device_pictures[i] = 0x2000 + i;
    tell<void>("ControlList::set_titles", p.list, text("Act"), text("One"), text("Two"), text(""));
    tell<void>("ControlList::set_parts", p.list, 0.4f, 0.3f, 0.3f, 0.0f);
    tell<void>("ControlList::set_colours", p.list, 1u, 2u, 3u, 4u);
    tell<void>("ControlList::set_heights", p.list, 38, 30);
    p.bar = room<ScrollBar>();
    finish(p.bar, 0xf, own::kScrollBarTable);
    ScrollBar& b = *p.bar;
    b.corners = buffer(3), b.corners_of_thumb = buffer(4), b.corners_of_up = buffer(5), b.corners_of_down = buffer(6);
    b.picture_width = 32, b.picture_height = 40, b.held_at = -1;
    tell<void>("ScrollBar::set_part", p.bar, 0.25f), tell<void>("ScrollBar::set_step", p.bar, 0.1f), tell<void>("ScrollBar::set_page", p.bar, 0.3f);
    p.pointer = room<Pointer>();
    p.pointer->table = own::kPointerTable, p.pointer->window = zge::ptr_to(p.window), p.pointer->corners = buffer(7);
    tell<void>("Pointer::set_picture", p.pointer, addr(0x3000));
    p.window->pointer = zge::ptr_to(p.pointer);
    own::key_menu().window = zge::ptr_to(p.window), own::key_menu().list = zge::ptr_to(p.list);
    show("made", p);
    tell<void>("Item::place", p.button, 100, 400, 200, 24);
    tell<void>("Item::place", p.list, 50, 150, 500, 220);
    tell<void>("Item::place", p.bar, 560, 150, 16, 220);
    tell<void>("Pointer::place", p.pointer, 30, 40, 32, 32);
    tell<void>("ControlList::set_bar", p.list, p.bar);
    tell<void>("Item::set_callback", p.button, own::kButtonClicked, static_cast<void*>(p.list));
    tell<void>("Item::set_text", p.button, text("usual")), tell<void>("Item::set_text", p.bar, text("")), tell<void>("Item::set_text", p.bar, static_cast<char*>(nullptr));
    show("placed", p);
    return p;
}
uint32_t together(int32_t x, int32_t y) { return uint32_t(y) << 16 | uint16_t(x); }
void press_keys(const Page& p) {
    input::Devices& d = *own::devices();
    const auto keep_keys = std::to_array(d.keys_now);
    const auto forget = [&d] { std::memset(d.keys_now, 0, sizeof d.keys_now), d.mouse_now = {}; };
    const auto listen = [&p](const char* what) {
        tell<void>("ControlList::listen", p.list);
        show(what, p);
    };
    const input::MouseState keep_mouse = d.mouse_now;
    forget();
    int32_t row = 0;
    for (const uint32_t key : {0x19u, 0x1fu, 1u, 0xc5u, 0x1eu, 0x39u}) { // free, of another action, escape, without a name
        tell<void>("ControlList::choose", p.list, row, row % 2);
        row = (row + 3) % 11;
        show("waits", p);
        listen("no key");
        d.keys_now[key] = 0x80;
        listen("key");
        forget();
    }
    for (int what = 0; what < 4; ++what) {
        tell<void>("ControlList::choose", p.list, what, 1);
        if (what < 2) d.mouse_now.buttons[1 + what] = 0x80;
        else d.mouse_now.wheel = what == 2 ? 1 : -1;
        listen("mouse");
        forget();
    }
    // Pads: the real devices of the lab have none, so there is one for a moment.
    const addr keep_pad = d.pads[0];
    const auto keep_now = d.pads_now[0], keep_before = d.pads_before[0];
    const uint8_t keep_found = d.is_found[0];
    d.pads[0] = 1, d.is_found[0] = 1;
    for (int what = 0; what < 5; ++what) {
        d.pads_now[0] = d.pads_before[0] = {};
        for (uint32_t& v : d.pads_now[0].directions) v = 0xffff;
        for (uint32_t& v : d.pads_before[0].directions) v = 0xffff;
        tell<void>("ControlList::choose", p.list, what, what % 2);
        if (what == 0) d.pads_now[0].axes[0] = -900;
        if (what == 1) d.pads_now[0].axes[1] = 100;         // too little
        if (what == 2) d.pads_now[0].directions[0] = 9000;
        if (what == 3) d.pads_now[0].buttons[4] = 0x80;
        if (what == 4) d.pads_now[0].buttons[4] = d.pads_before[0].buttons[4] = 0x80, d.pads_now[0].buttons[5] = 0x80;
        listen("pad");
        tell<void>("ControlList::end_choice", p.list);
    }
    d.pads[0] = keep_pad, d.is_found[0] = keep_found, d.pads_now[0] = keep_now, d.pads_before[0] = keep_before;
    std::ranges::copy(keep_keys, d.keys_now);
    d.mouse_now = keep_mouse;
    for (uint32_t key = 0; key < 256; key += 3) std::fprintf(out, "%d", tell<bool>("ControlList::is_fixed", p.list, key));
    std::fputc('\n', out);
}
void use_pad(const Page& p) {
    input::Packet &now = own::last_packet(), &before = own::last_packet_of_page();
    const input::Packet keep_now = now, keep_before = before;
    now = before = {};
    p.window->repeated = 1e9f;                              // nothing repeats: the clock of the game plays no part
    own::pad_has_focus() = 0;
    using P = input::Packet;
    for (const uint32_t b : {P::Down, P::Down, P::Right, P::Down, P::Up, P::Left, P::Up, P::Up, P::Up, P::Down, P::Back, P::Down}) {
        now.buttons = uint16_t(b);
        p.window->repeated = 1e9f;
        tell<void>("Window::use_pad", p.window);
        show("pad on the page", p);
        now.buttons = 0;
        p.window->repeated = 1e9f;
        tell<void>("Window::use_pad", p.window);
    }
    now.triggers[0] = 0xff;
    tell<void>("Window::use_pad", p.window);
    show("chosen with the pad", p);
    tell<void>("ControlList::end_choice", p.list);
    now = keep_now, before = keep_before;
}
} // namespace

void menu_lab::key_page(FILE* to) {
    out = to;
    code = load_code(page_code, page_code_end);
    make_card();
    addr& device = guest::ref<addr>(0x49cf1a8);
    const addr real = device;
    std::array<uint32_t, 0x1d6> states;                     // what the renderer remembers
    uint32_t* const remembered = guest::ptr<uint32_t>(0x4aa00a0);
    std::copy_n(remembered, states.size(), states.begin());
    keys::KeyMenu& menu = own::key_menu();
    const guest::Ptr<Window> window = menu.window;
    const guest::Ptr<ControlList> list = menu.list;
    uint32_t& page = own::key_page_is_open();
    const uint32_t page_before = page;
    const uint8_t focus = own::pad_has_focus(), is_new = own::focus_is_new(), over = own::is_over_key_page(), leaves = own::leaves_page();
    std::fill_n(remembered, states.size(), 0x55u);
    device = guest::to_guest(card);
    page = 1;                                               // Iceman
    std::array<input::Action, 13> actions;
    std::copy_n(own::actions_of_iceman(), actions.size(), actions.begin());

    const Page p = make();
    std::fprintf(out, "actions %d\n", call<int32_t>("action_count_of_page"));
    tell<void>("KeyMenu::fill", &menu);
    show("filled", p);
    for (int row : {0, 5, 12, 20, -3}) for (int column : {0, 1, 7}) tell<void>("ControlList::go_to", p.list, row, column, 0), show("went", p);
    for (int i = 0; i < 4; ++i) {
        own::pad_has_focus() = uint8_t(i & 1);
        tell<void>("ControlList::choose", p.list, i * 4, i & 1);
        tell<void>("Window::draw", p.window);
        show("drawn", p);
    }
    tell<void>("ControlList::choose", p.list, 99, 0);
    press_keys(p);
    use_pad(p);
    tell<void>("ControlList::set_columns", p.list, 3u), show("three columns", p);
    tell<void>("ControlList::set_columns", p.list, 4u), tell<void>("ControlList::set_columns", p.list, 2u), show("two columns", p);
    auto* const cell = room<int32_t>(2);
    for (int x = -10; x < 700; x += 47) for (int y = -10; y < 260; y += 41) tell<void>("ControlList::cell_at", p.list, x, y, cell, cell + 1), std::fprintf(out, " %d/%d", cell[0], cell[1]);
    std::fputc('\n', out);
    // The mouse goes over everything, with the left button and the wheel. Items hear places from their own corner.
    for (Item* const i : {static_cast<Item*>(p.button), static_cast<Item*>(p.list), static_cast<Item*>(p.bar)})
        for (const uint32_t message : {MouseMove, LeftDown, MouseMove, LeftUp, MouseWheel, RightDown, KeyDown})
            for (const int part : {-1, 1, 2, 3, 5, 6, 8, 9, 11}) {
                const int32_t x = (i->area.right - i->area.left) * part / 10, y = (i->area.bottom - i->area.top) * part / 10;
                const uint32_t keys = message == MouseWheel ? uint32_t(part % 2 ? 120 : -120) << 16 : part % 2;
                std::fprintf(out, "hears %x %d: %d\n", message, part, port::virtual_call<bool>(i, Item::Hear, message, keys, together(x, y)));
                show("heard", p);
            }
    tell<void>("ControlList::end_choice", p.list);
    for (const auto& [x, y] : {std::pair{130, 405}, {400, 200}, {705, 160}, {705, 365}, {20, 20}, {130, 405}})
        for (const uint32_t message : {MouseMove, LeftDown, LeftUp}) tell<void>("Window::hear_devices", p.window, message, 1u, together(x, y)), show("the window heard", p);
    for (int i = 0; i < 4; ++i) for (float seconds : {0.05f, 0.1f, 0.3f}) {
        tell<void>("ScrollBar::hold", p.bar, uint32_t(i & 1), uint32_t(i >> 1));
        tell<void>("ScrollBar::update", p.bar, seconds);
        show("held", p);
    }
    for (float v : {-1.0f, 0.3f, 0.3f, 2.0f}) tell<void>("ScrollBar::set_position", p.bar, v), std::fprintf(out, "position %.9g\n", double(tell<float>("ScrollBar::position", p.bar)));
    tell<void>("ScrollBar::page_up", p.bar), tell<void>("ScrollBar::page_down", p.bar), tell<void>("ScrollBar::go_by", p.bar, -2), show("pages", p);
    for (const char* const m : {"Button::light", "Button::unlight", "Button::press", "Button::release"}) tell<void>(m, p.button), show(m, p);
    p.button->stays_pressed = 1, tell<void>("Button::release", p.button), p.button->stays_pressed = 0;
    for (uint32_t v : {0u, 1u}) tell<void>("Button::enable", p.button, v), tell<void>("Button::draw", p.button), show("switched", p);
    tell<void>("Item::light", p.list), tell<void>("Item::unlight", p.list), tell<void>("Item::enable", p.list, 0u), tell<void>("Item::enable", p.list, 1u);
    tell<void>("Item::set_text_scale", p.button, 0.5f, 0.75f), tell<void>("Item::set_colour", p.button, 5u), tell<void>("Item::set_alignment", p.button, 6u);
    std::fprintf(out, "hear %d\n", tell<bool>("Item::hear", static_cast<Item*>(p.button), 1u, 2u, 3u));
    own::moves_on_update() = 1;
    tell<void>("Button::update", p.button, 0.1f), show("moved", p);
    tell<void>("Window::draw_picture", p.window, addr(9), 1, 2, 30, 40, 0.5f), show("picture", p);
    call<void>("button_clicked", static_cast<Item*>(p.button), 1u, static_cast<void*>(nullptr)), show("clicked", p);
    call<void>("button_clicked", static_cast<Item*>(p.button), 2u, static_cast<void*>(nullptr)), show("usual keys", p);
    call<void>("bar_moved", p.bar, 1u, p.list), show("bar moved", p);
    auto* const more = room<Item>();
    for (int i = 0; i < 100; ++i) tell<void>("Window::add", p.window, more);
    std::fprintf(out, "items %d of %d\n", p.window->count, p.window->room);
    auto* const single = static_cast<Item*>(zge::original::c_malloc(sizeof(Item)));
    tell<Item*>("Item::construct", single, p.window, 5u);
    tell<Item*>("Item::destroy", single, 1u);
    p.list->device_pictures[0] = buffer(0);
    for (uint32_t i = 1; i < 5; ++i) p.list->device_pictures[i] = 0;
    p.list->picture = p.bar->picture = p.button->picture = 0;
    tell<ControlList*>("ControlList::destroy", p.list, 0u), tell<ScrollBar*>("ScrollBar::destroy", p.bar, 0u), tell<keys::Button*>("Button::destroy", p.button, 0u), tell<Pointer*>("Pointer::destroy", p.pointer, 0u);
    std::fprintf(out, "destroyed: card %u", card->count);
    for (const Noting* v : vertices) std::fprintf(out, " %u", v->count);
    std::fputc('\n', out);

    std::copy_n(actions.begin(), actions.size(), own::actions_of_iceman());
    page = page_before, menu.window = window, menu.list = list, device = real;
    own::pad_has_focus() = focus, own::focus_is_new() = is_new, own::is_over_key_page() = over, own::leaves_page() = leaves;
    std::copy(states.begin(), states.end(), remembered);
}
