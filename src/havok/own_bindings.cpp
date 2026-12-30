#include "havok/own_bindings.h"
#include "havok/collectors.h"
#include "havok/containers.h"
#include "havok/files.h"
#include "zge/bind.h"
#include <vector>

namespace xmn::havok {
namespace {
using port::function, port::method, zge::plain;
constexpr port::Binding kContainers[] = {
    method<&value_or>(0x6d32e0, "havok::value_or"),
    method<&erase_key>(0x6d3300, "havok::erase_key"),
    function<&compare_text>(0x6d3c50, "havok::compare_text"),
    method<&insert_into_array>(0x751ed0, "havok::insert_into_array"),
    method<&set_property>(0x6fbab0, "havok::set_property"),
    method<&remove_property>(0x6fb9f0, "havok::remove_property"),
    function<&set_thread_memory>(0x6d22d0, "havok::set_thread_memory"),
    function<&set_stream_factory>(0x6d3390, "havok::set_stream_factory"),
    function<&create_singletons>(0x6d38b0, "havok::create_singletons"),
    function<&destroy_singletons>(0x6d39b0, "havok::destroy_singletons"),
    function<&start_library>(0x6d3a90, "havok::start_library"),
    function<&quit_library>(0x6d3b30, "havok::quit_library"),
};
constexpr port::Binding kFiles[] = {
    method<plain<&MemoryReader::open>>(0x6d4370, "havok::MemoryReader.open"),
    method<plain<&MemoryReader::close>>(0x6d4340, "havok::MemoryReader.close"),
    method<plain<&MemoryReader::destroy>>(0x6d43e0, "havok::MemoryReader.destroy"),
    method<plain<&MemoryReader::is_ok>>(0x6d4270, "havok::MemoryReader.is_ok"),
    method<plain<&MemoryReader::read>>(0x6d41b0, "havok::MemoryReader.read"),
    method<plain<&Archive::open>>(0x6d4520, "havok::Archive.open"),
    method<plain<&Archive::close>>(0x6d4550, "havok::Archive.close"),
    method<plain<&Archive::destroy>>(0x6d4580, "havok::Archive.destroy"),
    method<plain<&Archive::read_items>>(0x6d4430, "havok::Archive.read_items"),
    method<plain<&Archive::read_bytes>>(0x6d4510, "havok::Archive.read_bytes"),
    function<&read_tree_code>(0x7173b0, "havok::read_tree_code"),
};
constexpr port::Binding kCollectors[] = {
    method<&add_point>(0x6d4da0, "havok::add_point"),
    method<&sort_points>(0x6d5000, "havok::sort_points"),
    method<&sort_ray_hits>(0x6d8dc0, "havok::sort_ray_hits"),
    method<&destroy_group_filter>(0x6d6560, "havok::destroy_group_filter"),
};
} // namespace

std::span<const port::Binding> own_bindings() {
    static const std::vector<port::Binding> all = [] {
        std::vector<port::Binding> v;
        for (const std::span<const port::Binding> table : {std::span<const port::Binding>(kContainers), std::span<const port::Binding>(kFiles), std::span<const port::Binding>(kCollectors)})
            v.insert(v.end(), table.begin(), table.end());
        return v;
    }();
    return all;
}
} // namespace xmn::havok
