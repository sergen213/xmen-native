// Graphic objects.
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/graphic_object.h"

namespace xmn::zge {
struct Created;
void set_creation_call(const Created*);
void find_box_at(GraphicObject*, const Matrix*);
int has_name(GraphicObject*, void*);
void set_child(GraphicObject*, GraphicObject*);
void set_sibling(GraphicObject*, GraphicObject*);
void set_parent(GraphicObject*, GraphicObject*);
void set_extra(GraphicObject*, void*);
int find_world_of_child(GraphicObject*, const PartPose*);
int update_moved(void*);
void* bring_up_to_date_for_camera(GraphicObject*);
void thicken(Box*);
int set_visible(GraphicObject*, uint32_t);
uint32_t is_visible(const GraphicObject*);
const char* text_of(const GraphicObject*);
uint32_t exchange_default_mode(uint32_t);
void set_mode_of(GraphicObject*, uint32_t);
void set_bit_18(GraphicObject*, uint32_t);
void set_kind_15(GraphicObject*, uint32_t);
void set_kind_15_to(GraphicObject*, uint32_t);
namespace {
using port::At;
using port::function;
using port::registers;
constexpr port::Binding kObjectTree[] = {
    registers<&find_box_at, At::None, At::Esi, At::Ecx>(0x42d250, "zge::find_box_at"),
    function<&find_whole_box>(0x42d2f0, "zge::find_whole_box"),
    function<&visit_all_objects>(0x42d4f0, "zge::visit_all_objects"),
    function<&has_name>(0x42d540, "zge::has_name"),
    function<&find_any_object>(0x42d580, "zge::find_any_object"),
    registers<&set_child, At::None, At::Esi, At::Edi>(0x42d680, "zge::set_child"),
    registers<&set_sibling, At::None, At::Esi, At::Edi>(0x42d6c0, "zge::set_sibling"),
    registers<&set_parent, At::None, At::Esi, At::Edi>(0x42d700, "zge::set_parent"),
    function<&start_objects>(0x42d740, "zge::start_objects"),
    function<&end_objects>(0x42d800, "zge::end_objects"),
    function<&exchange_default_mode>(0x42d880, "zge::exchange_default_mode"),
    function<&set_mode_of>(0x42d890, "zge::set_mode_of"),
    function<&set_creation_call>(0x42d8c0, "zge::set_creation_call"),
    function<&create_object>(0x42d8f0, "zge::create_object"),
    registers<&set_geometry, At::None, At::Ecx, At::Eax>(0x42dc80, "zge::set_geometry"),
    registers<&delete_object, At::Eax, At::Esi>(0x42dd70, "zge::delete_object"),
    function<pick<int(GraphicObject*, uint32_t)>(&release)>(0x42de60, "zge::release_object"),
    function<&copy_object>(0x42dfa0, "zge::copy_object"),
    registers<&bring_up_to_date_for_camera, At::Eax, At::Eax>(0x42e3f0, "zge::bring_up_to_date_for_camera"),
    registers<&find_box, At::None, At::Eax>(0x42e450, "zge::find_box"),
    function<pick<const char*(const GraphicObject*)>(&text_of)>(0x42e550, "zge::text_of_object"),
    registers<&set_extra, At::None, At::Ebx, At::Edi>(0x42e560, "zge::set_extra"),
    registers<pick<void(GraphicObject*, GraphicObject*)>(&attach), At::None, At::Stack, At::Esi>(0x42e5c0, "zge::attach_object"),
    registers<pick<void(GraphicObject*)>(&detach), At::None, At::Ebx>(0x42e6c0, "zge::detach_object"),
    function<pick<int(GraphicObject*, VisitGraphic, void*)>(&visit_children)>(0x42e740, "zge::visit_child_objects"),
    function<&visit_tree>(0x42e790, "zge::visit_tree"),
    function<&set_bit_18>(0x42e840, "zge::set_bit_18"),
    function<&set_matrix>(0x42e860, "zge::set_matrix"),
    function<&world_to_object>(0x42e8f0, "zge::world_to_object"),
    function<&object_moved>(0x42ea00, "zge::object_moved"),
    function<&update_moved_objects>(0x42ea70, "zge::update_moved_objects"),
    function<&update_moved>(0x42eb50, "zge::update_moved"),
    registers<&find_world, At::None, At::Ecx, At::Eax>(0x42eb60, "zge::find_world"),
    function<&find_world_of_child>(0x42ee40, "zge::find_world_of_child"),
    registers<&mirror_x, At::None, At::Eax, At::Ecx>(0x42ee70, "zge::mirror_x"),
    registers<&hand_down, At::None, At::Esi>(0x42ef00, "zge::hand_down"),
    registers<&find_place_in_level, At::None, At::Esi>(0x42ef30, "zge::find_place_in_level"),
    function<&bring_up_to_date>(0x42f010, "zge::bring_up_to_date"),
    registers<&set_detail, At::None, At::Eax, At::Ecx>(0x42f060, "zge::set_detail"),
    function<&set_visible>(0x42f160, "zge::set_visible"),
    function<&show>(0x42f180, "zge::show"),
    function<&is_visible>(0x42f1c0, "zge::is_visible"),
    function<&set_kind_15>(0x42f1d0, "zge::set_kind_15"),
    function<&set_kind_15_to>(0x42f210, "zge::set_kind_15_to"),
    registers<&thicken, At::None, At::Eax>(0x475aa0, "zge::thicken"),
};
} // namespace
std::vector<std::span<const port::Binding>> object_bindings() { return {kObjectTree}; }
} // namespace xmn::zge
