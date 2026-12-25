#pragma once
// Places in the original program that the engine still needs: variables whose readers are original code, and functions not yet rewritten.
#include "port/port.h"

namespace xmn::zge::original {
using guest::addr;
// ---- variables ----
inline constexpr addr kEngineHeap = 0x9b4df0, kEngineHeapReady = 0x4aaf2d4;
inline constexpr addr kEngineHeapMemory = 0x9b4e70, kEngineHeapEnd = 0x49b4e70;
inline constexpr addr kEmptyBlocks = 0x4ab0800;            // blocks of size 0 that operator new took from the C library
inline constexpr addr kTreeEnd = 0x85ca50;                 // the node that stands for "none" in all trees
inline constexpr addr kPoolsReady = 0x4a4c080, kPools = 0x4a4c084;
inline constexpr addr kArrayPoolReady = 0x9b4de8, kArrayPool = 0x9b4dec;
inline constexpr addr kClassPools = 0x4aaf2f4;             // first of all class pools
inline constexpr addr kStringTable = 0x7abf68;             // virtual table of String
inline constexpr addr kRandomState = 0x4bdf178;
// ---- functions that the original calls through pointers ----
inline constexpr addr kKeyLess = 0x4043d0;
inline constexpr addr kAllocateChunk = 0x462410, kAllocateChunkHigh = 0x462450, kRelease = 0x405ca0, kAllocateRingLink = 0x404ec0;
// ---- C library of the original ----
inline void* c_malloc(uint32_t bytes) { return port::Original<void*(uint32_t)>{"xmen", 0x775a98, port::Convention::Cdecl}(bytes); }
inline void c_free(void* p) { port::Original<void(void*)>{"xmen", 0x775a9e, port::Convention::Cdecl}(p); }
inline void c_qsort(void* first, uint32_t count, uint32_t size, addr compare) { port::Original<void(void*, uint32_t, uint32_t, addr)>{"xmen", 0x775da8, port::Convention::Cdecl}(first, count, size, compare); }
} // namespace xmn::zge::original
