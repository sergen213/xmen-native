#include "zge/physics_original.h"
#include "zge/memory.h"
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

namespace {
constexpr int32_t kPieceSizes[FreeListMemory::kSizes] = {8, 0x10, 0x20, 0x30, 0x40, 0x60, 0x80, 0x90, 0xa0, 0xc0, 0xd0, 0xf0,
    0x100, 0x110, 0x120, 0x140, 0x200, 0x300, 0x400, 0x600, 0x800, 0x808, 0x1000, 0x2000};
constexpr uint32_t kFreeListTable = 0x7fb014;
constexpr uint32_t kPooled = 0xff000000;                  // in the word 8 bytes in front of a piece, over the number of its size
} // namespace

int32_t FreeListMemory::size_index(int32_t bytes) {
    for (int32_t i = 0; i < kSizes; ++i) if (bytes <= kPieceSizes[i]) return i;
    return -1;
}
int32_t FreeListMemory::size_of_index(uint32_t index) { return index < kSizes ? kPieceSizes[index] : -1; }
void* FreeListMemory::allocate(int32_t bytes, uint32_t) {
    const int32_t index = size_index(bytes);
    if (index < 0) {
        void* const piece = engine_heap().allocate(16, uint32_t(bytes));
        append(large.get(), piece);
        return piece;
    }
    constexpr int32_t kBig = 0x200;                       // of these a chunk holds exactly 4, of smaller ones 32
    if (!pools[index]) pools[index] = ptr_to(create_pool(uint32_t(size_of_index(uint32_t(index))), bytes < kBig ? 0x20 : Pool::kExact | 4, 0, 0, 0));
    void* const piece = take(pools[index].get());
    guest::ref<uint32_t>(guest::to_guest(piece) - 8) = uint32_t(index) | kPooled;
    return piece;
}
void FreeListMemory::release(void* piece) {
    if (!piece) return;
    PointerArray* const all = large.get();
    if (const int32_t at = index_of(all, piece); at >= 0) {
        remove_at(all, at);
        engine_heap().release(piece);
    } else zge::give_back(pools[guest::ref<uint32_t>(guest::to_guest(piece) - 8) & ~kPooled].get(), piece);
}
void* FreeListMemory::allocate_chunk(int32_t bytes, uint32_t use) { return port::virtual_call<void*>(this, 0, bytes, use); }
void FreeListMemory::release_chunk(void* piece, int32_t, uint32_t) { port::virtual_call<void>(this, 1, piece); }
void FreeListMemory::destruct() {
    head.table = kFreeListTable;
    for (void* piece = first_of(large.get()); piece; piece = next_of(large.get())) engine_heap().release(piece);
    zge::destroy(large.get());
    large = {};
    for (Ptr<Pool>& p : pools) if (p) {
        zge::destroy(p.get());
        p = {};
    }
    head.table = original::kMemoryTable;
}
FreeListMemory* FreeListMemory::destroy(uint32_t free) {
    destruct();
    if (free & 1) operator_delete(this);
    return this;
}
} // namespace xmn::zge
