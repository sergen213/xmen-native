#include "menus/components.h"
#include "menus/original_sidecar.h"
#include "menus/original_input.h"
#include "menus/original.h"
#include "menus/parts.h"
#include "menus/script.h"
#include "menus/key_page.h"
#include "menus/settings.h"
#include <cstring>

namespace xmn::menus {
namespace {
// Properties of the classes: names in the scripts, first values.
using C = Component;
constexpr std::tuple kComponent{part(&C::on_create, name::OnCreate), part(&C::on_destroy, name::OnDestroy), part(&C::visible, name::Visible, 1), part(&C::position, name::Position)};
constexpr std::tuple kScreenSpace{part(&ScreenSpace::palette_entries, name::paletteEntries), part(&ScreenSpace::own_width, name::width_), part(&ScreenSpace::own_height, name::height_)};
constexpr std::tuple kGroup{part(&Group::own_width, name::Width, 64), part(&Group::own_height, name::Height, 64)};
constexpr std::tuple kImage{part(&Image::scale, name::Scale, {1, 1, 1}), part(&Image::alignment, name::Alignment), part(&Image::material, name::Material), part(&Image::top_left, name::TopLeftColor, kWhite),
    part(&Image::top_right, name::TopRightColor, kWhite), part(&Image::bottom_left, name::BottomLeftColor, kWhite), part(&Image::bottom_right, name::BottomRightColor, kWhite), part(&Image::u_scale, name::UScale, 1),
    part(&Image::v_scale, name::VScale, 1), part(&Image::angle, name::Angle), part(&Image::own_width, name::Width, 128), part(&Image::own_height, name::Height, 128)};
constexpr std::tuple kFrame{part(&Frame::scale, name::Scale, {1, 1, 1}), part(&Frame::alignment, name::Alignment), part(&Frame::top_left, name::Material_TopLeft), part(&Frame::top, name::Material_Top),
    part(&Frame::top_right, name::Material_TopRight), part(&Frame::left, name::Material_Left), part(&Frame::centre, name::Material_Center), part(&Frame::right, name::Material_Right),
    part(&Frame::bottom_left, name::Material_BottomLeft), part(&Frame::bottom, name::Material_Bottom), part(&Frame::bottom_right, name::Material_BottomRight), part(&Frame::colour, name::Color, kWhite),
    part(&Frame::repeats_across, name::WidthRepeat, 1), part(&Frame::repeats_down, name::HeightRepeat, 1), part(&Frame::own_width, name::Width, 128), part(&Frame::own_height, name::Height, 128)};
constexpr std::tuple kLabel{part(&Label::scale, name::scale, {1, 1, 1}), part(&Label::alignment, name::alignment), part(&Label::font, name::charset), part(&Label::colour, name::color, kWhite),
    part(&Label::text, name::text), part(&Label::spacing, name::spacing, 1.15f), part(&Label::tracking, name::tracking, 5), part(&Label::monospace, name::monospace), part(&Label::angle, name::angle),
    part(&Label::own_width, name::width_), part(&Label::own_height, name::height_)};
constexpr std::tuple kTextArea{part(&TextArea::scale, name::scale, {1, 1, 1}), part(&TextArea::alignment, name::alignment), part(&TextArea::font, name::charset), part(&TextArea::colour, name::color, kWhite),
    part(&TextArea::text, name::text), part(&TextArea::spacing, name::spacing, 1.15f), part(&TextArea::tracking, name::tracking, 5), part(&TextArea::monospace, name::monospace), part(&TextArea::angle, name::angle),
    part(&TextArea::line_offset, name::lineOffset), part(&TextArea::line_count, name::lineCount_), part(&TextArea::own_width, name::width, 128), part(&TextArea::auto_height, name::autoHeight),
    part(&TextArea::own_height, name::height, 128)};
constexpr std::tuple kPieTimer{part(&PieTimer::scale, name::scale, {1, 1, 1}), part(&PieTimer::outer, name::MatOuterID), part(&PieTimer::inner, name::MatInnerID), part(&PieTimer::radius, name::Radius, 64),
    part(&PieTimer::time, name::TimeCurrent, 360), part(&PieTimer::most_time, name::TimeMax, 360), part(&PieTimer::inner_colour, name::ColorInner, kWhite), part(&PieTimer::outer_colour, name::ColorOuter, kWhite)};
using K = KeySniffer;
constexpr std::tuple kKeySniffer{part(&K::active, name::active), part(&K::connected, name::ctrlConnected_), part(&K::players, name::ctrlBitField, 0xff), part(&K::current, name::curCtrl_),
    part(&K::uses_sticks, name::enableAnalogDir, 1), part(&K::repeats, name::autoRepeat, 1), part(&K::left_axis, name::LeftAxis_), part(&K::right_axis, name::RightAxis_), part(&K::on_get_focus, name::OnGetFocus),
    part(&K::on_lost_focus, name::OnLostFocus), part(&K::on_accept, name::OnAccept), part(&K::on_cancel, name::OnCancel), part(&K::on_option, name::OnOption), part(&K::on_option_2, name::OnOption2),
    part(&K::on_start, name::OnStart), part(&K::on_select, name::OnSelect), part(&K::on_l1, name::OnLTrig1), part(&K::on_l2, name::OnLTrig2), part(&K::on_l3, name::OnLTrig3), part(&K::on_r1, name::OnRTrig1),
    part(&K::on_r2, name::OnRTrig2), part(&K::on_r3, name::OnRTrig3), part(&K::on_up, name::OnUpKey), part(&K::on_down, name::OnDownKey), part(&K::on_right, name::OnRightKey), part(&K::on_left, name::OnLeftKey),
    part(&K::on_left_move, name::OnLeftMove), part(&K::on_right_move, name::OnRightMove), part(&K::on_special, name::OnSpecial)};
constexpr std::tuple kButton{part(&Button::on_get_focus, name::OnGetFocus), part(&Button::on_lost_focus, name::OnLostFocus), part(&Button::on_accept, name::OnAccept), part(&Button::on_cancel, name::OnCancel),
    part(&Button::on_option_1, name::onOption1), part(&Button::on_option_2, name::onOption2), part(&Button::on_start, name::OnStart), part(&Button::on_select, name::OnSelect), part(&Button::on_l1, name::onLTrig1),
    part(&Button::on_l2, name::onLTrig2), part(&Button::on_l3, name::onLTrig3), part(&Button::on_r1, name::onRTrig1), part(&Button::on_r2, name::onRTrig2), part(&Button::on_r3, name::onRTrig3)};
constexpr std::tuple kToggler{part(&Toggler::wraps, name::wrapAround, 1), part(&Toggler::least, name::MinValue), part(&Toggler::most, name::MaxValue, 10), part(&Toggler::step, name::IncValue, 1),
    part(&Toggler::value, name::CurValue), part(&Toggler::direction, name::LastDir), part(&Toggler::on_get_focus, name::OnGetFocus), part(&Toggler::on_lost_focus, name::OnLostFocus),
    part(&Toggler::on_accept, name::OnAccept), part(&Toggler::on_option_1, name::OnOption1), part(&Toggler::on_option_2, name::OnOption2), part(&Toggler::on_cancel, name::OnCancel), part(&Toggler::on_change, name::OnChange)};
constexpr std::tuple kInputGroup{part(&InputGroup::horizontal, name::horizontal), part(&InputGroup::component_list, name::componentList), part(&InputGroup::selected, name::selectedIndex, -1),
    part(&InputGroup::current, name::curComponent_), part(&InputGroup::wraps, name::wrapAround, 1), part(&InputGroup::on_get_focus, name::onGetFocus), part(&InputGroup::on_lost_focus, name::onLostFocus),
    part(&InputGroup::on_accept, name::onAccept), part(&InputGroup::on_cancel, name::onCancel)};
constexpr std::tuple kMenu{part(&Menu::scale, name::scale, {1, 1, 1}), part(&Menu::alignment, name::Alignment), part(&Menu::font, name::Charset), part(&Menu::colour, name::color, kWhite),
    part(&Menu::selected_colour, name::selectedColor, {255, 255, 0, 255}), part(&Menu::disabled_colour, name::disabledColor, {128, 128, 128, 255}), part(&Menu::items, name::Items), part(&Menu::spacing, name::Spacing, 1.15f),
    part(&Menu::tracking, name::tracking, 5), part(&Menu::visible_count, name::VisibleCount, 5), part(&Menu::wraps, name::WrapAround, 1), part(&Menu::horizontal, name::Horizontal),
    part(&Menu::horizontal_spacing, name::HorizontalSpacing, 10), part(&Menu::scroll_offset, name::scrollOffset_), part(&Menu::selected, name::SelectedIndex, -1), part(&Menu::selected_text, name::selectedText),
    part(&Menu::selected_place, name::selectedCoord_), part(&Menu::on_get_focus, name::OnGetFocus), part(&Menu::hides_selection, name::hideSelectionOnLostFocus, 1), part(&Menu::on_lost_focus, name::OnLostFocus),
    part(&Menu::on_item_select, name::OnItemSelect), part(&Menu::on_cancel, name::OnCancel), part(&Menu::on_change, name::OnChange), part(&Menu::on_move, name::OnMove), part(&Menu::on_item_focus, name::OnItemFocus),
    part(&Menu::on_item_unfocus, name::OnItemUnFocus), part(&Menu::on_first_left, name::onExitingFirstItem), part(&Menu::on_last_left, name::onExitingLastItem), part(&Menu::start_arrow, name::StartArrow),
    part(&Menu::end_arrow, name::EndArrow), part(&Menu::own_width, name::Width_), part(&Menu::own_height, name::Height_)};
using M = MenuPlus;
constexpr std::tuple kMenuPlus{part(&M::allows_disabled, name::allowOnDisableItem), part(&M::on_option_1, name::onOption1), part(&M::on_option_2, name::onOption2), part(&M::on_left, name::onLeft),
    part(&M::on_right, name::onRight), part(&M::on_start, name::OnStart), part(&M::on_select, name::OnSelect), part(&M::on_l1, name::OnLTrig1), part(&M::on_l2, name::OnLTrig2), part(&M::on_l3, name::OnLTrig3),
    part(&M::on_r1, name::OnRTrig1), part(&M::on_r2, name::OnRTrig2), part(&M::on_r3, name::OnRTrig3)};
using B = Keyboard;
constexpr std::tuple kKeyboard{part(&B::scale, name::scale, {1, 1, 1}), part(&B::font, name::charset), part(&B::colour, name::color, kWhite), part(&B::selected_colour, name::selectedColor, {255, 255, 0, 255}),
    part(&B::letters, name::items), part(&B::per_row, name::RowWidth, 13), part(&B::across, name::HSpacing, 24), part(&B::down, name::VSpacing, 24), part(&B::text, name::string),
    part(&B::most_letters, name::maxLen, 16), part(&B::has_delete_key, name::enableBackspaceKey, 1), part(&B::shows_end, name::showEnd, 1), part(&B::shows_delete, name::showDel, 1), part(&B::shows_space, name::showSpace),
    part(&B::shows_cancel, name::showCancel), part(&B::selected_place, name::selectedCoord_), part(&B::selected, name::selectedIndex), part(&B::selected_letter, name::SelectedChar), part(&B::on_get_focus, name::onGetFocus),
    part(&B::on_lost_focus, name::onLostFocus), part(&B::on_change, name::onChange), part(&B::on_cancel, name::onCancel), part(&B::on_select, name::onSelectChar), part(&B::on_ok, name::onOk),
    part(&B::on_item_focus, name::onItemFocus), part(&B::on_item_unfocus, name::onItemUnFocus), part(&B::own_width, name::width_), part(&B::own_height, name::height_)};

template <class T> void play(const Slot* s, addr T::*sound) {
    const addr f = application()->*sound;
    if (s->flags & Slot::Seen && f) zge::Callback<void()>{f}();
}
} // namespace

// ---- all of them ---------------------------------------------------------------------------------------------------------------
void Component::construct(const char* own_name, uint32_t kind) {
    Slot::construct(own_name, kind);
    table = original::kComponentTable;
    construct_parts(this, kComponent);
    flags |= Seen;
}
void Component::destruct() {
    table = original::kComponentTable;
    for (uint32_t i = 0; i < Application::kPlayers; ++i) if (application()->focus[i].get() == this) application()->set_focus(int32_t(i), nullptr);
    on_destroy.run_now();
    destruct_parts(this, kComponent);
    Slot::destruct();
}
void Component::rebuild(uint32_t a) {
    if (!a) return;
    for (Slot* s = first.get(); s; s = s->next.get()) if (Component* const c = component(s)) c->rebuild_as_class(a);
}
void Component::draw(const zge::Vector* at) {
    for (Slot* s = first.get(); s; s = s->next.get()) {
        auto* const c = static_cast<Component*>(s);         // everything that is listed is a component
        if (!(s->flags & Listed) || !c->visible.value) continue;
        const port::Temporary<zge::Vector> place;
        place_child(c, &*place, at);
        if (std::strcmp(s->text_of_name.get(), "CONTROLLER") == 0) { // the page for keys takes over
            if (!original::page_of_keys()) {
                input::end_settings();
                original::page_of_keys() = input::key_page_of_hero();
                if (input::original::mode_of_main_program()) sidecar::original::pad_has_focus() = 1;
                keys::open_page(1);
            }
            return;
        }
        c->draw_as_class(&*place);
    }
    after_children();
}
void Component::place_child(const Component* child, zge::Vector* to, const zge::Vector* at) {
    float width = 0, height = 0, x = 0, y = 0;
    Alignment alignment{};
    if (Slot* const in = child->parent.get()) {             // a component
        auto* const c = static_cast<Component*>(in);
        alignment.bits = c->alignment_of_children();
        width = c->width();
        height = c->height();
    }
    switch (alignment.across()) {
        case Alignment::Start: x = at->x; break;
        case Alignment::Middle: x = at->x - width * 0.5f; break;
        case Alignment::End: x = at->x - width; break;
        default: break;
    }
    switch (alignment.bits & 0xf0) {
        case Alignment::Start: y = at->y; break;
        case Alignment::Middle << 4: y = at->y - height * 0.5f; break;
        case Alignment::End << 4: y = at->y - height; break;
        default: break;
    }
    const zge::Vector& from = child->position.value;
    const auto place = [&](float px, float py) { to->x = px, to->y = py, to->z = from.z + 0.0f; };
    switch (child->anchor) {
        case TopLeft: place(from.x + x, from.y + y); break;
        case TopRight: place(from.x + width + x, from.y + y); break;
        case TopCentre: place(width * 0.5f + from.x + x, from.y + y); break;
        case BottomLeft: place(from.x + x, from.y + height + y); break;
        case BottomRight: place(from.x + width + x, from.y + height + y); break;
        case BottomCentre: place(width * 0.5f + from.x + x, from.y + height + y); break;
        case MiddleLeft: place(from.x + x, height * 0.5f + from.y + y); break;
        case MiddleRight: place(from.x + width + x, height * 0.5f + from.y + y); break;
        case MiddleCentre: place(width * 0.5f + from.x + x, height * 0.5f + from.y + y); break;
        default: break;
    }
}
void play_accept(const Slot* s) { play(s, &Application::play_accept); }
void play_back(const Slot* s) { play(s, &Application::play_back); }
void play_move(const Slot* s) { play(s, &Application::play_move); }
void play_change(const Slot* s) { play(s, &Application::play_change); }
void play_refused(const Slot* s) { play(s, &Application::play_refused); }

// ---- the classes ---------------------------------------------------------------------------------------------------------------
namespace {
template <class C> struct Class;
template <> struct Class<ScreenSpace> { using Base = Component; static constexpr addr kTable = original::kScreenSpaceTable; static constexpr auto& kParts = kScreenSpace; };
template <> struct Class<Group> { using Base = Component; static constexpr addr kTable = original::kGroupTable; static constexpr auto& kParts = kGroup; };
template <> struct Class<Image> { using Base = Component; static constexpr addr kTable = original::kImageTable; static constexpr auto& kParts = kImage; };
template <> struct Class<Frame> { using Base = Component; static constexpr addr kTable = original::kFrameTable; static constexpr auto& kParts = kFrame; };
template <> struct Class<Label> { using Base = Component; static constexpr addr kTable = original::kLabelTable; static constexpr auto& kParts = kLabel; };
template <> struct Class<TextArea> { using Base = Component; static constexpr addr kTable = original::kTextAreaTable; static constexpr auto& kParts = kTextArea; };
template <> struct Class<PieTimer> { using Base = Component; static constexpr addr kTable = original::kPieTimerTable; static constexpr auto& kParts = kPieTimer; };
template <> struct Class<KeySniffer> { using Base = Component; static constexpr addr kTable = original::kKeySnifferTable; static constexpr auto& kParts = kKeySniffer; };
template <> struct Class<Button> { using Base = Component; static constexpr addr kTable = original::kButtonTable; static constexpr auto& kParts = kButton; };
template <> struct Class<Toggler> { using Base = Component; static constexpr addr kTable = original::kTogglerTable; static constexpr auto& kParts = kToggler; };
template <> struct Class<InputGroup> { using Base = Component; static constexpr addr kTable = original::kInputGroupTable; static constexpr auto& kParts = kInputGroup; };
template <> struct Class<Menu> { using Base = Component; static constexpr addr kTable = original::kMenuTable; static constexpr auto& kParts = kMenu; };
template <> struct Class<MenuPlus> { using Base = Menu; static constexpr addr kTable = original::kMenuPlusTable; static constexpr auto& kParts = kMenuPlus; };
template <> struct Class<Keyboard> { using Base = Component; static constexpr addr kTable = original::kKeyboardTable; static constexpr auto& kParts = kKeyboard; };
} // namespace
template <class C> C* construct(C* c, const char* own_name) {
    using Base = Class<C>::Base;
    if constexpr (std::is_same_v<Base, Component>) c->Component::construct(own_name);
    else construct<Base>(c, own_name);
    c->table = Class<C>::kTable;
    construct_parts(c, Class<C>::kParts);
    if constexpr (requires { c->prepare(); }) c->prepare();
    if constexpr (std::is_same_v<C, Keyboard>) c->letters.assign_part(original::kLetters, uint32_t(std::strlen(original::kLetters)));
    return c;
}
template <class C> void destruct(C* c) {
    using Base = Class<C>::Base;
    destruct_parts(c, Class<C>::kParts);
    if constexpr (std::is_same_v<Base, Component>) c->Component::destruct();
    else destruct<Base>(c);
}
template <class C> C* destroy(C* c, uint32_t with_memory) {
    destruct(c);
    if (with_memory & 1) release(c);
    return c;
}
#define XMN_INSTANTIATE(C) template C* construct<C>(C*, const char*); template void destruct<C>(C*); template C* destroy<C>(C*, uint32_t)
XMN_INSTANTIATE(ScreenSpace);
XMN_INSTANTIATE(Group);
XMN_INSTANTIATE(Image);
XMN_INSTANTIATE(Frame);
XMN_INSTANTIATE(Label);
XMN_INSTANTIATE(TextArea);
XMN_INSTANTIATE(PieTimer);
XMN_INSTANTIATE(KeySniffer);
XMN_INSTANTIATE(Button);
XMN_INSTANTIATE(Toggler);
XMN_INSTANTIATE(InputGroup);
XMN_INSTANTIATE(Menu);
XMN_INSTANTIATE(MenuPlus);
XMN_INSTANTIATE(Keyboard);
#undef XMN_INSTANTIATE

void register_components() {
    for (const auto& c : original::kComponentClasses) register_class(&original::slot_classes(), c.name, c.create, 0);
}
Component* Component::destroy(uint32_t with_memory) {
    destruct();
    if (with_memory & 1) release(this);
    return this;
}
void ScreenSpace::rebuild(uint32_t a) {
    own_width.value = float(original::screen_width());
    own_height.value = float(original::screen_height());
    palette_entries.run_now();
    Component::rebuild(a);
}
void Image::rebuild(uint32_t a) {
    material.look_for_asset();
    Component::rebuild(a);
}
void Frame::rebuild(uint32_t a) {
    for (AssetProperty* const p : {&top, &top_left, &top_right, &bottom, &bottom_left, &bottom_right, &left, &centre, &right}) p->look_for_asset();
    Component::rebuild(a);
}
void PieTimer::rebuild(uint32_t a) {
    outer.look_for_asset();
    inner.look_for_asset();
    Component::rebuild(a);
}
} // namespace xmn::menus
