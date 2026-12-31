#include "world/bindings.h"
#include "world/objectives.h"

namespace xmn::world {
namespace {
using port::function;
using port::method;
constexpr port::Binding kObjectives[] = {
    function<&next_end_step>(0x500af0, "world::next_end_step"),
    function<&text_was_shown>(0x500b00, "world::text_was_shown"),
    method<&Objective::fill_in>(0x500b10, "world::Objective::fill_in"),
    method<&Objective::menu_text>(0x5011a0, "world::Objective::menu_text"),
    method<&ObjectiveManager::status_of>(0x500d10, "world::ObjectiveManager::status_of"),
    method<&ObjectiveManager::menu_text_of>(0x501350, "world::ObjectiveManager::menu_text_of"),
    method<&ObjectiveManager::restart_level>(0x5041c0, "world::ObjectiveManager::restart_level"),
    function<&ObjectiveManager::restart_after_fade>(0x503ec0, "world::ObjectiveManager::restart_after_fade"),
    function<&count_words>(0x500c60, "world::count_words"),
    method<&ObjectiveChange::destroy>(0x500cb0, "world::ObjectiveChange::destroy"),
    method<&ObjectiveManager::find>(0x500cd0, "world::ObjectiveManager::find"),
    method<&ObjectiveManager::play>(0x500d20, "world::ObjectiveManager::play"),
    function<&name_of_control>(0x500d70, "world::name_of_control"),
    function<&with_controls>(0x500e30, "world::with_controls"),
    method<&ObjectiveManager::fail>(0x5019b0, "world::ObjectiveManager::fail"),
    method<&ObjectiveManager::fail_at_once>(0x501a50, "world::ObjectiveManager::fail_at_once"),
    method<&ObjectiveManager::fade>(0x501080, "world::ObjectiveManager::fade"),
    method<&ObjectiveManager::clear_texts>(0x501160, "world::ObjectiveManager::clear_texts"),
    method<&ObjectiveManager::darken>(0x501220, "world::ObjectiveManager::darken"),
    method<&ScreenText::construct>(0x501270, "world::ScreenText::construct"),
    method<&ScreenText::destroy>(0x501330, "world::ScreenText::destroy"),
    method<&ObjectiveManager::add_text>(0x501370, "world::ObjectiveManager::add_text"),
    method<&ObjectiveManager::show_text>(0x501410, "world::ObjectiveManager::show_text"),
    method<&MissionState::read>(0x5014e0, "world::MissionState::read"),
    method<&ObjectiveMark::is_on_radar>(0x5018c0, "world::ObjectiveMark::is_on_radar"),
    method<&ObjectiveMark::construct>(0x501900, "world::ObjectiveMark::construct"),
    method<&ObjectiveMark::get_place>(0x501950, "world::ObjectiveMark::get_place"),
    method<&ObjectiveMark::destroy>(0x501980, "world::ObjectiveMark::destroy"),
    method<&ObjectiveManager::show_named_text>(0x501a90, "world::ObjectiveManager::show_named_text"),
    method<&Objective::read>(0x501ac0, "world::Objective::read"),
    method<&MissionState::destruct>(0x5028e0, "world::MissionState::destruct"),
    method<&MissionState::destroy>(0x502940, "world::MissionState::destroy"),
    method<&ObjectiveManager::construct>(0x502980, "world::ObjectiveManager::construct"),
    method<&ObjectiveManager::show_in_menu>(0x5029f0, "world::ObjectiveManager::show_in_menu"),
    method<&Objective::construct>(0x502a60, "world::Objective::construct"),
    method<&Objective::destruct>(0x502af0, "world::Objective::destruct"),
    method<&ObjectiveManager::show_all>(0x502b60, "world::ObjectiveManager::show_all"),
    method<&ObjectiveManager::reset>(0x502bb0, "world::ObjectiveManager::reset"),
    method<&ObjectiveManager::restart>(0x5031c0, "world::ObjectiveManager::restart"),
    function<&show_message>(0x505ed0, "world::show_message"),
    method<&ObjectiveManager::enter_state>(0x502c20, "world::ObjectiveManager::enter_state"),
    method<&ObjectiveManager::destruct>(0x502de0, "world::ObjectiveManager::destruct"),
    method<&ObjectiveManager::load>(0x502f40, "world::ObjectiveManager::load"),
    method<&ObjectiveManager::enter_numbered_state>(0x503170, "world::ObjectiveManager::enter_numbered_state"),
    method<&ObjectiveManager::destroy>(0x503310, "world::ObjectiveManager::destroy"),
    method<&ObjectiveManager::update>(0x503330, "world::ObjectiveManager::update"),
    method<&ObjectiveManager::message>(0x503f80, "world::ObjectiveManager::message"),
};
}
std::vector<std::span<const port::Binding>> objective_bindings() { return {kObjectives}; }
} // namespace xmn::world
