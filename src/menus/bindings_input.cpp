#include "menus/bindings.h"
#include "menus/original_input.h"
#include "zge/bind.h"

namespace xmn::menus {
namespace input {
namespace {
using port::function;
using port::function_std;
using port::method;
using port::registers;
using zge::pick;
using zge::plain;
using At = port::At;

// ---- the same functions in the form that callers of the original expect
void set_smoothing(Devices* d, uint8_t v) { d->smooths_mouse = v; }
uint32_t is_down(const Devices* d, uint32_t key) { return d->is_down(key); }
uint32_t was_down(const Devices* d, uint32_t key) { return d->was_down(key); }
const PadState* pad_state(const Devices* d, uint32_t pad) { return &d->pads_now[pad]; }
bool new_controls(Devices*, Ptr<Controls>* made) { make_controls(made); return true; }
struct FoundAxis { Ptr<Devices> devices; addr device; };
uint32_t axis_found(const AxisInstance* axis, const FoundAxis* f) { return f->devices->add_axis(axis, f->device); }
uint32_t pad_found(const DeviceInstance* d, Devices* devices) { return devices->add_pad(d); }
const char* name_of_place(Devices* d, uint32_t, uint32_t action, uint32_t place, const Controls* c) { return d->name_of_place(action, place, c); }
void put_extension(const char* extension, char* path) { set_extension(path, extension); }
const char* find_text(const TextFile* f, const char* name) { return f ? f->find(name) : nullptr; }

constexpr port::Binding kDevices[] = {
    method<plain<&Devices::construct>>(0x62a200, "menus::Devices::construct"),
    method<&set_smoothing>(0x62a400, "menus::Devices::set_smoothing"),
    method<plain<&Devices::set_dead_zone>>(0x62a410, "menus::Devices::set_dead_zone"),
    method<plain<&Devices::pad>>(0x62a430, "menus::Devices::pad"),
    method<plain<&Devices::product_of>>(0x62a450, "menus::Devices::product_of"),
    method<plain<&Devices::release>>(0x62a4e0, "menus::Devices::release"),
    method<&is_down>(0x62a570, "menus::Devices::is_down"),
    method<&was_down>(0x62a590, "menus::Devices::was_down"),
    method<plain<&Devices::mouse_value>>(0x62a5b0, "menus::Devices::mouse_value"),
    method<plain<&Devices::pad_count>>(0x62a7d0, "menus::Devices::pad_count"),
    function_std<&part_of>(0x62a7f0, "menus::part_of"),
    method<plain<&Devices::pad_value_before>>(0x62aa20, "menus::Devices::pad_value_before"),
    method<plain<&Devices::pad_value>>(0x62aaa0, "menus::Devices::pad_value"),
    method<plain<&Devices::use>>(0x62ab20, "menus::Devices::use"),
    method<&evaluate>(0x62ac00, "menus::Devices::evaluate"),
    method<&pad_state>(0x62acb0, "menus::Devices::pad_state"),
    method<plain<&Devices::has_force>>(0x62acd0, "menus::Devices::has_force"),
    method<plain<&Devices::vibrate>>(0x62ad00, "menus::Devices::vibrate"),
    method<&new_controls>(0x62aea0, "menus::Devices::new_controls"),
    method<plain<&Devices::name_key>>(0x62af10, "menus::Devices::name_key"),
    method<plain<&Devices::name_mouse>>(0x62af40, "menus::Devices::name_mouse"),
    method<plain<&Devices::name_pads>>(0x62aff0, "menus::Devices::name_pads"),
    method<plain<&Devices::name_of>>(0x62b040, "menus::Devices::name_of"),
    method<plain<&Devices::add_axis>>(0x62b360, "menus::Devices::add_axis"),
    method<plain<&Devices::release>>(0x62b3f0, "menus::Devices::end"),
    method<plain<&Devices::read>>(0x62b400, "menus::Devices::read"),
    method<&name_of_place>(0x62b960, "menus::Devices::name_of_place"),
    function_std<&axis_found>(0x62b9a0, "menus::axis_found"),
    method<plain<&Devices::add_pad>>(0x62b9c0, "menus::Devices::add_pad"),
    function_std<&pad_found>(0x62bbf0, "menus::pad_found"),
    method<plain<&Devices::find>>(0x62bc10, "menus::Devices::find"),
    method<plain<&Devices::start>>(0x62bfc0, "menus::Devices::start"),
    method<plain<&ControlTable::clear>>(0x62c4b0, "menus::ControlTable::clear"),
    method<plain<&ControlTable::look_up>>(0x62c4d0, "menus::ControlTable::look_up"),
    method<plain<&ControlTable::first_of>>(0x62c520, "menus::ControlTable::first_of"),
    method<plain<&ControlTable::strongest>>(0x62c590, "menus::ControlTable::strongest"),
    method<plain<&ControlTable::add>>(0x62c6d0, "menus::ControlTable::add"),
    method<plain<&ControlTable::set>>(0x62c740, "menus::ControlTable::set"),
    method<plain<&Controls::construct>>(0x62e4a0, "menus::Controls::construct"),
};
constexpr port::Binding kPads[] = {
    function<&start_pads>(0x41f760, "menus::start_pads"),
    function<&end_pads>(0x41f7a0, "menus::end_pads"),
    function<&new_pad>(0x41f7f0, "menus::new_pad"),
    function<&delete_pad>(0x41f850, "menus::delete_pad"),
    function<&update_pads>(0x41f8b0, "menus::update_pads"),
    function<&pad_of>(0x41f8d0, "menus::pad_of"),
    function<&number_of>(0x41f900, "menus::number_of"),
    function<&can_vibrate>(0x41f920, "menus::can_vibrate"),
    function<&vibrate>(0x41f960, "menus::vibrate"),
    function<&start_pad_devices>(0x4a6d10, "menus::start_pad_devices"),
    registers<&new_device, At::Eax, At::Esi>(0x4a6d50, "menus::new_device"),
    function<&update_devices>(0x4a6e00, "menus::update_devices"),
    registers<&vibrate, At::None, At::Ecx, At::Ebx, At::Edi, At::Eax>(0x4a7990, "menus::vibrate_device"),
    function<&start_devices>(0x62e4e0, "menus::start_devices"),
    function<&open_pad>(0x62e500, "menus::open_pad"),
    function<&send>(0x62e520, "menus::send"),
    function<&abilities_of>(0x62e590, "menus::abilities_of"),
    function<&pads_there>(0x62e5d0, "menus::pads_there"),
    function<&look_for_changes>(0x62e610, "menus::look_for_changes"),
    function<&read_pad>(0x62e650, "menus::read_pad"),
};
constexpr port::Binding kSettings[] = {
    method<plain<&TextFile::find>>(0x62cec0, "menus::TextFile::find"),
    function<&find_text>(0x62cf70, "menus::find_text"),
    function<&close_text_file>(0x62cf90, "menus::close_text_file"),
    function<&put_extension>(0x62cfc0, "menus::set_extension"),
    method<plain<&TextFile::read>>(0x62d000, "menus::TextFile::read"),
    function<&open_text_file>(0x62d1c0, "menus::open_text_file"),
    method<plain<&Registry::construct>>(0x62d260, "menus::Registry::construct"),
    function_std<&split_path>(0x62d290, "menus::split_path"),
    method<plain<&Registry::store>>(0x62d310, "menus::Registry::store"),
    method<plain<&Registry::read>>(0x62d420, "menus::Registry::read"),
    method<plain<&Registry::store_number>>(0x62d580, "menus::Registry::store_number"),
    method<plain<&Registry::number>>(0x62d5a0, "menus::Registry::number"),
    method<plain<&Registry::flag>>(0x62d5e0, "menus::Registry::flag"),
    method<plain<&Registry::store_flag>>(0x62d640, "menus::Registry::store_flag"),
    function<&compare>(0x62d670, "menus::compare_modes"),
    method<plain<&DisplayModes::has>>(0x62d6c0, "menus::DisplayModes::has"),
    function<&default_actions>(0x61dae0, "menus::default_actions"),
    function<&copy_actions>(0x61dd40, "menus::copy_actions"),
    function<&reset_actions>(0x61ddc0, "menus::reset_actions"),
    function<&store_actions>(0x61ec70, "menus::store_actions"),
    function<&use_actions>(0x61ed50, "menus::use_actions"),
    function<&store_settings>(0x61f000, "menus::store_settings"),
    function<&read_actions>(0x61f1d0, "menus::read_actions"),
    function<&read_keys>(0x61f2c0, "menus::read_keys"),
    function<&prepare_settings>(0x61f420, "menus::prepare_settings"),
    function<&read_settings>(0x61f5e0, "menus::read_settings"),
    function<&end_settings>(0x61f7c0, "menus::end_settings"),
    function<&use_controls_of_hero>(0x61f800, "menus::use_controls_of_hero"),
    function<&key_page_of_hero>(0x61f870, "menus::key_page_of_hero"),
    function<&set_mouse_speed>(0x61f8a0, "menus::set_mouse_speed"),
    function<&is_key_without_name>(0x61f8f0, "menus::is_key_without_name"),
};
} // namespace
} // namespace input
std::vector<std::span<const port::Binding>> bindings_of_input() { return {input::kDevices, input::kPads, input::kSettings}; }
} // namespace xmn::menus
