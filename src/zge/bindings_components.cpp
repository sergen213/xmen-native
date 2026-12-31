// Components: hub and registry.
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/components.h"
#include "zge/text.h"

namespace xmn::zge {
struct ComponentVisit;
struct ComponentSearch;
struct NumberSearch;
struct Delivery;
struct ModelWithExtra;
struct LightWithExtra;
int by_first_word(const Ptr<uint32_t>*, const Ptr<uint32_t>*);
int visit_entry(ComponentEntry*, ComponentVisit*);
int visit_class(ComponentClass*, ComponentVisit*);
int sort_class(ComponentClass*);
int search_number(ComponentClass*, NumberSearch*);
int search_class(ComponentClass*, ComponentSearch*);
int search_entry(ComponentEntry*, ComponentSearch*);
int deliver(Component*, const Delivery*);
int make_for_object(GraphicObject*, ComponentRegistry*);
int make_for_model(ModelWithExtra*, ComponentRegistry*);
int make_for_light(LightWithExtra*, ComponentRegistry*);
int end_component(Component*, ComponentRegistry*);
namespace {
using port::At;
using port::function;
using port::method;
using port::registers;
using port::registers_std;

constexpr port::Binding kHub[] = {
    function<&by_first_word>(0x43a190, "zge::by_first_word"),
    function<&visit_entry>(0x43a1b0, "zge::visit_component"),
    function<&visit_class>(0x43a1e0, "zge::visit_component_class"),
    function<&sort_class>(0x43a210, "zge::sort_component_class"),
    function<&search_number>(0x43a270, "zge::search_component_number"),
    function<&search_entry>(0x43a240, "zge::search_component_entry"),
    function<&search_class>(0x43a2b0, "zge::search_component_class"),
    function<&deliver>(0x43a2e0, "zge::deliver_message"),
    registers<plain<&ComponentHub::create>, At::Eax, At::Esi>(0x43a300, "zge::ComponentHub.create"),
    registers<plain<&ComponentHub::destroy>, At::None, At::Esi>(0x43a3b0, "zge::ComponentHub.destroy"),
    method<plain<&ComponentHub::add>>(0x43a440, "zge::ComponentHub.add"),
    method<plain<&ComponentHub::remove>>(0x43a550, "zge::ComponentHub.remove"),
    method<plain<&ComponentHub::listen>>(0x43a6c0, "zge::ComponentHub.listen"),
    method<plain<&ComponentHub::leave>>(0x43a710, "zge::ComponentHub.leave"),
    method<plain<&ComponentHub::listens>>(0x43a750, "zge::ComponentHub.listens"),
    registers<plain<&ComponentHub::apply_additions>, At::None, At::Edi>(0x43a8e0, "zge::ComponentHub.apply_additions"),
    registers_std<plain<&ComponentHub::apply_removals>, At::None, At::Stack>(0x43a990, "zge::ComponentHub.apply_removals"),
    registers<plain<&ComponentHub::search_classes>, At::None, At::Eax, At::Esi>(0x43acf0, "zge::ComponentHub.search_classes"),
    method<plain<pick<Component*(uint32_t, uint32_t) const>(&ComponentHub::find)>>(0x43ab30, "zge::ComponentHub.find_in_class"),
    method<plain<pick<Component*(uint32_t) const>(&ComponentHub::find)>>(0x43abd0, "zge::ComponentHub.find"),
    method<plain<pick<void(uint32_t, addr, void*)>(&ComponentHub::visit)>>(0x43ac50, "zge::ComponentHub.visit"),
    method<plain<&ComponentHub::visit_all>>(0x43ad50, "zge::ComponentHub.visit_all"),
    method<plain<&ComponentHub::send_to>>(0x43adf0, "zge::ComponentHub.send_to"),
    method<plain<&ComponentHub::send>>(0x43ae50, "zge::ComponentHub.send"),
    registers_std<plain<&ComponentHub::wait_to_add>, At::None, At::Esi, At::Stack>(0x43a780, "zge::ComponentHub.wait_to_add"),
    registers_std<plain<&ComponentHub::visit_entries>, At::None, At::Eax, At::Stack, At::Ecx, At::Edx>(0x43ac90, "zge::ComponentHub.visit_entries"),
};

// Forms in which the original has make(): with the name of the class, and one for each kind of source.
Component* make_by_name(ComponentRegistry* r, const char* class_name, const char* name, addr object) { return r->make(name_hash(0, class_name), name, SourceOf(&ComponentSource::object, guest::ptr(object))); }
Component* make_from_object(ComponentRegistry* r, addr object, uint32_t class_name, const char* name) { return r->make(class_name, name, SourceOf(&ComponentSource::object, guest::ptr(object))); }
Component* make_from_emitter(ComponentRegistry* r, addr emitter, uint32_t class_name, const char* name) { return r->make(class_name, name, SourceOf(&ComponentSource::emitter, guest::ptr(emitter))); }
Component* make_from_light(ComponentRegistry* r, addr light, uint32_t class_name, const char* name) { return r->make(class_name, name, SourceOf(&ComponentSource::light, guest::ptr(light))); }
Component* make_from(ComponentRegistry* r, uint32_t class_name, const char* name, const ComponentSource* s, uint32_t number) { return r->make(class_name, name, s, number); }
Component* make_named_from(ComponentRegistry* r, const char* class_name, const char* name, const ComponentSource* s, uint32_t number) { return r->make(name_hash(0, class_name), name, s, number); }
void end_link(ComponentRegistry* r, Component* c) { r->forget(c); }
uint32_t tell(uint32_t number, ComponentRegistry* r) {
    Component* const c = r->hub.find(number);
    return c ? port::virtual_call<uint32_t>(c, Component::Tell) : 0;
}
constexpr port::Binding kRegistry[] = {
    method<plain<&ComponentRegistry::create>>(0x41d910, "zge::ComponentRegistry.create"),
    method<plain<&ComponentRegistry::destroy>>(0x41d9a0, "zge::ComponentRegistry.destroy"),
    function<&make_for_model>(0x41da00, "zge::make_for_model"),
    function<&make_for_light>(0x41dae0, "zge::make_for_light"),
    function<&make_for_object>(0x41dba0, "zge::make_for_object"),
    function<&end_component>(0x41dbe0, "zge::end_component"),
    registers<plain<&ComponentRegistry::remember>, At::None, At::Esi, At::Edi>(0x41dc00, "zge::ComponentRegistry.remember"),
    method<&end_link>(0x41dc40, "zge::ComponentRegistry.forget"),
    method<plain<&ComponentRegistry::add_class>>(0x41dca0, "zge::ComponentRegistry.add_class"),
    method<plain<&ComponentRegistry::remove_class>>(0x41dd10, "zge::ComponentRegistry.remove_class"),
    method<&make_by_name>(0x41dd60, "zge::ComponentRegistry.make_by_name"),
    registers_std<&make_from_object, At::Eax, At::Esi, At::Ecx, At::Edx>(0x41dd90, "zge::ComponentRegistry.make_from_object"),
    registers_std<&make_from_emitter, At::Eax, At::Esi, At::Ecx, At::Edx>(0x41de10, "zge::ComponentRegistry.make_from_emitter"),
    registers_std<&make_from_light, At::Eax, At::Esi, At::Ecx, At::Edx>(0x41de90, "zge::ComponentRegistry.make_from_light"),
    method<&make_named_from>(0x41df10, "zge::ComponentRegistry.make_named"),
    method<&make_from>(0x41df40, "zge::ComponentRegistry.make"),
    method<plain<&ComponentRegistry::end>>(0x41dfb0, "zge::ComponentRegistry.end"),
    registers<plain<&ComponentRegistry::collect>, At::None, At::Edi>(0x41e010, "zge::ComponentRegistry.collect"),
    method<plain<&ComponentRegistry::make_for_level>>(0x41e130, "zge::ComponentRegistry.make_for_level"),
    method<plain<&ComponentRegistry::end_made>>(0x41e290, "zge::ComponentRegistry.end_made"),
    method<plain<&ComponentRegistry::end_all>>(0x41e300, "zge::ComponentRegistry.end_all"),
    method<plain<&ComponentRegistry::cancel_end>>(0x41e080, "zge::ComponentRegistry.cancel_end"),
    function<&tell>(0x41e320, "zge::tell_component"),
};
} // namespace
std::vector<std::span<const port::Binding>> component_bindings() { return {kHub, kRegistry}; }
} // namespace xmn::zge
