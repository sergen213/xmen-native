// Paths.
#include "zge/bindings.h"
#include "zge/paths.h"

namespace xmn::zge {
namespace {
constexpr port::Binding kPaths[] = {
    port::function<&start_paths>(0x438c60, "zge::start_paths"),
    port::function<&forget_paths>(0x438cc0, "zge::forget_paths"),
    port::registers<&add_path, port::At::Eax, port::At::Ebx>(0x438d30, "zge::add_path"),
    port::registers<&measure_path, port::At::Eax, port::At::Edx>(0x438d90, "zge::measure_path"),
    port::function<&find_path>(0x438f20, "zge::find_path"),
    port::function<&flags_of_path>(0x438f40, "zge::flags_of_path"),
    port::function<&length_of_path>(0x438f50, "zge::length_of_path"),
    port::function<&settings_of_path>(0x438f60, "zge::settings_of_path"),
    port::function<&settings_of_point>(0x438f70, "zge::settings_of_point"),
    port::function<&place_on_path>(0x4391c0, "zge::place_on_path"),
    port::function<&direction_of_path>(0x439390, "zge::direction_of_path"),
    port::function<&find_on_path>(0x439600, "zge::find_on_path"),
    port::function<&load_path>(0x439b60, "zge::load_path"),
    port::function<&delete_path>(0x43a100, "zge::delete_path"),
};
} // namespace

std::vector<std::span<const port::Binding>> path_bindings() { return {kPaths}; }
} // namespace xmn::zge
