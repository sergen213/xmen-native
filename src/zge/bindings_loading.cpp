// Looks of nodes, the loading picture and the navigation graph.
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/loading_picture.h"
#include "zge/navigation_graph.h"
#include "zge/node_looks.h"

namespace xmn::zge {
namespace {
using port::At;
using port::function;
using port::function_std;
using port::registers;

constexpr port::Binding kLooks[] = {
    function<&set_node_detail>(0x42f0c0, "zge::set_node_detail"),
    function<&node_material>(0x42f340, "zge::node_material"),
    registers<&node_sort_depth, At::Eax, At::Eax, At::Stack, At::Stack>(0x42f390, "zge::node_sort_depth"),
    function<&set_sort_bias_scale>(0x42f440, "zge::set_sort_bias_scale"),
    function<&is_node_unseen>(0x42f250, "zge::is_node_unseen"),
    function<&gather_unseen>(0x42f300, "zge::gather_unseen"),
    registers<&is_unseen, At::Eax, At::Ecx>(0x42f320, "zge::is_unseen"),
};
constexpr port::Binding kPicture[] = {
    function<&draw_loading_picture>(0x42f450, "zge::draw_loading_picture"),
    function_std<&loading_picture_thread>(0x42fc60, "zge::loading_picture_thread"),
    function<&end_loading_picture>(0x42fcf0, "zge::end_loading_picture"),
    registers<&show_loading_picture, At::Eax, At::Eax, At::Stack, At::Stack, At::Stack>(0x42fe20, "zge::show_loading_picture"),
    function<&end_loading_picture>(0x430150, "zge::hide_loading_picture"),
};
constexpr port::Binding kNavigation[] = {
    function<&nearer_point>(0x436310, "zge::nearer_point"),
    function<&nearer_point_of_kind>(0x4363c0, "zge::nearer_point_of_kind"),
    function<&load_navigation_graph>(0x436470, "zge::load_navigation_graph"),
    function<&free_nav_point>(0x4370e0, "zge::free_nav_point"),
    function<&start_navigation>(0x437470, "zge::start_navigation"),
    function<&end_navigation>(0x437570, "zge::end_navigation"),
    function<&end_navigation_of_level>(0x4375d0, "zge::end_navigation_of_level"),
    function<&load_nav_maps>(0x438540, "zge::load_nav_maps"),
    function<&free_nav_map>(0x438820, "zge::free_nav_map"),
    function<&free_nav_maps>(0x438870, "zge::free_nav_maps"),
};
} // namespace

std::vector<std::span<const port::Binding>> loading_bindings() { return {kLooks, kPicture, kNavigation}; }
} // namespace xmn::zge
