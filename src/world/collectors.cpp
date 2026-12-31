#include "world/collectors.h"
#include "world/original.h"
#include "world/physics_original.h"
#include "zge/memory.h"

namespace xmn::world {
namespace {
struct List { addr items; int32_t count; uint32_t room; };
void release(const List& list, uint32_t element) {
    if (!(list.room & 0x80000000)) original::release_physics(list.items, (list.room & 0x3fffffff) * element);
}
// The first two collectors give their own memory to Havok's small blocks of this kind, as 8 bytes.
void release_collector(void* collector) { original::release_physics_block(guest::to_guest(collector), 8, 0x1c); }
addr& table_of(void* collector) { return *static_cast<addr*>(collector); }
const List& list_at(const void* collector, uint32_t at) { return *reinterpret_cast<const List*>(static_cast<const uint8_t*>(collector) + at); }
}
void* destroy_point_collector(void* c, uint32_t with_memory) {
    table_of(c) = original::kAllPointsTable;
    release(list_at(c, 0x10), 0x30);
    table_of(c) = original::kNoPointsTable;
    if (with_memory & 1) release_collector(c);
    return c;
}
void* destroy_pair_collector(void* c, uint32_t with_memory) {
    table_of(c) = original::kPairCollectorTable;
    release(list_at(c, 8), 0x10);
    table_of(c) = original::kNoPairsTable;
    if (with_memory & 1) release_collector(c);
    return c;
}
void* destroy_ray_collector(void* c, uint32_t with_memory) {
    table_of(c) = original::kRayHitsTable;
    release(list_at(c, 0x10), 0x30);
    table_of(c) = original::kNoRayHitsTable;
    if (with_memory & 1) zge::operator_delete(c);
    return c;
}
void entity_shape_set(void* listener, void* entity) {
    if (!guest::ref<addr>(guest::to_guest(entity) + 8)) return; // not in a world
    port::virtual_call<void>(listener, 2, entity);
    port::virtual_call<void>(listener, 1, entity);
}
} // namespace xmn::world
