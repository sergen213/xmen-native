#include "effects/bindings.h"
#include "effects/events.h"
#include "effects/original.h"
#include "zge/memory.h"

namespace xmn::effects {
namespace {
using port::function, port::method, port::addr;
namespace hero = heroes::original;

template <class E, addr kPool> EffectElement* make_element(Definition* d, Making* from) {
    from->definition = heroes::keep(d);
    E* const e = static_cast<E*>(guest::ref<zge::ClassPool>(kPool).take())->create(from);
    e->make_modifiers();
    return e;
}
template <addr kTable> Definition* release_definition(Definition* d, uint32_t how) {
    d->table = kTable;
    original::end_definition(d);
    if (how & 1) original::free_definition(d);
    return d;
}
template <class F, addr kPool> F* make_function(heroes::EffectFunctionDefinition* d, uint32_t a, uint32_t b) {
    return static_cast<F*>(guest::ref<zge::ClassPool>(kPool).take())->create(d, a, b);
}
template <addr kTable> FunctionDefinition* release_function(FunctionDefinition* f, uint32_t how) {
    f->table = kTable;
    original::end_function(f);
    if (how & 1) original::free_definition(f);
    return f;
}
void add_readers() {                                       // for the files of scenes
    struct Reader { addr name, read; };
    // Eight of them are still original: Template, LensFlare, Trail, Message, Bloom, Saturation, MotionBlur and the function Template.
    constexpr Reader kReaders[] = {{0x7cf8dc, 0x5f04d0}, {0x7cf8c8, 0x5f0fe0}, {0x7cf8b8, 0x5f8210}, {0x7cf8a4, 0x5f9650}, {0x7cf894, 0x5f7c40}, {0x7cf880, 0x5f6860}, {0x7cf86c, 0x5f4e00},
        {0x7cf858, 0x5f9b50}, {0x7cf848, 0x5f3650}, {0x7cf838, 0x5f27f0}, {0x7cf828, 0x5f3e60}, {0x7cf818, 0x5fa6d0}, {0x7cf804, 0x5f1430}, {0x7cf7f0, 0x5f22d0}, {0x7cf7dc, 0x5f1dd0},
        {0x7cf7cc, 0x5faff0}, {0x7cf7b4, 0x5fb8e0}, {0x7cf79c, 0x5fc890}, {0x7cf784, 0x5fd920}, {0x7cf770, 0x5ef930}, {0x7cf760, 0x5efad0}, {0x7cf750, 0x5efcd0}, {0x7cf744, 0x5efec0},
        {0x7cf734, 0x5f0060}, {0x7cf724, 0x5f0230}, {0x7cf718, 0x5eec40}, {0x7cf710, 0x5eed40}, {0x7cf708, 0x5eee30}};
    for (const Reader& r : kReaders) hero::plain<void(addr, addr)>(0x409b90)(r.name, r.read);
}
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
    method<&GroupDefinition::release>(0x5eda70, "effects::GroupDefinition::release"),
    method<&GroupDefinition::destruct>(0x5eda90, "effects::GroupDefinition::destruct"),
    method<&SoundDefinition::release>(0x5edde0, "effects::SoundDefinition::release"),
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
}
std::vector<std::span<const port::Binding>> bindings() { return {kParts, kFunctions, kDefinitions, kReaders}; }
} // namespace xmn::effects
