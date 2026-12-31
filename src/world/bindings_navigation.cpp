// The ways of characters: the navigation graph and maps, the search for a way, and what is asked of paths.
#include "world/bindings.h"
#include "world/navigation.h"
#include "world/paths.h"

namespace xmn::world {
namespace {
using port::At;
using port::function;
using port::registers;
using port::registers_std;

constexpr port::Binding kNavigation[] = {
    function<&run_way_search>(0x437130, "world::run_way_search"),
    function<&reset_search_stamp>(0x437450, "world::reset_search_stamp"),
    function<&nearest_nav_node>(0x437760, "world::nearest_nav_node"),
    function<&nav_node_near>(0x4377b0, "world::nav_node_near"),
    function<&nav_node_height>(0x437800, "world::nav_node_height"),
    function<&nav_node_holds>(0x437810, "world::nav_node_holds"),
    function<&find_nav_node>(0x437890, "world::find_nav_node"),
    function<&closest_point>(0x437a30, "world::closest_point"),
    function<&find_nav_node_named>(0x437da0, "world::find_nav_node_named"),
    function<&nav_node_values>(0x437dd0, "world::nav_node_values"),
    function<&for_each_nav_node>(0x437de0, "world::for_each_nav_node"),
    function<&second_neighbour_count>(0x437e30, "world::second_neighbour_count"),
    function<&nav_neighbour>(0x437e40, "world::nav_neighbour"),
    function<&second_neighbour>(0x437e70, "world::second_neighbour"),
    function<&search_way>(0x437eb0, "world::search_way"),
    function<&run_way_searches>(0x437ed0, "world::run_way_searches"),
    function<&stop_way_search>(0x437f60, "world::stop_way_search"),
    function<&way_cost>(0x437f90, "world::way_cost"),
    registers<&search_link, At::None, At::Eax, At::Stack>(0x438010, "world::search_link"),
    registers<&check_link, At::None, At::Esi>(0x4381c0, "world::check_link"),
    registers<&find_nav_map, At::Eax, At::Esi>(0x4388f0, "world::find_nav_map"),
    function<&can_stand>(0x438990, "world::can_stand"),
    function<&is_way_free>(0x438a00, "world::is_way_free"),
};
constexpr port::Binding kPathQuestions[] = {
    registers_std<&find_fast_path_place, At::Eax, At::Ebx, At::Stack, At::Stack, At::Stack>(0x435dc0, "world::find_fast_path_place"),
    registers_std<&nearest_on_fast_path, At::Eax, At::Eax, At::Edi, At::Stack>(0x45f650, "world::nearest_on_fast_path"),
    port::method<&fast_path_position>(0x45faa0, "world::fast_path_position"),
    function<&nearest_segment>(0x438fa0, "world::nearest_segment"),
    function<&progress_near>(0x439170, "world::progress_near"),
    function<&nearest_on_path>(0x4391a0, "world::nearest_on_path"),
    registers<&nearest_on_path_from, At::Xmm0, At::Eax, At::Ecx, At::Edx, At::Stack>(0x4396c0, "world::nearest_on_path_from"),
    registers<&nearest_on_whole_path, At::Xmm0, At::Eax, At::Edx, At::Stack>(0x4399b0, "world::nearest_on_whole_path"),
};
} // namespace

std::vector<std::span<const port::Binding>> navigation_bindings() { return {kNavigation, kPathQuestions}; }
} // namespace xmn::world
