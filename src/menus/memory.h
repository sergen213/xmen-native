#pragma once
// Memory of the menus: one piece for all slots, cut into blocks in a row. Each block has a header.
#include "zge/callback.h"

namespace xmn::menus {
using guest::addr;
using port::Ptr;

struct Block {
    Ptr<Block> next, previous;                              // by address; the last one only marks the end
    uint32_t is_free;
    uint32_t bytes;                                         // that were asked for
    uint32_t room() const { return next.value - guest::to_guest(this) - uint32_t(sizeof(Block)); }
};
static_assert(sizeof(Block) == 0x10);
struct Memory {
    struct Source { zge::Callback<void*(uint32_t)> allocate; zge::Callback<void(void*)> release; };
    Ptr<Block> first, last, search_from;                    // search_from 0: the first one
    Source source;
    uint32_t in_use;
};
static_assert(sizeof(Memory) == 0x18);

Memory* create_memory(uint32_t bytes, const Memory::Source*); // source 0: the usual functions. 0 if it does not work
void* allocate_for_memory(uint32_t bytes);                  // one of the usual functions; 0 for 0
void* take(Memory*, uint32_t bytes);                        // 0 when full
void* take(uint32_t bytes);                                 // for a slot of the menus
void release(void*);                                        // joins the block with its neighbours; 0 is allowed
} // namespace xmn::menus
