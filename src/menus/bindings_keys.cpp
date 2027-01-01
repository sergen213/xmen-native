#include "image/start.h"
#include "menus/original.h"
#include "menus/bindings.h"
#include "menus/original_key_page.h"
#include "zge/bind.h"
#include "zge/memory.h"

namespace xmn::menus {
namespace keys {
namespace {
using port::function;
using port::method;
using zge::plain;

// ---- the same functions in the form that callers of the original expect
void light(Item* i) { i->is_lit = 1; }
void unlight(Item* i) { i->is_lit = 0; }
void enable(Item* i, uint8_t v) { i->is_enabled = v; }
void set_text_scale(Item* i, float x, float y) { i->scale = {x, y}; }
void set_colour(Item* i, uint32_t v) { i->colour = v; }
void set_alignment(Item* i, uint32_t v) { i->alignment = v; }
void set_callback(Item* i, zge::Callback<Item::Callback> f, void* context) { i->callback = f, i->context = {guest::to_guest(context)}; }
bool hear_nothing(Item*, uint32_t, uint32_t, uint32_t) { return false; }
void update_button(Item* i, float) { i->place_again(); }
template <class T> T* destroy(T* p, uint32_t with_memory) {
    p->destruct();
    if (with_memory & 1) zge::c_free(p);
    return p;
}
float position(const ScrollBar* b) { return b->position; }
void set_step(ScrollBar* b, float v) { b->step = v; }
void set_page(ScrollBar* b, float v) { b->page = v; }
void page_up(ScrollBar* b) { b->set_position(float(b->pages(-1))); }
void page_down(ScrollBar* b) { b->set_position(float(b->pages(1))); }
void go_by(ScrollBar* b, int32_t steps) { b->set_position(float(x87(steps) * b->step + b->position)); }
void name_key(ControlList* l, uint32_t key, const char* name) { l->devices->name_key(key, name); }
void name_mouse(ControlList* l, const char* a, const char* b, const char* c, const char* d, const char* e, const char* f, const char* g) { l->devices->name_mouse(a, b, c, d, e, f, g); }
void name_pads(ControlList* l, const char* a, const char* b, const char* c) { l->devices->name_pads(a, b, c); }
void set_parts(ControlList* l, float a, float b, float c, float d) { l->parts[0] = a, l->parts[1] = b, l->parts[2] = c, l->parts[3] = d; }
void set_colours(ControlList* l, uint32_t title, uint32_t row, uint32_t key, uint32_t none) { l->title_colour = title, l->row_colour = row, l->key_colour = key, l->none_colour = none; }
void store(const ControlList* l, input::Action* to, uint32_t) { l->store(to); }
void draw_text(Window* w, const char* text, int32_t left, int32_t top, int32_t right, int32_t bottom, uint32_t colour, uint32_t alignment, float x, float y) {
    w->draw_text(text, {left, top, right, bottom}, colour, alignment, x, y);
}
void draw_picture(Window* w, addr picture, int32_t left, int32_t top, int32_t right, int32_t bottom, float depth) { w->draw_picture(picture, {left, top, right, bottom}, depth); }
Window* construct_base(Window* w, addr window, addr device) {
    w->construct_base(window, device);
    return w;
}
bool frame(KeyMenu* m) { return m->show(); }
bool waits_() { return waits(); }
uint32_t was_just_closed_() { return was_just_closed(); }

constexpr port::Binding kParts[] = {
    method<plain<&Item::tell>>(0x6243b0, "menus::keys::Item::tell"),
    method<&set_colour>(0x6243e0, "menus::keys::Item::set_colour"),
    method<&set_alignment>(0x6243f0, "menus::keys::Item::set_alignment"), // also world::original::set_function_code: the same code
    method<plain<&Item::set_text>>(0x624400, "menus::keys::Item::set_text"),
    method<&light>(0x624470, "menus::keys::Item::light"),
    method<&unlight>(0x624480, "menus::keys::Item::unlight"),
    method<&enable>(0x624490, "menus::keys::Item::enable"),
    method<plain<&Item::place>>(0x6244a0, "menus::keys::Item::place"),
    method<&update_button>(0x624520, "menus::keys::Button::update"),
    method<&hear_nothing>(0x624560, "menus::keys::Item::hear"),
    method<plain<&Item::destruct>>(0x624570, "menus::keys::Item::destruct"),
    method<&set_text_scale>(0x6245c0, "menus::keys::Item::set_text_scale"),
    method<&set_callback>(0x6245e0, "menus::keys::Item::set_callback"),
    method<plain<&Pointer::draw>>(0x624600, "menus::keys::Pointer::draw"),
    method<plain<&Pointer::place>>(0x624780, "menus::keys::Pointer::place"),
    method<plain<&Pointer::set_picture>>(0x624870, "menus::keys::Pointer::set_picture"),
    method<plain<&Button::light>>(0x624880, "menus::keys::Button::light"),
    method<plain<&Button::press>>(0x6248e0, "menus::keys::Button::press"),
    method<plain<&Button::draw>>(0x624940, "menus::keys::Button::draw"),
    method<plain<&Button::build>>(0x624ba0, "menus::keys::Button::build"),
    method<plain<&Button::destruct>>(0x624ca0, "menus::keys::Button::destruct"),
    method<plain<&ScrollBar::draw>>(0x624d00, "menus::keys::ScrollBar::draw"),
    method<&position>(0x624f40, "menus::keys::ScrollBar::position"),
    method<plain<&ScrollBar::build>>(0x624f50, "menus::keys::ScrollBar::build"),
    method<plain<&ScrollBar::set_position>>(0x6251b0, "menus::keys::ScrollBar::set_position"),
    method<plain<&ScrollBar::set_part>>(0x625220, "menus::keys::ScrollBar::set_part"),
    method<&set_step>(0x625230, "menus::keys::ScrollBar::set_step"),
    method<&set_page>(0x625240, "menus::keys::ScrollBar::set_page"),
    method<plain<&ScrollBar::hold>>(0x625250, "menus::keys::ScrollBar::hold"),
    method<&page_up>(0x625460, "menus::keys::ScrollBar::page_up"),
    method<&page_down>(0x625470, "menus::keys::ScrollBar::page_down"),
    method<&go_by>(0x625480, "menus::keys::ScrollBar::go_by"),
    method<plain<&ScrollBar::destruct>>(0x6254a0, "menus::keys::ScrollBar::destruct"),
    method<plain<&Item::construct>>(0x626c60, "menus::keys::Item::construct"),
    method<plain<&Item::destroy>>(0x626cd0, "menus::keys::Item::destroy"),
    method<plain<&Pointer::make_corners>>(0x626d30, "menus::keys::Pointer::make_corners"),
    method<plain<&Pointer::construct>>(0x626e20, "menus::keys::Pointer::construct"),
    method<plain<&Pointer::destroy>>(0x626e50, "menus::keys::Pointer::destroy"),
    method<plain<&Button::release>>(0x626e90, "menus::keys::Button::release"),
    method<plain<&Button::enable>>(0x626f00, "menus::keys::Button::enable"),
    method<plain<&Button::hear>>(0x626f70, "menus::keys::Button::hear"),
    method<plain<&Button::construct>>(0x6270b0, "menus::keys::Button::construct"),
    method<&destroy<Button>>(0x6272c0, "menus::keys::Button::destroy"),
    method<plain<&ScrollBar::update>>(0x6272e0, "menus::keys::ScrollBar::update"),
    method<plain<&ScrollBar::hear>>(0x627340, "menus::keys::ScrollBar::hear"),
    method<plain<&ScrollBar::construct>>(0x627500, "menus::keys::ScrollBar::construct"),
    method<&destroy<ScrollBar>>(0x6279b0, "menus::keys::ScrollBar::destroy"),
    method<plain<&Button::unlight>>(0x627a70, "menus::keys::Button::unlight"),
};
constexpr port::Binding kWindow[] = {
    method<&construct_base>(0x625510, "menus::keys::Window::construct_base"),
    method<plain<&Window::set_pointer>>(0x6255a0, "menus::keys::Window::set_pointer"),
    method<plain<&Window::destruct>>(0x625c10, "menus::keys::Window::destruct"),
    method<plain<&Window::add>>(0x625c50, "menus::keys::Window::add"),
    method<plain<&Window::hear_devices>>(0x625cb0, "menus::keys::Window::hear_devices"),
    method<plain<&Window::use_pad>>(0x625f80, "menus::keys::Window::use_pad"),
    method<plain<&Window::close>>(0x626120, "menus::keys::Window::close"),
    method<plain<&Window::hear>>(0x626150, "menus::keys::Window::hear"),
    method<plain<&Window::hear_menus>>(0x6261d0, "menus::keys::Window::hear_menus"),
    function<&forget_buttons>(0x61f990, "menus::keys::forget_buttons"),
    function<&turn_lines>(0x61fa10, "menus::keys::turn_lines"),
    function<&click_buttons>(0x61fa50, "menus::keys::click_buttons"),
    method<&area_holds_scaled>(0x61fe00, "menus::keys::area_holds_scaled"),
    method<&pips_at>(0x61fe60, "menus::keys::pips_at"),
    method<&area_holds>(0x61fec0, "menus::keys::area_holds"),
    function<&look_for_buttons>(0x61fef0, "menus::keys::look_for_buttons"),
    function<&click_places>(0x6204b0, "menus::keys::click_places"),
    method<plain<&Window::draw>>(0x626330, "menus::keys::Window::draw"),
    method<&draw_picture>(0x626430, "menus::keys::Window::draw_picture"),
    method<plain<&Window::construct>>(0x626680, "menus::keys::Window::construct"),
    method<&draw_text>(0x6266d0, "menus::keys::Window::draw_text"),
    method<plain<&Window::show>>(0x6279d0, "menus::keys::Window::show"),
};
constexpr port::Binding kList[] = {
    method<&name_key>(0x627a80, "menus::keys::ControlList::name_key"),
    method<&name_mouse>(0x627a90, "menus::keys::ControlList::name_mouse"),
    method<&name_pads>(0x627aa0, "menus::keys::ControlList::name_pads"),
    method<plain<&ControlList::update_bar>>(0x627ab0, "menus::keys::ControlList::update_bar"),
    method<plain<&ControlList::set_text_of>>(0x627b80, "menus::keys::ControlList::set_text_of"),
    method<plain<&ControlList::add>>(0x627be0, "menus::keys::ControlList::add"),
    method<plain<&ControlList::is_fixed>>(0x627c80, "menus::keys::ControlList::is_fixed"),
    method<plain<&ControlList::forget>>(0x627cf0, "menus::keys::ControlList::forget"),
    method<plain<&ControlList::forget_set>>(0x627d60, "menus::keys::ControlList::forget_set"),
    method<plain<&ControlList::cell_at>>(0x627dc0, "menus::keys::ControlList::cell_at"),
    method<plain<&ControlList::row_that_waits>>(0x627e70, "menus::keys::ControlList::row_that_waits"),
    method<&set_parts>(0x627ea0, "menus::keys::ControlList::set_parts"),
    method<plain<&ControlList::set_heights>>(0x627ed0, "menus::keys::ControlList::set_heights"),
    method<plain<&ControlList::set_titles>>(0x627f00, "menus::keys::ControlList::set_titles"),
    method<plain<&ControlList::set_columns>>(0x627f70, "menus::keys::ControlList::set_columns"),
    method<&set_colours>(0x627f90, "menus::keys::ControlList::set_colours"),
    method<plain<&ControlList::set_actions>>(0x627fc0, "menus::keys::ControlList::set_actions"),
    method<&store>(0x628110, "menus::keys::ControlList::store"),
    method<plain<&ControlList::destruct>>(0x628180, "menus::keys::ControlList::destruct"),
    function<&bar_moved>(0x628210, "menus::keys::bar_moved"),
    method<plain<&ControlList::build>>(0x628260, "menus::keys::ControlList::build"),
    method<plain<&ControlList::end_choice>>(0x6290a0, "menus::keys::ControlList::end_choice"),
    method<plain<&ControlList::listen>>(0x6290d0, "menus::keys::ControlList::listen"),
    method<plain<&ControlList::listen>>(0x629690, "menus::keys::ControlList::listen_again"),
    method<plain<&ControlList::draw>>(0x6296a0, "menus::keys::ControlList::draw"),
    method<plain<&ControlList::set_bar>>(0x629ca0, "menus::keys::ControlList::set_bar"),
    method<plain<&ControlList::construct>>(0x629cd0, "menus::keys::ControlList::construct"),
    method<&destroy<ControlList>>(0x629f30, "menus::keys::ControlList::destroy"),
    method<plain<&ControlList::go_to>>(0x629f50, "menus::keys::ControlList::go_to"),
    method<plain<&ControlList::choose>>(0x62a000, "menus::keys::ControlList::choose"),
    method<plain<&ControlList::hear>>(0x62a0a0, "menus::keys::ControlList::hear"),
};
constexpr port::Binding kMenu[] = {
    function<&leave_page>(0x61de10, "menus::keys::leave_page"),
    function<&actions_of_page>(0x61de40, "menus::keys::actions_of_page"),
    function<&action_count_of_page>(0x61de80, "menus::keys::action_count_of_page"),
    function<&button_clicked>(0x61dec0, "menus::keys::button_clicked"),
    method<plain<&KeyMenu::name_keys>>(0x61df60, "menus::keys::KeyMenu::name_keys"),
    method<plain<&KeyMenu::fill>>(0x61e670, "menus::keys::KeyMenu::fill"),
    method<plain<&KeyMenu::close>>(0x61e700, "menus::keys::KeyMenu::close"),
    method<&frame>(0x61e730, "menus::keys::KeyMenu::show"),
    method<plain<&KeyMenu::run>>(0x61e740, "menus::keys::KeyMenu::run"),
    method<plain<&KeyMenu::construct>>(0x61e770, "menus::keys::KeyMenu::construct"),
    method<plain<&KeyMenu::remove>>(0x61e790, "menus::keys::KeyMenu::remove"),
    method<plain<&KeyMenu::destruct>>(0x61e7e0, "menus::keys::KeyMenu::destruct"),
    method<plain<&KeyMenu::open>>(0x61e830, "menus::keys::KeyMenu::open"),
    function<&open_page>(0x61f370, "menus::keys::open_page"),
    function<&wait>(0x61f920, "menus::keys::wait"),
    function<&waits_>(0x61f940, "menus::keys::waits"),
    function<&note_closed>(0x61f960, "menus::keys::note_closed"),
    function<&was_just_closed_>(0x61f970, "menus::keys::was_just_closed"),
};
} // namespace
} // namespace keys
std::vector<std::span<const port::Binding>> bindings_of_keys() { return {keys::kParts, keys::kWindow, keys::kList, keys::kMenu}; }
} // namespace xmn::menus
