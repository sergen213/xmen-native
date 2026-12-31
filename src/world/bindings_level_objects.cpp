// The level objects of the chunks "NPTH".
#include "world/bindings.h"
#include "world/level_objects.h"

namespace xmn::world {
namespace {
constexpr port::Binding kLevelObjects[] = {
    port::function_std<&release_level_objects>(0x435360, "world::release_level_objects"),
    port::registers<&empty_fast_path, port::At::None, port::At::Edi>(0x460030, "world::empty_fast_path"),
    port::function_std<&release_node_groups>(0x4b78c0, "world::release_node_groups"),
    port::function<&read_fast_paths>(0x435670, "world::read_fast_paths"),
    port::function<&read_path_node>(0x4356d0, "world::read_path_node"),
    port::function<&read_fast_path>(0x435830, "world::read_fast_path"),
    port::function<&read_node_groups>(0x435b50, "world::read_node_groups"),
    port::function<&level_objects>(0x4355b0, "world::level_objects"),
    port::function<&start_level_objects>(0x4355c0, "world::start_level_objects"),
    port::function<&end_level_objects>(0x435630, "world::end_level_objects"),
    port::function<&finish_level_objects_frame>(0x4361c0, "world::finish_level_objects_frame"),
    port::function<&register_level_object_readers>(0x4361d0, "world::register_level_object_readers"),
    port::registers<&open_next_node_groups, port::At::None, port::At::Eax>(0x436220, "world::open_next_node_groups"),
};
} // namespace

std::vector<std::span<const port::Binding>> level_object_bindings() { return {kLevelObjects}; }
} // namespace xmn::world
