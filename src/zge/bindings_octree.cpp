// The tree of boxes. Addresses of Xmen.exe.
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/octree.h"

namespace xmn::zge {
namespace {
using port::At;
using port::method;
using port::registers;
using port::registers_std;
constexpr port::Binding kOctree[] = {
    method<plain<&Octree::construct>>(0x477d90, "zge::Octree.construct"),
    method<plain<&Octree::end>>(0x477de0, "zge::Octree.end"),
    method<plain<&Octree::create>>(0x477e00, "zge::Octree.create"),
    method<plain<&Octree::find>>(0x477f00, "zge::Octree.find"),
    registers_std<&find_in, At::Eax, At::Eax, At::Ecx, At::Esi>(0x477f20, "zge::find_in_octree"),
    method<plain<&Octree::add>>(0x478120, "zge::Octree.add"),
    method<plain<&Octree::descend>>(0x4781f0, "zge::Octree.descend"),
    registers<&choose_child, At::Eax, At::Eax, At::Ecx, At::Edx>(0x478240, "zge::choose_child"),
    registers<&grow_way, At::None, At::Eax, At::Ecx, At::Esi>(0x478380, "zge::grow_way"),
    registers_std<&add_sibling, At::None, At::Eax, At::Ecx, At::Edx>(0x478400, "zge::add_sibling"),
    registers_std<&split, At::Eax, At::Stack, At::Ebx>(0x478530, "zge::split_octree_node"),
    registers_std<&pick_seeds, At::None, At::Edx>(0x478a00, "zge::pick_seeds"),
    registers_std<&pick_next, At::Eax, At::Eax, At::Edx, At::Esi>(0x478ba0, "zge::pick_next"),
    registers_std<&add_leaf, At::Eax, At::Eax, At::Ebx>(0x478d80, "zge::add_leaf"),
    registers<&remove_child, At::Eax, At::Eax, At::Ecx>(0x478ea0, "zge::remove_octree_child"),
    registers<&find_box_of_children, At::None, At::Eax, At::Ecx>(0x478ef0, "zge::find_box_of_children"),
    registers<&clear_stack, At::None, At::Eax>(0x478fc0, "zge::clear_octree_stack"),
};
} // namespace
std::vector<std::span<const port::Binding>> octree_bindings() { return {kOctree}; }
} // namespace xmn::zge
