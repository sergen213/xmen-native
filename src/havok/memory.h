#pragma once
// Havok's memory and the count of users of its objects, which our replacements of its functions share with what is left of it.
#include "havok/objects.h"
#include "port/port.h"

namespace xmn::havok {
// The memory object of this thread (hkMemory). Blocks come from it and go back with their size and the class of their owner.
constexpr addr kMemoryAt = 0x9b1660;
inline void* memory() { return guest::ptr(ref<addr>(kMemoryAt)); }
inline addr allocate(uint32_t bytes, uint32_t of) { return port::virtual_call<addr>(memory(), 0, bytes, of); }
inline void release_block(addr block) { port::virtual_call<void>(memory(), 1, block); }
inline addr allocate_chunk(uint32_t bytes, uint32_t of) { return port::virtual_call<addr>(memory(), 4, bytes, of); }
inline void release_chunk(addr block, uint32_t bytes, uint32_t of) { port::virtual_call<void>(memory(), 5, block, bytes, of); }

// The head of every object that is counted (hkReferencedObject). One without a size is not the heap's and is never destroyed.
struct Counted { addr table; uint16_t bytes, users; };
static_assert(sizeof(Counted) == 8);
constexpr addr kCountedTable = 0x7aeaf8;                   // what a destructor leaves behind
inline void add_user(addr object) {
    if (ref<Counted>(object).bytes != 0) ++ref<Counted>(object).users;
}
inline void drop_user(addr object) {                       // the last one destroys it: slot 0, asked to release the memory too
    Counted& counted = ref<Counted>(object);
    if (counted.bytes != 0 && --counted.users == 0) port::virtual_call<void>(&counted, 0, 1u);
}
} // namespace xmn::havok
