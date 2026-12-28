// Paths.
#include "zge/bindings.h"
#include "zge/paths.h"

namespace xmn::zge {
namespace {
constexpr port::Binding kPaths[] = {
    port::function<&delete_path>(0x43a100, "zge::delete_path"),
};
} // namespace

std::vector<std::span<const port::Binding>> path_bindings() { return {kPaths}; }
} // namespace xmn::zge
