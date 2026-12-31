#include "menus/bindings.h"
#include "menus/original_program.h"
#include "zge/bind.h"

namespace xmn::menus {
namespace program {
namespace {
using port::function;
using port::function_std;
using port::method;
using port::registers;
using zge::plain;
using At = port::At;

struct AllStates { uint32_t at[0x1d6]; };
void restore_states_on_stack(AllStates s) { restore_states(s.at); }
uint32_t mode_count(const input::DisplayModes* m) { return uint32_t(m->count); }

constexpr port::Binding not_compared(port::Binding b) {
    b.library = true;
    return b;
}
constexpr port::Binding kProgram[] = {
    not_compared(registers<&split_arguments, At::Eax, At::Edi, At::Esi>(0x448c30, "menus::program::split_arguments")), // the original also leaves a place of strtok() behind
    function<&start_state>(0x448d30, "menus::program::start_state"),
    function<&find_samplings>(0x448ee0, "menus::program::find_samplings"),
    function<&create_device>(0x448ff0, "menus::program::create_device"),
    function<&release_device>(0x449440, "menus::program::release_device"),
    function<&start_engine>(0x449520, "menus::program::start_engine"),
    function<&start_input>(0x448ea0, "menus::program::start_input"),
    function<&measure_picture_rate>(0x449760, "menus::program::measure_picture_rate"),
    function<&measure_step_rate>(0x4497d0, "menus::program::measure_step_rate"),
    function<&run_pass>(0x449840, "menus::program::run_pass"),
    function<&run>(0x449ab0, "menus::program::run"),
    function<&resize>(0x449bf0, "menus::program::resize"),
    function<&end_engine>(0x449ec0, "menus::program::end_engine"),
    function<&zge::device::forget_states>(0x486500, "zge::device.forget_states"),
    function<&restore_states_on_stack>(0x486520, "menus::program::restore_states"),
    function<&load_pointer_pictures>(0x622b80, "menus::program::load_pointer_pictures"),
    function<&release_pointer_pictures>(0x622c10, "menus::program::release_pointer_pictures"),
    function<&name_keys>(0x622c40, "menus::program::name_keys"),
    function<&set_default_controls>(0x6233f0, "menus::program::set_default_controls"),
    function<&start_texts>(0x6239c0, "menus::program::start_texts"),
    function<&reset_device>(0x623a30, "menus::program::reset_device"),
    function<&restore_device>(0x623c50, "menus::program::restore_device"),
    function<&gain_focus>(0x623cb0, "menus::program::gain_focus"),
    function<&lose_focus>(0x623cd0, "menus::program::lose_focus"),
    function<&end_devices>(0x623cf0, "menus::program::end_devices"),
    function_std<&hear>(0x623d20, "menus::program::hear"),
    function_std<&start_and_end>(0x623ef0, "menus::program::start"),
    function<&make_folders>(0x62c780, "menus::program::make_folders"),
    function<&allocate_for_library>(0x62e950, "menus::program::allocate_for_library"),
    function<&decode>(0x62ef30, "menus::program::decode"),
    function<&set_save_folders>(0x62ef70, "menus::program::set_save_folders"),
    function<&delete_save>(0x62efa0, "menus::program::delete_save"),
    function<&find_first_save>(0x62f180, "menus::program::find_first_save"),
    function<&close_save_search>(0x62f270, "menus::program::close_save_search"),
    function<&create_save>(0x62f280, "menus::program::create_save"),
    function<&folder_of_player>(0x62c810, "menus::program::folder_of_player"),
    function<&register_class>(0x62c990, "menus::program::register_class"),
    function<&create_window>(0x62ca70, "menus::program::create_window"),
    function<&replace_window>(0x62cbc0, "menus::program::replace_window"),
    function<&start_shortcuts>(0x62cc30, "menus::program::start_shortcuts"),
    function<&read_messages>(0x62ccc0, "menus::program::read_messages"),
    function<&end_window>(0x62cd60, "menus::program::end_window"),
    function<&allow_shortcuts>(0x62cdd0, "menus::program::allow_shortcuts"),
    function<&forbid_shortcuts>(0x62cdf0, "menus::program::forbid_shortcuts"),
    function<&has_direct3d>(0x62ce10, "menus::program::has_direct3d"),
    method<plain<&input::DisplayModes::construct>>(0x62d740, "menus::DisplayModes::construct"),
    method<plain<&input::DisplayModes::destruct>>(0x62d950, "menus::DisplayModes::destruct"),
    method<&mode_count>(0x62d960, "menus::DisplayModes::size"),
    method<plain<&input::DisplayModes::name_of>>(0x62d970, "menus::DisplayModes::name_of"),
    method<plain<&input::DisplayModes::is_offered>>(0x62d9c0, "menus::DisplayModes::is_offered"),
    function<&start_sound>(0x62da40, "menus::program::start_sound"),
};
} // namespace
} // namespace program
std::vector<std::span<const port::Binding>> bindings_of_program() { return {program::kProgram}; }
} // namespace xmn::menus
