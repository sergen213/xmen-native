#include "image/start.h"
#include "effects/original_containers.h"
#include "heroes/trail_element.h"
#include "effects/containers.h"
#include "effects/definitions.h"
#include "effects/bindings.h"
#include "effects/effect.h"
#include "effects/lines.h"
#include "effects/events.h"
#include "effects/screen_elements.h"
#include "heroes/effect_functions.h"
#include "effects/original.h"
#include "effects/system.h"
#include "zge/bind.h"
#include "zge/memory.h"

namespace xmn::effects {
namespace {
using port::function, port::function_std, port::method, port::addr;
namespace hero = heroes::original;

template <class E, addr kPool> EffectElement* make_element(Definition* d, Making* from) {
    from->definition = heroes::keep(d);
    E* const e = static_cast<E*>(guest::ref<zge::ClassPool>(kPool).take())->create(from);
    e->make_modifiers();
    return e;
}
template <addr kTable> Definition* release_definition(Definition* d, uint32_t how) {
    d->table = kTable;
    xmn::effects::Definition::destruct(d);
    if (how & 1) xmn::effects::release_definition_memory(d);
    return d;
}
template <class F, addr kPool> F* make_function(heroes::EffectFunctionDefinition* d, uint32_t a, uint32_t b) {
    return static_cast<F*>(guest::ref<zge::ClassPool>(kPool).take())->create(d, a, b);
}
template <addr kTable> FunctionDefinition* release_function(FunctionDefinition* f, uint32_t how) {
    f->table = kTable;
    FunctionDefinition::destruct(f);
    if (how & 1) xmn::effects::release_definition_memory(f);
    return f;
}
void add_readers() {                                       // for the files of scenes
    struct Reader { addr name, read; };
    constexpr Reader kReaders[] = {{image::text<0x7cf8dc, "DefineVFX_Transform">(), 0x5f04d0}, {image::text<0x7cf8c8, "DefineVFX_Template">(), 0x5f0fe0},
        {image::text<0x7cf8b8, "DefineVFX_Beam">(), 0x5f8210}, {image::text<0x7cf8a4, "DefineVFX_Target">(), 0x5f9650}, {image::text<0x7cf894, "DefineVFX_Group">(), 0x5f7c40},
        {image::text<0x7cf880, "DefineVFX_Emitter">(), 0x5f6860}, {image::text<0x7cf86c, "DefineVFX_Lightning">(), 0x5f4e00}, {image::text<0x7cf858, "DefineVFX_LensFlare">(), 0x5f9b50},
        {image::text<0x7cf848, "DefineVFX_Model">(), 0x5f3650}, {image::text<0x7cf838, "DefineVFX_Light">(), 0x5f27f0}, {image::text<0x7cf828, "DefineVFX_Trail">(), 0x5f3e60},
        {image::text<0x7cf818, "DefineVFX_Sound">(), 0x5fa6d0}, {image::text<0x7cf804, "DefineVFX_Action">(), 0x5f1430}, {image::text<0x7cf7f0, "DefineVFX_Message">(), 0x5f22d0},
        {image::text<0x7cf7dc, "DefineVFX_Director">(), 0x5f1dd0}, {image::text<0x7cf7cc, "DefineVFX_Bloom">(), 0x5faff0}, {image::text<0x7cf7b4, "DefineVFX_Saturation">(), 0x5fb8e0},
        {image::text<0x7cf79c, "DefineVFX_MotionBlur">(), 0x5fc890}, {image::text<0x7cf784, "DefineVFX_ScorchMark">(), 0x5fd920}, {image::text<0x7cf770, "FuncDef_Template">(), 0x5ef930},
        {image::text<0x7cf760, "FuncDef_ADSR">(), 0x5efad0}, {image::text<0x7cf750, "FuncDef_Perlin">(), 0x5efcd0}, {image::text<0x7cf744, "FuncDef_Sin">(), 0x5efec0},
        {image::text<0x7cf734, "FuncDef_Curve">(), 0x5f0060}, {image::text<0x7cf724, "FuncDef_Switch">(), 0x5f0230}, {image::text<0x7cf718, "EnableVFX">(), 0x5eec40},
        {image::text<0x7cf710, "KillVFX">(), 0x5eed40}, {image::text<0x7cf708, "InitVFX">(), 0x5eee30}};
    for (const Reader& r : kReaders) hero::plain<void(addr, addr)>(0x409b90)(r.name, r.read);
}
// A destructor in the table of a part of an object, moved back to the object's start.
template <auto Release, class T, uint32_t Part> T* release_from_part(uint8_t* part, uint32_t how) { return Release(reinterpret_cast<T*>(part - Part), how); }
constexpr port::Binding kParts[] = {
    method<&TransformPart::release>(0x5eef30, "effects::TransformPart::release"),
    method<&TransformPart::join>(0x5edcf0, "effects::TransformPart::join"),
    method<&TransformPart::draw>(0x5ed8a0, "effects::TransformPart::draw"),
    method<&TransformPart::look_for_view>(0x5edec0, "effects::TransformPart::look_for_view"),
    method<&TransformPlace::is_in_view>(0x5ed890, "effects::TransformPlace::is_in_view"),
    method<&TransformPlace::get_matrix>(0x5ed8e0, "effects::TransformPlace::get_matrix"),
    method<&TransformPlace::get_place>(0x5ed900, "effects::TransformPlace::get_place"),
    method<&TransformPlace::matrix>(0x5ed920, "effects::TransformPlace::matrix"),
    method<&TransformPlace::where>(0x5ed940, "effects::TransformPlace::where"),
    method<&TransformPlace::let_go>(0x5ed960, "effects::TransformPlace::let_go"),
    method<&TransformPlace::model>(0x5ed970, "effects::TransformPlace::model"),
    method<&GroupPart::release>(0x5ee0b0, "effects::GroupPart::release"),
    method<&TargetPart::release>(0x5edbe0, "effects::TargetPart::release"),
    method<&release_from_part<&TransformPart::release, TransformPart, 0x10>>(0x5ed9e0, "effects::release_from_part<TransformPart, 0x10>"),
    method<&release_from_part<&TargetPart::release, TargetPart, 0x10>>(0x5ed9f0, "effects::release_from_part<TargetPart, 0x10>"),
    method<&release_from_part<&GroupPart::release, GroupPart, 0x10>>(0x5eda60, "effects::release_from_part<GroupPart, 0x10>"),
    method<&GroupPart::argument>(0x5eda50, "effects::GroupPart::argument"),
    method<&EnableEffectEvent::construct>(0x5edac0, "effects::EnableEffectEvent::construct"),
    method<&KillEffectEvent::construct>(0x5edb20, "effects::KillEffectEvent::construct"),
    method<&EffectMemoryEvent::construct>(0x5edb80, "effects::EffectMemoryEvent::construct"),
    function<&EnableEffectEvent::read>(0x5eec40, "effects::EnableEffectEvent::read"),
    function<&KillEffectEvent::read>(0x5eed40, "effects::KillEffectEvent::read"),
    function<&EffectMemoryEvent::read>(0x5eee30, "effects::EffectMemoryEvent::read"),
    method<&EnableEffectEvent::fire>(0x5ed840, "effects::EnableEffectEvent::fire"),
    method<&KillEffectEvent::fire>(0x5ede50, "effects::KillEffectEvent::fire"),
    method<&world::destroy_event<EnableEffectEvent>>(0x5eefe0, "effects::EnableEffectEvent::destroy"),
    method<&world::destroy_event<KillEffectEvent>>(0x5ef000, "effects::KillEffectEvent::destroy"),
    method<&world::destroy_event<EffectMemoryEvent>>(0x5ef020, "effects::EffectMemoryEvent::destroy"),
    function<&add_readers>(0x5fe540, "effects::add_readers"),
};
constexpr port::Binding kFunctions[] = {
    method<&make_function<heroes::AdsrFunction, 0x8d5ffc>>(0x5ed7e0, "effects::AdsrDefinition::make_function"),
    method<&make_function<heroes::CurveFunction, 0x8d6020>>(0x5ed720, "effects::CurveDefinition::make_function"),
    method<&make_function<heroes::PerlinFunction, 0x8d6044>>(0x5ed660, "effects::PerlinDefinition::make_function"),
    method<&make_function<heroes::SineFunction, 0x8d6068>>(0x5ed6c0, "effects::SineDefinition::make_function"),
    method<&make_function<heroes::TemplateFunction, 0x8d60b0>>(0x5ed600, "effects::TemplateFunctionDefinition::make_function"),
    method<&release_function<original::kTemplateFunctionTable>>(0x5ed630, "effects::TemplateFunctionDefinition::release"),
    function<&define_template_function>(0x5ef930, "effects::define_template_function"),
    method<&make_function<heroes::SwitchFunction, 0x8d608c>>(0x5ed780, "effects::SwitchDefinition::make_function"),
    method<&release_function<original::kAdsrTable>>(0x5ed810, "effects::AdsrDefinition::release"),
    method<&release_function<original::kCurveTable>>(0x5ed750, "effects::CurveDefinition::release"),
    method<&release_function<original::kPerlinTable>>(0x5ed690, "effects::PerlinDefinition::release"),
    method<&release_function<original::kSineTable>>(0x5ed6f0, "effects::SineDefinition::release"),
    method<&release_function<original::kSwitchTable>>(0x5ed7b0, "effects::SwitchDefinition::release"),
    function<&define_adsr>(0x5efad0, "effects::define_adsr"),
    function<&define_perlin>(0x5efcd0, "effects::define_perlin"),
    function<&define_sine>(0x5efec0, "effects::define_sine"),
    function<&define_curve>(0x5f0060, "effects::define_curve"),
    function<&define_switch>(0x5f0230, "effects::define_switch"),
};
constexpr port::Binding kDefinitions[] = {
    method<&make_element<heroes::ActionElement, 0x8d5b98>>(0x5ecc90, "effects::ActionDefinition::make_element"),
    method<&make_element<heroes::TargetElement, 0x8d5f6c>>(0x5ecd80, "effects::TargetDefinition::make_element"),
    method<&make_element<heroes::BeamElement, 0x8d5bc0>>(0x5ecea0, "effects::BeamDefinition::make_element"),
    method<&make_element<heroes::LightElement, 0x8d5e44>>(0x5ecfa0, "effects::LightDefinition::make_element"),
    method<&make_element<heroes::TransformElement, 0x8d5fd8>>(0x5ed0f0, "effects::TransformDefinition::make_element"),
    method<&make_element<heroes::DirectorElement, 0x8d5c08>>(0x5ed240, "effects::DirectorDefinition::make_element"),
    method<&make_element<heroes::MarkElement, 0x8d5f1c>>(0x5ed570, "effects::ScorchMarkDefinition::make_element"),
    method<&make_element<heroes::SoundElement, 0x8d5f40>>(0x5edd80, "effects::SoundDefinition::make_element"),
    method<&LightningDefinition::make_element>(0x5edc00, "effects::LightningDefinition::make_element"),
    method<&release_definition<original::kActionTable>>(0x5ecce0, "effects::ActionDefinition::release"),
    method<&release_definition<original::kTargetTable>>(0x5ece20, "effects::TargetDefinition::release"),
    method<&release_definition<original::kLightTable>>(0x5ecfe0, "effects::LightDefinition::release"),
    method<&release_definition<original::kTransformTable>>(0x5ed210, "effects::TransformDefinition::release"),
    method<&release_definition<original::kDirectorTable>>(0x5ed290, "effects::DirectorDefinition::release"),
    method<&BeamDefinition::release>(0x5ecef0, "effects::BeamDefinition::release"),
    method<&ScorchMarkDefinition::release>(0x5ed5c0, "effects::ScorchMarkDefinition::release"),
    method<&TrailDefinition::release>(0x5ed060, "effects::TrailDefinition::release"),
    method<&make_element<heroes::TrailElement, 0x8d5fb4>>(0x5ed010, "effects::TrailDefinition::make_element"),
    function<&define_trail>(0x5f3e60, "effects::define_trail"),
    method<&GroupDefinition::release>(0x5eda70, "effects::GroupDefinition::release"),
    method<&GroupDefinition::destruct>(0x5eda90, "effects::GroupDefinition::destruct"),
    method<&SoundDefinition::release>(0x5edde0, "effects::SoundDefinition::release"),
    method<&release_from_part<&SoundDefinition::release, SoundDefinition, 0x34>>(0x5eddd0, "effects::release_from_part<SoundDefinition, 0x34>"),
    method<&TransformDefinition::differs>(0x5ed190, "effects::TransformDefinition::differs"),
    method<&SoundDefinition::destruct>(0x5ede00, "effects::SoundDefinition::destruct"),
    method<&LightningDefinition::release>(0x5ef040, "effects::LightningDefinition::release"),
    method<&LightningDefinition::destruct>(0x5eef60, "effects::LightningDefinition::destruct"),
    method<&LightningDefinition::make_vertices>(0x5edf30, "effects::LightningDefinition::make_vertices"),
    method<&VertexStore::create>(0x5ed990, "effects::VertexStore::create"),
    method<&BeamDefinition::construct>(0x5ece50, "effects::BeamDefinition::construct"),
    method<&TransformDefinition::construct>(0x5ed0a0, "effects::TransformDefinition::construct"),
    method<&SoundDefinition::construct>(0x5edd20, "effects::SoundDefinition::construct"),
    method<&TransformDefinition::start>(0x5ed140, "effects::TransformDefinition::start"),
    method<&TransformDefinition::finish>(0x5ed1f0, "effects::TransformDefinition::finish"),
    method<&TransformDefinition::make_part>(0x5ef060, "effects::TransformDefinition::make_part"),
    method<&GroupDefinition::finish>(0x5ecc80, "effects::GroupDefinition::finish"),
    method<&GroupDefinition::make_part>(0x5eda00, "effects::GroupDefinition::make_part"),
    method<&TargetDefinition::make_part>(0x5ecdd0, "effects::TargetDefinition::make_part"),
};
void* take_container(uint32_t) { return original::containers->take(); }
void* take_group_part() { return original::group_parts->take(); }
void put_group_part(GroupPart* p) { original::give_back(p, *original::group_parts); }
template <uint32_t Slot> void tell_giver(PlaceGiver* g) { port::virtual_call<void>(guest::ptr<Part>(guest::to_guest(g) - offsetof(Part, place))->giver.get(), Slot); }
template <uint32_t Slot> uint32_t ask_giver(PlaceGiver* g, addr a, addr b) { return port::virtual_call<uint32_t>(guest::ptr<Part>(guest::to_guest(g) - offsetof(Part, place))->giver.get(), Slot, a, b); }
template <uint32_t Slot> uint32_t ask_giver(PlaceGiver* g, addr a) { return port::virtual_call<uint32_t>(guest::ptr<Part>(guest::to_guest(g) - offsetof(Part, place))->giver.get(), Slot, a); }
template <uint32_t Slot> uint32_t ask_giver(PlaceGiver* g) { return port::virtual_call<uint32_t>(guest::ptr<Part>(guest::to_guest(g) - offsetof(Part, place))->giver.get(), Slot); }
uint32_t is_giver_on(PlaceGiver* g) { return is_part_on(guest::ptr<Part>(guest::to_guest(g) - offsetof(Part, place))); }
Effect* construct_effect(Effect* e, Order* o) { return e->construct(o); }
void destruct_effect(Effect* e) { e->destruct(); }
void start_effect(Effect* e) { e->start(); }
void add_function(Effect* e, FunctionInstance* f) { e->add_function(f); }
void hold_definition(Definition* d) { d->hold(); }
void hold_function(FunctionDefinition* f) { f->hold(); }
void let_go_of_definition(Definition* d) { d->let_go(); }
constexpr port::Binding kEffects[] = {
    port::registers_std<&construct_effect, port::At::Eax, port::At::Esi, port::At::Stack>(0x44e030, "effects::Effect::construct"),
    method<&Effect::release>(0x44e1f0, "effects::Effect::release"),
    method<&destruct_effect>(0x44e220, "effects::Effect::destruct"),
    port::registers<&start_effect, port::At::None, port::At::Eax>(0x44e3a0, "effects::Effect::start"),
    port::registers<&add_function, port::At::None, port::At::Eax, port::At::Edi>(0x44e4a0, "effects::Effect::add_function"),
    method<&Effect::function_named>(0x44e530, "effects::Effect::function_named"),
    method<&Effect::advance>(0x44e570, "effects::Effect::advance"),
    method<&Effect::look_for_view>(0x44e6a0, "effects::Effect::look_for_view"),
    method<&Effect::add_target>(0x44e750, "effects::Effect::add_target"),
    method<&Effect::set_tag>(0x44e7f0, "effects::Effect::set_tag"),
    method<&Effect::clear_mask>(0x44e890, "effects::Effect::clear_mask"),
    method<&Effect::turn_on>(0x44e8b0, "effects::Effect::turn_on"),
    method<&Effect::turn>(0x44e8d0, "effects::Effect::turn"),
    method<&Effect::stop>(0x44e950, "effects::Effect::stop"),
    method<&Effect::restart>(0x44ea10, "effects::Effect::restart"),
    method<&Effect::set_vector>(0x44ebb0, "effects::Effect::set_vector"),
    method<&Effect::get_matrix>(0x44d7d0, "effects::Effect::get_matrix"),
    method<&Effect::matrix>(0x44d890, "effects::Effect::matrix"),
    method<&Effect::get_place>(0x44dcf0, "effects::Effect::get_place"),
    method<&Effect::where>(0x44dd40, "effects::Effect::where"),
    method<&EffectGiver::is_in_view>(0x44d7a0, "effects::EffectGiver::is_in_view"),
    method<&EffectGiver::get_matrix>(0x44d720, "effects::EffectGiver::get_matrix"),
    method<&EffectGiver::get_place>(0x44d740, "effects::EffectGiver::get_place"),
    method<&EffectGiver::matrix>(0x44d760, "effects::EffectGiver::matrix"),
    method<&EffectGiver::where>(0x44d780, "effects::EffectGiver::where"),
    method<&EffectGiver::model>(0x44d700, "effects::EffectGiver::model"),
    method<&EffectGiver::let_go>(0x44e9e0, "effects::EffectGiver::let_go"),
    function<&find_effect>(0x44ea60, "effects::find_effect"),
    function<&mask_of>(0x44f6f0, "effects::mask_of"),
    method<&forget_reference>(0x44f790, "effects::forget_reference"),
    method<&set_reference>(0x44f7b0, "effects::set_reference"),
    function<&draw_effect>(0x44dfa0, "effects::draw_effect"),
    function<&tell_effect_that_holder_is_gone>(0x44dff0, "effects::tell_effect_that_holder_is_gone"),
    function<&take_container>(0x44ddf0, "effects::take_container"),
    method<&VectorValue::release>(0x44d510, "effects::VectorValue::release"),
    method<&VectorsModifier::release>(0x44d560, "effects::VectorsModifier::release"),
    method<&TargetsModifier::release>(0x44d590, "effects::TargetsModifier::release"),
    method<&TargetsModifier::update>(0x44f690, "effects::TargetsModifier::update"),
    method<&NumberModifier::release_tag>(0x44d5c0, "effects::NumberModifier::release_tag"),
    method<&NumberModifier::release_mask>(0x44d5e0, "effects::NumberModifier::release_mask"),
    method<&FunctionInstance::construct>(0x476ad0, "effects::FunctionInstance::construct"),
    method<&FunctionInstance::destruct>(0x476bb0, "effects::FunctionInstance::destruct"),
    method<&FunctionInstance::step>(0x476a60, "effects::FunctionInstance::step"),
    method<&FunctionInstance::write>(0x476be0, "effects::FunctionInstance::write"),
    method<&Definition::construct>(0x45e190, "effects::Definition::construct"),
    method<&MovedNumber::construct>(0x4794c0, "effects::MovedNumber::construct"),
    method<&FunctionDefinition::construct>(0x479520, "effects::FunctionDefinition::construct"),
    method<&FunctionDefinition::destruct>(0x4795b0, "effects::FunctionDefinition::destruct"),
    method<&hold_function>(0x4795d0, "effects::FunctionDefinition::hold"),
    function<&FunctionDefinition::find>(0x4795f0, "effects::FunctionDefinition::find"),
    method<&Definition::destruct>(0x45e220, "effects::Definition::destruct"),
    method<&hold_definition>(0x45e2c0, "effects::Definition::hold"),
    method<&let_go_of_definition>(0x45e2d0, "effects::Definition::let_go"),
    function<&Definition::find>(0x45e2e0, "effects::Definition::find"),
    method<&Definition::note_whether_endless>(0x45e150, "effects::Definition::note_whether_endless"),
    method<&Definition::make_plain_part>(0x45e340, "effects::Definition::make_plain_part"),
};
constexpr port::Binding kTree[] = {
    method<&visit_children>(0x44d3d0, "effects::visit_children"),
    method<&construct_part>(0x44efc0, "effects::construct_part"),
    method<&release_part>(0x44f020, "effects::release_part"),
    method<&destruct_part>(0x44f070, "effects::destruct_part"),
    method<&modifier_of_part>(0x44f0a0, "effects::modifier_of_part"),
    method<static_cast<void (*)(Part*)>(&effects::make_element)>(0x44f100, "effects::make_element"),
    method<&update_part>(0x44f160, "effects::update_part"),
    method<&collect_from_children>(0x44d6b0, "effects::collect_from_children"),
    method<&join_part>(0x44d6d0, "effects::join_part"),
    method<&let_go_of_part>(0x44f470, "effects::let_go_of_part"),
    method<&is_part_on>(0x44f540, "effects::is_part_on"),
    method<&part_is_done>(0x44f510, "effects::part_is_done"),
    method<static_cast<uint32_t (*)(PlaceGiver*)>(&ask_giver<1>)>(0x44d610, "effects::ask_giver_is_in_view"),
    method<static_cast<uint32_t (*)(PlaceGiver*, addr, addr)>(&ask_giver<2>)>(0x44d640, "effects::ask_giver_get_matrix"),
    method<static_cast<uint32_t (*)(PlaceGiver*, addr, addr)>(&ask_giver<3>)>(0x44d650, "effects::ask_giver_get_place"),
    method<static_cast<uint32_t (*)(PlaceGiver*, addr)>(&ask_giver<4>)>(0x44d660, "effects::ask_giver_matrix"),
    method<static_cast<uint32_t (*)(PlaceGiver*, addr)>(&ask_giver<5>)>(0x44d670, "effects::ask_giver_where"),
    method<static_cast<uint32_t (*)(PlaceGiver*)>(&ask_giver<11>)>(0x44d690, "effects::ask_giver_model"),
    method<&is_giver_on>(0x44d620, "effects::is_giver_on"),
    function<&take_group_part>(0x44dd70, "effects::take_group_part"),
    function<&put_group_part>(0x44dda0, "effects::put_group_part"),
};
constexpr port::Binding kVisitors[] = {
    function<&visitors::update>(0x44de50, "effects::visitors::update"),
    function<&visitors::draw>(0x44de70, "effects::visitors::draw"),
    function<&visitors::drop_pictures>(0x44dea0, "effects::visitors::drop_pictures"),
    function<&visitors::stop>(0x44deb0, "effects::visitors::stop"),
    function<&visitors::forget_effects>(0x44ded0, "effects::visitors::forget_effects"),
    method<&forget_part_effects>(0x44f410, "effects::forget_part_effects"),
    function<&let_go_of_all_effects>(0x41fc10, "effects::let_go_of_all_effects"),
    function<&stop_effect_of_moved_holder>(0x43c790, "effects::stop_effect_of_moved_holder"),
    method<&delete_order>(0x43b260, "effects::Order.delete"),
    function<&visitors::restart>(0x44def0, "effects::visitors::restart"),
    function<&visitors::let_go>(0x44df10, "effects::visitors::let_go"),
    function<&visitors::finish>(0x44df30, "effects::visitors::finish"),
    function<&visitors::begin>(0x44df50, "effects::visitors::begin"),
    function<&visitors::ask>(0x44df70, "effects::visitors::ask"),
    function<&visitors::collect>(0x44df80, "effects::visitors::collect"),
};
constexpr port::Binding kLines[] = {
    function<&curve_length>(0x44c0f0, "effects::curve_length"),
    port::registers<&nearest_on_curve, port::At::Xmm0, port::At::Eax, port::At::Edx, port::At::Esi, port::At::Ebx>(0x44c430, "effects::nearest_on_curve"),
    function<&height_above>(0x44c7c0, "effects::height_above"),
    function<&construct_plane>(0x44c7e0, "effects::construct_plane"),
    function<&look_at>(0x44c830, "effects::look_at"),
    function<&closest_on_segment>(0x44ca90, "effects::closest_on_segment"),
    function<&closest_between>(0x44cc00, "effects::closest_between"),
    function<&set_path_precision>(0x44cdd0, "effects::set_path_precision"),
    function<&reset_path_precision>(0x44cde0, "effects::reset_path_precision"),
    function<&widen>(0x475a00, "effects::widen"),
    function<&box_around>(0x475a30, "effects::box_around"),
    function<&project>(0x45dd80, "effects::project"),
    function<&put_on_screen>(0x45de30, "effects::put_on_screen"),
    method<&read_place_of>(0x45e380, "effects::read_place_of"),
};
constexpr port::Binding kReaders[] = {
    function<&find_function>(0x5ee0d0, "effects::find_function"),
    function<&read_choice>(0x5ee230, "effects::read_choice"),
    function<&read_short>(0x5ee340, "effects::read_short"),
    function<&read_material>(0x5ee470, "effects::read_material"),
    function<&read_definition>(0x5ee620, "effects::read_definition"),
    function<&read_group>(0x5ee760, "effects::read_group"),
    function<&read_material_list>(0x5ee880, "effects::read_material_list"),
    function<&read_particles>(0x5ee9a0, "effects::read_particles"),
    function<&read_geometry>(0x5eeaf0, "effects::read_geometry"),
    port::registers<&read_placement, port::At::Eax, port::At::Eax, port::At::Stack>(0x5ef0c0, "effects::read_placement"),
    function<&define_transform>(0x5f04d0, "effects::define_transform"),
    function<&define_action>(0x5f1430, "effects::define_action"),
    function<&define_director>(0x5f1dd0, "effects::define_director"),
    function<&define_light>(0x5f27f0, "effects::define_light"),
    function<&define_model>(0x5f3650, "effects::define_model"),
    function<&define_lightning>(0x5f4e00, "effects::define_lightning"),
    function<&define_emitter>(0x5f6860, "effects::define_emitter"),
    function<&define_group>(0x5f7c40, "effects::define_group"),
    function<&define_beam>(0x5f8210, "effects::define_beam"),
    function<&define_target>(0x5f9650, "effects::define_target"),
    function<&define_sound>(0x5fa6d0, "effects::define_sound"),
    function<&define_scorch_mark>(0x5fd920, "effects::define_scorch_mark"),
};
// What kind of element a definition describes (its virtual function 2), of the classes that only answer that here.
template <uint32_t Kind> uint32_t kind_of_element(const Definition*) { return Kind; }
// The definitions that order something over the whole picture, the two that show nothing, and their elements.
template <class E> uint32_t size_of_element(const E*) { return sizeof(E); }
constexpr port::Binding kScreen[] = {
    function<&define_template>(0x5f0fe0, "effects::define_template"),
    function<&define_message>(0x5f22d0, "effects::define_message"),
    function<&define_bloom>(0x5faff0, "effects::define_bloom"),
    function<&define_saturation>(0x5fb8e0, "effects::define_saturation"),
    function<&define_motion_blur>(0x5fc890, "effects::define_motion_blur"),
    function<&define_lens_flare>(0x5f9b50, "effects::define_lens_flare"),
    method<&release_definition<original::kTemplateTable>>(0x5ecd50, "effects::TemplateDefinition::release"),
    method<&release_definition<original::kMessageTable>>(0x5ed310, "effects::MessageDefinition::release"),
    method<&release_definition<original::kBloomTable>>(0x5ed380, "effects::BloomDefinition::release"),
    method<&release_definition<original::kSaturationTable>>(0x5ed460, "effects::SaturationDefinition::release"),
    method<&release_definition<original::kMotionBlurTable>>(0x5ed540, "effects::MotionBlurDefinition::release"),
    method<&release_definition<original::kLensFlareTable>>(0x5ecf70, "effects::LensFlareDefinition::release"),
    method<&make_element<TemplateElement, 0x8d5f90>>(0x5ecd10, "effects::TemplateDefinition::make_element"),
    method<&make_element<MessageElement, 0x8d5e8c>>(0x5ed2c0, "effects::MessageDefinition::make_element"),
    method<&make_element<BloomElement, 0x8d5be4>>(0x5ed340, "effects::BloomDefinition::make_element"),
    method<&make_element<SaturationElement, 0x8d5ef8>>(0x5ed410, "effects::SaturationDefinition::make_element"),
    method<&make_element<MotionBlurElement, 0x8d5ed4>>(0x5ed4f0, "effects::MotionBlurDefinition::make_element"),
    method<&make_element<LensFlareElement, 0x8d5e20>>(0x5ecf30, "effects::LensFlareDefinition::make_element"),
    method<&kind_of_element<17>>(0x5ed530, "effects::MotionBlurDefinition::kind"),
    method<zge::plain<&TemplateElement::create>>(0x5be7f0, "effects::TemplateElement::create"),
    method<zge::plain<&MessageElement::create>>(0x5bd2c0, "effects::MessageElement::create"),
    method<zge::plain<&BloomElement::create>>(0x5b9ec0, "effects::BloomElement::create"),
    method<zge::plain<&SaturationElement::create>>(0x5bdc60, "effects::SaturationElement::create"),
    method<zge::plain<&MotionBlurElement::create>>(0x5bda50, "effects::MotionBlurElement::create"),
    method<zge::plain<&LensFlareElement::create>>(0x5bb620, "effects::LensFlareElement::create"),
    method<zge::plain<&BloomElement::update>>(0x5b9fc0, "effects::BloomElement::update"),
    method<zge::plain<&SaturationElement::update>>(0x5bde20, "effects::SaturationElement::update"),
    method<zge::plain<&MotionBlurElement::update>>(0x5bdb80, "effects::MotionBlurElement::update"),
    method<zge::plain<&BloomElement::value_to_write>>(0x5b9f30, "effects::BloomElement::value_to_write"),
    method<zge::plain<&SaturationElement::value_to_write>>(0x5bdda0, "effects::SaturationElement::value_to_write"),
    method<zge::plain<&MotionBlurElement::value_to_write>>(0x5bdb50, "effects::MotionBlurElement::value_to_write"),
    method<zge::plain<&TemplateElement::release>>(0x5be840, "effects::TemplateElement::release"),
    method<zge::plain<&MessageElement::release>>(0x5bd310, "effects::MessageElement::release"),
    method<zge::plain<&BloomElement::release>>(0x5ba060, "effects::BloomElement::release"),
    method<zge::plain<&SaturationElement::release>>(0x5bdec0, "effects::SaturationElement::release"),
    method<zge::plain<&MotionBlurElement::release>>(0x5bdc20, "effects::MotionBlurElement::release"),
    method<zge::plain<&LensFlareElement::release>>(0x5bb790, "effects::LensFlareElement::release"),
    method<&size_of_element<TemplateElement>>(0x5bb610, "effects::TemplateElement::size"),
    method<&size_of_element<BloomElement>>(0x5b9fb0, "effects::BloomElement::size"),
    method<&size_of_element<SaturationElement>>(0x549790, "effects::SaturationElement::size"),
    method<&size_of_element<MotionBlurElement>>(0x5bdb70, "effects::MotionBlurElement::size"),
};
constexpr port::Binding kSystem[] = {
    method<&kind_of_element<8>>(0x5ecdc0, "effects::TargetDefinition::kind"),
    method<&kind_of_element<12>>(0x5eccd0, "effects::ActionDefinition::kind"),
    method<&kind_of_element<13>>(0x5ed280, "effects::DirectorDefinition::kind"),
    method<&kind_of_element<14>>(0x5ed300, "effects::MessageDefinition::kind"),
    method<&kind_of_element<16>>(0x5ed450, "effects::SaturationDefinition::kind"),
    method<&kind_of_element<18>>(0x5ed5b0, "effects::ScorchMarkDefinition::kind"),
    port::registers<xmn::zge::plain<&Order::copy>, port::At::None, port::At::Eax, port::At::Edx>(0x44d410, "effects::Order.copy"),
    method<&tell_giver<6>>(0x44d680, "effects::tell_giver_6"),
    port::registers<xmn::zge::plain<&Effect::find_world>, port::At::None, port::At::Edi, port::At::Esi>(0x44d8c0, "effects::Effect::find_world"),
    method<&VectorsModifier::destruct>(0x44ee20, "effects::VectorsModifier::destruct"),
    port::registers_std<xmn::zge::plain<&VectorsModifier::set>, port::At::Eax, port::At::Eax, port::At::Stack, port::At::Ebx>(0x44eef0, "effects::VectorsModifier::set"),
    method<&drop_part_pictures>(0x44f0d0, "effects::drop_part_pictures"),
    method<&draw_part_and_children>(0x44f3a0, "effects::draw_part_and_children"),
    method<&stop_part>(0x44f3d0, "effects::stop_part"),
    method<&restart_part>(0x44f440, "effects::restart_part"),
    method<&finish_part>(0x44f4a0, "effects::finish_part"),
    method<&begin_part>(0x44f4e0, "effects::begin_part"),
    port::registers<xmn::zge::plain<&TargetsModifier::add>, port::At::None, port::At::Edi, port::At::Esi>(0x44f560, "effects::TargetsModifier::add"),
    method<&TargetsModifier::destruct>(0x44f5b0, "effects::TargetsModifier::destruct"),
    function<&start_effects>(0x41fa20, "effects::start_effects"),
    function<&end_effects>(0x41fad0, "effects::end_effects"),
    function<&make_definition_vertices>(0x41fb60, "effects::make_definition_vertices"),
    function<+[] { set_effects_start_at_once(false); }>(0x41fbf0, "effects::hold_new_effects"),
    function<+[] { set_effects_start_at_once(true); }>(0x41fc00, "effects::start_new_effects_at_once"),
    function<&release_effects>(0x41fcf0, "effects::release_effects"),
    function<&update_effects>(0x420010, "effects::update_effects"),
    function<&effect_texture>(0x420270, "effects::effect_texture"),
    function<&set_effect_speed>(0x4202d0, "effects::set_effect_speed"),
    function<&switch_effects_of>(0x4202e0, "effects::switch_effects_of"),
    function_std<&destroy_listed>(0x420360, "effects::destroy_listed"),
};
}
std::vector<std::span<const port::Binding>> bindings() {
    std::vector<std::span<const port::Binding>> all{kParts, kFunctions, kDefinitions, kReaders, kScreen, kEffects, kTree, kVisitors, kLines, kSystem};
    for (const auto table : container_bindings()) all.push_back(table);
    return all;
}
} // namespace xmn::effects

// ---- class tables (image/start.h): where the code expects them, their classes, and what each entry runs, by name
namespace xmn::effects {
namespace {
const image::Type zccMemFreeList_type{".?AVzccMemFreeList@@"};
const image::Type _ZsortedListNode_type{".?AU_ZsortedListNode@@"};
const image::Type zccDirectorEvent_type{".?AVzccDirectorEvent@@", {{&zccMemFreeList_type, 4}, {&_ZsortedListNode_type, 4}}, 0x8baf90};
const image::Type VFXEvent_Enable_type{".?AVVFXEvent_Enable@@", {{&zccDirectorEvent_type}}};
const image::Type Sound_SetObj_type{".?AVSetObj@Sound@@", {}, 0x8231b8};
const image::Type VFXInstanceInfo_type{".?AVVFXInstanceInfo@@"};
const image::Type VFXElementDef_Model_type{".?AVVFXElementDef_Model@@"};
const image::Type VFXElementDef_Emitter_type{".?AVVFXElementDef_Emitter@@"};
const image::Table sound_set_base_table{original::kSoundSetBaseTable, &Sound_SetObj_type, {image::bound("world::SoundSet::destroy")}};
const image::Table order_table{original::kOrderTable, &VFXInstanceInfo_type, {image::bound("effects::Order.delete")}};
const image::Table model_definition_table{original::kModelTable, &VFXElementDef_Model_type, {image::bound("heroes::release_model_definition"), image::bound("heroes::make_model_element"), image::none, image::bound("zge::ignore_two"), image::bound("zge::ignore_two"), image::bound("effects::Definition::make_plain_part"), image::bound("world::ignore_one"), image::bound("effects::differs_in_type"), image::bound("world::ignore"), image::bound("effects::Definition::note_whether_endless")}};
const image::Table emitter_definition_table{original::kEmitterTable, &VFXElementDef_Emitter_type, {image::bound("heroes::EmitterDefinition::release"), image::bound("heroes::EmitterDefinition::make_element"), image::none, image::bound("zge::ignore_two"), image::bound("zge::ignore_two"), image::bound("effects::Definition::make_plain_part"), image::bound("world::ignore_one"), image::bound("effects::differs_in_type"), image::bound("world::ignore"), image::bound("heroes::EmitterDefinition::look_at_time")}};
const image::Table enable_effect_event_table{EnableEffectEvent::kTable, &VFXEvent_Enable_type, {image::bound("effects::EnableEffectEvent::destroy"), image::bound("effects::EnableEffectEvent::fire"), image::bound("world::ignore_one")}};
} // namespace
} // namespace xmn::effects
