// Rooms of the level, the lights of an object, parts of visual effects.
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/object_lights.h"
#include "zge/vfx_element.h"
#include "zge/zones.h"

namespace xmn::zge {
void find_strength(uint32_t, const Light*, const Vector*, const GraphicObject*, ObjectLights*);
Vector* direction_from(const Vector*, const Light*, ObjectLights*, uint32_t);
namespace {
using port::At;
using port::function;
using port::method;
using port::registers;
constexpr port::Binding kZoneFiles[] = {
    registers<&planes_of, At::Eax, At::Eax, At::Edx>(0x475b60, "zge::planes_of"),
    function<&create_zone>(0x4771b0, "zge::create_zone"),
    function<&read_zone>(0x477260, "zge::read_zone"),
    function<&start_zones>(0x4776e0, "zge::start_zones"),
    function<&remove_zones>(0x477760, "zge::remove_zones"),
    function<&find_unseen_zones>(0x477980, "zge::find_unseen_zones"),
};
constexpr port::Binding kObjectLights[] = {
    registers<&create_lights, At::None, At::Esi>(0x475520, "zge::create_lights"),
    registers<&lights_of, At::Eax, At::Eax>(0x475590, "zge::lights_of"),
    registers<&shadow_direction, At::None, At::Esi, At::Edi>(0x475690, "zge::shadow_direction"),
    function<&set_light_colour>(0x475740, "zge::set_light_colour"),
    function<&forget_lights>(0x475780, "zge::forget_lights"),
    registers<&direction_from, At::Eax, At::Ebx, At::Esi, At::Edi>(0x476c50, "zge::direction_from"),
    registers<&light_direction, At::Eax, At::Eax>(0x476dd0, "zge::light_direction"),
    function<&find_strengths>(0x477000, "zge::find_strengths"),
    registers<&find_strength, At::None, At::Ebx, At::Esi, At::Edi>(0x477050, "zge::find_strength"),
};
constexpr port::Binding kVfxElements[] = {
    method<plain<&VfxElement::ask_4>>(0x4757e0, "zge::VfxElement.ask_4"),
    method<plain<&VfxElement::ask_3>>(0x4757f0, "zge::VfxElement.ask_3"),
    method<plain<&VfxElement::ask_5>>(0x475810, "zge::VfxElement.ask_5"),
    method<plain<&VfxElement::create>>(0x475860, "zge::VfxElement.create"),
    method<plain<&VfxElement::end>>(0x4758e0, "zge::VfxElement.end"),
    method<plain<&VfxElement::destroy>>(0x4758a0, "zge::VfxElement.destroy"),
    method<plain<&VfxElement::file_of_source>>(0x4757a0, "zge::VfxElement.file_of_source"),
    method<plain<&VfxElement::source_flag_16>>(0x4757b0, "zge::VfxElement.source_flag_16"),
    method<plain<&VfxElement::ask_2>>(0x4757c0, "zge::VfxElement.ask_2"),
    method<plain<&VfxElement::hand_on_2>>(0x475820, "zge::VfxElement.hand_on_2"),
    method<plain<&VfxElement::hand_on_3>>(0x475830, "zge::VfxElement.hand_on_3"),
    method<plain<&VfxElement::ask_7>>(0x475840, "zge::VfxElement.ask_7"),
    method<plain<&VfxElement::running_modifier>>(0x475910, "zge::VfxElement.running_modifier"),
    method<plain<&VfxElement::make_modifiers>>(0x475940, "zge::VfxElement.make_modifiers"),
    method<plain<&VfxElement::update_modifiers>>(0x4759a0, "zge::VfxElement.update_modifiers"),
};
} // namespace
std::vector<std::span<const port::Binding>> zone_bindings() { return {kZoneFiles, kObjectLights, kVfxElements}; }
} // namespace xmn::zge
