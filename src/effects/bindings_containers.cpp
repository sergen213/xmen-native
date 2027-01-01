// Containers, the links to them and the heap of effects. Addresses of Xmen.exe.
#include "image/start.h"
#include "effects/original_containers.h"
#include "effects/bindings.h"
#include "effects/containers.h"
#include "effects/ends.h"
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
    method<&Container::get_place>(0x46bb00, "effects::Container::get_place"),
    method<&Container::get_place_of_bone>(0x46bc00, "effects::Container::get_place_of_bone"),
    function<&forget_containers_of>(0x46bc80, "effects::forget_containers_of"),
    function<&allocate_part_memory>(0x46bce0, "effects::allocate_part_memory"),
    function<&release_part_memory>(0x46bd00, "effects::release_part_memory"),
    function<&allocate_definition_memory>(0x46bd10, "effects::allocate_definition_memory"),
    function<&release_definition_memory>(0x46bd30, "effects::release_definition_memory"),
    function<&set_heap_size>(0x46bd40, "effects::set_heap_size"),
    function<&start_heap>(0x46bd50, "effects::start_heap"),
    function<&end_heap>(0x46bdc0, "effects::end_heap"),
    // ends.cpp
    method<&destroy_targets>(0x44d4a0, "effects::destroy_targets"),
    method<&destroy_variable>(0x44d4c0, "effects::destroy_variable"),
    method<&destroy_number>(0x44d4f0, "effects::destroy_number"),
    method<&destroy_numbers>(0x44d530, "effects::destroy_numbers"),
    method<&destruct_numbers>(0x44ec90, "effects::destruct_numbers"),
    method<&second_of_definition>(0x44d6a0, "effects::second_of_definition"),
    method<&giver_of_link>(0x44d6f0, "effects::giver_of_link"),
    function<&tell_child_number>(0x44de80, "effects::tell_child_number"),
    port::registers_std<&give_number, port::At::None, port::At::Eax, port::At::Stack, port::At::Stack>(0x44ead0, "effects::give_number"),
    port::registers_std<&set_number, port::At::Eax, port::At::Eax, port::At::Ebx, port::At::Stack>(0x44ed60, "effects::set_number"),
    method<&tell_number>(0x44f370, "effects::tell_number"),
    method<&release_of_place>(0x44f7e0, "effects::release_of_place"),
    method<&release_of_link>(0x44f7f0, "effects::release_of_link"),
    method<&release_of_giver>(0x44f800, "effects::release_of_giver"),
    method<&differs_in_type>(0x45e120, "effects::differs_in_type"),
    method<&destroy_definition_of>(0x45e170, "effects::destroy_definition"),
    method<&destroy_holder_link>(0x46b720, "effects::destroy_holder_link"),
    method<&destroy_place_giver>(0x46b7a0, "effects::destroy_place_giver"),
    method<&destroy_container>(0x46b8b0, "effects::destroy_container"),
    method<&forget_function_value>(0x476ac0, "effects::forget_function_value"),
    method<&destroy_function_instance>(0x476b60, "effects::destroy_function_instance"),
    method<&destroy_function_definition>(0x4794e0, "effects::destroy_function_definition"),
};
} // namespace
std::vector<std::span<const port::Binding>> container_bindings() { return {kContainers}; }
} // namespace xmn::effects

// ---- class tables (image/start.h): where the code expects them, their classes, and what each entry runs, by name
namespace xmn::effects {
namespace {
const image::Type VFXVariable_Float_type{".?AVVFXVariable_Float@@"};
const image::Type ZObjPartContainer_type{".?AVZObjPartContainer@@"};
const image::Table table_7facec{0x7facec, &VFXVariable_Float_type, {image::bound("effects::destroy_number"), image::bound("world::ignore")}};
const image::Table bone_container_table{original::kBoneContainerTable, &ZObjPartContainer_type, {image::bound("effects::Container::release_at_bone"), image::none, image::bound("effects::Container::get_matrix_of_bone"), image::bound("effects::Container::get_place_of_bone"), image::bound("zge::always_0_for_one"), image::bound("zge::always_0_for_one"), image::bound("world::ignore"), image::bound("heroes::always_1_for_all"), image::bound("heroes::always_1_for_all"), image::bound("world::VFXAttache::slot_9"), image::bound("zge::ObjectHolder.set_listener"), image::bound("zge::ObjectHolder.held_object"), image::bound("effects::Container::let_go_of_object")}};
} // namespace
} // namespace xmn::effects
