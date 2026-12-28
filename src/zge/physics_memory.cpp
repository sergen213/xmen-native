#include "zge/physics_original.h"
#include <cstring>

namespace xmn::zge {
using original::physics_memory;
void* take_block(uint32_t bytes, uint32_t kind) { return port::virtual_call<void*>(physics_memory(), 4, bytes, kind); }
void free_block(void* block, uint32_t bytes, uint32_t kind) { port::virtual_call<void>(physics_memory(), 5, block, bytes, kind); }
void* take_scratch(uint32_t bytes) {
    PhysicsMemory* const m = physics_memory();
    if (m->next + bytes > m->end) return port::virtual_call<void*>(m, 12, bytes);
    void* const block = guest::ptr(m->next);
    m->next += bytes;
    return block;
}
void return_scratch(void* block) {
    PhysicsMemory* const m = physics_memory();
    m->next = guest::to_guest(block);
    if (!m->first || m->next == m->first) port::virtual_call<void>(m, 13, block);
}
void reserve_array(void* array, int32_t most, uint32_t bytes) {
    auto& a = *static_cast<PhysicsArray<uint8_t>*>(array);
    void* const now = take_block(uint32_t(most) * bytes, a.kMemoryKind);
    std::memcpy(now, a.items.get(), uint32_t(a.count) * bytes);
    if (!(a.room & a.kForeign)) free_block(a.items.get(), a.size() * bytes, a.kMemoryKind);
    a.items = {guest::to_guest(now)};
    a.room = (a.room & 0x40000000) | uint32_t(most);
}
void grow_array(void* array, uint32_t bytes) {
    const int32_t count = static_cast<PhysicsArray<uint8_t>*>(array)->count;
    reserve_array(array, count ? count * 2 : 1, bytes);
}
PhysicsMemory* PhysicsMemory::construct() {
    table = original::kMemoryTable;
    users = 1;
    next = unknown_24 = end = 0;
    first = 0xffffffff;
    for (uint32_t& u : unknown_30) u = 0;
    unknown_10 = 0;
    unknown_14 = 0x7fffffff;
    return this;
}
void PhysicsMemory::set_pile(addr start, uint32_t bytes) {
    first = 0xffffffff;
    const uint32_t beside = start & 15;
    next = beside ? start - beside + 16 : start;
    end = next - beside + bytes;                         // right only for 0 and 8
}
} // namespace xmn::zge
