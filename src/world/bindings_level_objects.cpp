// The level objects of the chunks "NPTH".
#include "world/bindings.h"
#include "world/level_objects.h"

namespace xmn::world {
namespace {
constexpr port::Binding kLevelObjects[] = {
    port::function_std<&release_level_objects>(0x435360, "world::release_level_objects"),
    port::function<&level_objects>(0x4355b0, "world::level_objects"),
    port::function<&start_level_objects>(0x4355c0, "world::start_level_objects"),
    port::function<&end_level_objects>(0x435630, "world::end_level_objects"),
};
} // namespace

std::vector<std::span<const port::Binding>> level_object_bindings() { return {kLevelObjects}; }
} // namespace xmn::world
