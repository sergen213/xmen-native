// Looks of nodes and the loading picture.
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/loading_picture.h"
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
};
constexpr port::Binding kPicture[] = {
    function<&draw_loading_picture>(0x42f450, "zge::draw_loading_picture"),
    function_std<&loading_picture_thread>(0x42fc60, "zge::loading_picture_thread"),
    function<&end_loading_picture>(0x42fcf0, "zge::end_loading_picture"),
    registers<&show_loading_picture, At::Eax, At::Eax, At::Stack, At::Stack, At::Stack>(0x42fe20, "zge::show_loading_picture"),
    function<&end_loading_picture>(0x430150, "zge::hide_loading_picture"),
};
} // namespace

std::vector<std::span<const port::Binding>> loading_bindings() { return {kLooks, kPicture}; }
} // namespace xmn::zge
