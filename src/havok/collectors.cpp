#include "havok/collectors.h"
#include "havok/memory.h"
#include "zge/physics_memory.h"
#include <algorithm>
#include <utility>

namespace xmn::havok {
namespace {
constexpr uint32_t kOfFilter = 0x24;
// The base classes of hkGroupFilter keep these tables when it has been destroyed.
constexpr uint32_t kFilterParts[4]{0x7f0f90, 0x7f0f48, 0x7f0f54, 0x7f0f70};

// The original's quicksort. Its order among items with the same key is behaviour: the pivot is the key of the item in the middle, and each
// exchange moves what `swap` moves.
template <class T, class Key, class Swap> void sort(T* items, int32_t low, int32_t high, const Key& key, const Swap& swap) {
    int32_t i = low;
    do {
        const float pivot = key(items[(i + high) >> 1]);
        int32_t j = high;
        do {
            while (key(items[i]) < pivot) ++i;
            while (pivot < key(items[j])) --j;
            if (j < i) break;
            if (i != j) swap(items[i], items[j]);
            --j, ++i;
        } while (i <= j);
        if (low < j) sort(items, low, j, key, swap);
        low = i;
    } while (i < high);
}
addr whole_of(addr part) {                                 // a collision body is a part of others; the last has no parent
    while (const addr parent = ref<addr>(part + 0xc)) part = parent;
    return part;
}
} // namespace

void add_point(AllPoints* collector, const FoundPoint* point) {
    Array& found = collector->found;
    if (uint32_t(found.count) == (found.room & 0x3fffffff)) zge::grow_array(&found, sizeof(ContactPoint));
    ContactPoint& entry = guest::ptr<ContactPoint>(found.items)[found.count++];
    std::copy_n(point->place, 4, entry.place), std::copy_n(point->normal, 4, entry.normal);
    entry.first_whole = whole_of(point->first);
    entry.first_part = ref<uint32_t>(point->first + 4);
    entry.second_whole = whole_of(point->second);
    entry.second_part = ref<uint32_t>(point->second + 4);
}
void sort_points(AllPoints* collector) {
    const Array& found = collector->found;
    if (found.count <= 1) return;
    sort(guest::ptr<ContactPoint>(found.items), 0, found.count - 1, [](const ContactPoint& p) { return p.normal[3]; },
         [](ContactPoint& a, ContactPoint& b) { std::swap(a, b); });
}
void sort_ray_hits(AllPoints* collector) {
    const Array& found = collector->found;
    if (found.count <= 1) return;
    sort(guest::ptr<RayHit>(found.items), 0, found.count - 1, [](const RayHit& h) { return h.fraction; }, [](RayHit& a, RayHit& b) {
        std::swap(a.normal, b.normal), std::swap(a.part, b.part), std::swap(a.fraction, b.fraction), std::swap(a.body, b.body);
    });
}
addr destroy_group_filter(addr filter, uint32_t release) {
    for (uint32_t i = 0; i < 4; ++i) ref<uint32_t>(filter + 8 + 4 * i) = kFilterParts[i];
    Counted& counted = ref<Counted>(filter);
    counted.table = kCountedTable;
    if (release & 1) release_chunk(filter, counted.bytes, kOfFilter);
    return filter;
}
} // namespace xmn::havok
