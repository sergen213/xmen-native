// Containers, the links to them and the heap of effects. Addresses of Xmen.exe.
#include "effects/bindings.h"
#include "effects/containers.h"
#include "zge/bind.h"

namespace xmn::effects {
namespace {
using port::function;
using port::method;
constexpr port::Binding kContainers[] = {
    method<&destruct_link>(0x46b740, "effects::destruct_link"),
    method<&destruct_place_giver>(0x46b7c0, "effects::destruct_place_giver"),
    method<&Container::construct>(0x46b830, "effects::Container::construct"),
    method<&Container::destruct>(0x46b8d0, "effects::Container::destruct"),
    method<&Container::let_go_of_object>(0x46b940, "effects::Container::let_go_of_object"),
    method<&Container::create_for_child>(0x46b990, "effects::Container::create_for_child"),
    method<&Container::release_at_point>(0x46b6f0, "effects::Container::release_at_point"),
    method<&Container::release_at_bone>(0x46bb40, "effects::Container::release_at_bone"),
    method<&Container::get_matrix>(0x46ba80, "effects::Container::get_matrix"),
    method<&Container::get_matrix_of_bone>(0x46bb70, "effects::Container::get_matrix_of_bone"),
    function<&forget_containers_of>(0x46bc80, "effects::forget_containers_of"),
    function<&allocate_part_memory>(0x46bce0, "effects::allocate_part_memory"),
    function<&release_part_memory>(0x46bd00, "effects::release_part_memory"),
    function<&allocate_definition_memory>(0x46bd10, "effects::allocate_definition_memory"),
    function<&release_definition_memory>(0x46bd30, "effects::release_definition_memory"),
    function<&set_heap_size>(0x46bd40, "effects::set_heap_size"),
    function<&start_heap>(0x46bd50, "effects::start_heap"),
    function<&end_heap>(0x46bdc0, "effects::end_heap"),
};
} // namespace
std::vector<std::span<const port::Binding>> container_bindings() { return {kContainers}; }
} // namespace xmn::effects
