#pragma once
// Memory of the engine: one heap of 64 MB, pools of equal elements on top of it, and pools that belong to C++ classes.
#include "zge/containers.h"
#include <cstring>

namespace xmn::zge {
// ---- test fill ----------------------------------------------------------------------------------------------------
// XMN_ENGINE_HEAP_SCATTER=SEED (tests, XMN_PORT=native): blocks of the engine's heap get up to 64 bytes more, so that everything lies elsewhere and
// other blocks are used again. Nothing that a player sees may depend on it, and neither may the course of a mission.
// XMN_ENGINE_HEAP_FILL=41 (tests), one byte in hexadecimal: what memory of the engine holds when it is handed out, instead of what its
// last user left there. It covers both ends of the heap (the grown part of a moving resize with them), the pools, the pools of classes,
// the menus' memory and the menu scripts' small blocks, in the original's code (hook_heap_fill) and in ours. -1: off.
extern int engine_heap_fill;
inline void fill_unset(void* p, uint32_t bytes) { if (engine_heap_fill >= 0) std::memset(p, engine_heap_fill, bytes); }
struct ClassPool;
void fill_element(const ClassPool&, void* element);     // the test fill of a class pool's element: not its link, not its kept fields
void hook_heap_fill();                                  // the original's allocators; does nothing when off
// ---- heap -------------------------------------------------------------------------------------------------------
struct FreeBlock : TreeNode { Ptr<FreeBlock> next, previous; }; // at the start of the free memory; the key is the size
static_assert(sizeof(FreeBlock) == 0x1c);
struct FreeSpace {
    AnyPtr owner;                                    // the heap
    Ptr<FreeBlock> first;                               // lowest address
    FreeBlock end;                                      // both ends of the list, which is ordered by address
    int32_t count;
    Tree by_size;
};
struct UsedBlock {                                      // in front of every block
    Ptr<UsedBlock> next, previous;
    addr region;                                        // where the piece starts that was cut out; the header may stand behind it
    uint32_t size;                                      // of that piece
};
struct Heap {
    char name[16];
    FreeSpace space;
    Ptr<Heap> self;
    Ptr<UsedBlock> first;                               // newest
    UsedBlock end;
    int32_t blocks;
    uint32_t size, used, free;
    addr memory, memory_end;
    uint32_t allocations;                               // ever made

    void create(addr from, addr to, const char* text);
    void reset();                                       // forgets all blocks
    void close();                                       // gives up its memory: nothing can be allocated any more
    void* allocate(uint32_t alignment, uint32_t bytes); // from the smallest piece that is large enough; 0 when full. alignment >= 16, a power of two
    void* allocate_high(uint32_t alignment, uint32_t bytes); // from the end of the memory
    void* resize(void*, uint32_t bytes);                // shrinks in place or moves; 0 bytes release
    void release(void*);                                // ignores what does not belong to the heap
};
static_assert(sizeof(FreeSpace) == 0x34 && sizeof(Heap) == 0x78);

void tell_released(const UsedBlock*);                     // to a comparison, see port::block_released
void tell_taken(const UsedBlock*);
void start_free(FreeSpace*, void* owner, addr from, uint32_t bytes); // one free piece, or none
void put_free(FreeSpace*, addr region, uint32_t bytes);  // joins it with its neighbours

// Cut `bytes` (enlarged when the rest would be too small) out of a free piece and give the place of the header.
UsedBlock* cut_front(FreeSpace*, FreeBlock*, uint32_t alignment, uint32_t* bytes);
UsedBlock* cut_back(FreeSpace*, addr* region, uint32_t alignment, uint32_t* bytes); // region: the piece, then where the cut begins
void put_behind(FreeSpace*, FreeBlock* before, FreeBlock* piece, uint32_t bytes);

void start_engine_heap();
Heap& engine_heap();                                    // creates it at the first use; its memory is still 0 then
void* allocate_zeroed(Heap*, uint32_t count, uint32_t bytes);
// The C library's heap, which the original and msvcr71 share: a block of one may be given back by the other.
inline void* c_malloc(uint32_t bytes) { return guest::ptr(guest::alloc(bytes, false)); }
inline void c_free(void* p) { guest::free(guest::to_guest(p)); }
void* operator_new(uint32_t bytes);                     // takes blocks of 0 bytes from the C library
void operator_delete(void*);
struct PointerVector { uint32_t allocator; Ptr<AnyPtr> first, last, room; }; // std::vector<void*> of Visual C++ 2003
void push_back(PointerVector*, const AnyPtr* value);
// The templates of the same vector that the compiler made functions of. Each returns where it stopped writing.
AnyPtr* copy_words(const AnyPtr* last, const AnyPtr* first, AnyPtr* to);
AnyPtr* copy_words_from(const AnyPtr* first, AnyPtr* to, const PointerVector*, const AnyPtr* last);
AnyPtr* fill_words(const AnyPtr* value, AnyPtr* to, uint32_t count);
void insert_words(PointerVector*, AnyPtr* where, uint32_t count, const AnyPtr* value);
// count objects of this size, each made by constructor(object).
void construct_array(guest::addr first, uint32_t size, int32_t count, guest::addr constructor);

// ---- pool: "freelist" ---------------------------------------------------------------------------------------------
struct PoolLink : Link { uint32_t unused[2]; };         // the element follows
struct Pool {
    enum Flag : uint16_t { Exact = 4 };                 // chunks of the wanted size, even below 16 elements
    static constexpr uint32_t kExact = 0x40000;         // the same in the parameter per_chunk
    List used, unused, chunks;
    Callback<void(void*)> destroy;                      // for elements that are in use when the pool ends
    uint32_t bytes;                                     // of an element
    int32_t most_used;
    uint16_t per_chunk, flags;
    Callback<void*(uint32_t)> allocate;
    Callback<void(void*)> release;
};
static_assert(sizeof(Pool) == 0x3c);
int start_pools();                                      // always 1, like the next three
int end_pools();
int start_array_pool();                                 // from now on arrays take their headers from a pool
int end_array_pool();
Pool* create_pool(uint32_t bytes, uint32_t per_chunk, addr allocate, addr release, addr destroy); // 0: the usual functions
Pool* create_pool_high(uint32_t bytes, uint32_t per_chunk, addr allocate, addr release, addr destroy); // everything at the end of the heap
int destroy(Pool*);                                     // 0 if there is no such pool
void grow(Pool*);
void* take(Pool*);
void give_back(Pool*, void*);
void give_back_all(Pool*);
void drop_empty_chunks(Pool*);
void drop_empty_pool_chunks();                          // of every pool
// Of the pools that `owner` has at +54, up to the first that is missing: an unused one is destroyed, and the rest is left for the next
// call; of the others the chunks that hold nothing are freed.
void drop_empty_pool_set(addr owner);
void* resize_block(void*, uint32_t bytes);              // of the engine's heap: Heap::resize

// ---- pool of a class ------------------------------------------------------------------------------------------------
struct ClassPool {
    Ptr<ClassPool> next;                                // all of them are in one list
    Ptr<Heap> heap;
    uint32_t line;
    Ptr<const char> file;
    uint16_t alignment, per_chunk, stride, kind;
    uint32_t chunk_bytes;
    AnyPtr chunks;                                   // first word: next chunk, second: first element
    AnyPtr unused;                                   // first word: next element

    void create(Heap*, uint32_t line, uint32_t bytes, uint32_t count, uint32_t align, const char* source, uint32_t, bool);
    void grow();
    void release();                                     // all chunks; the elements are gone
    void leave_list();                                  // the destructor
    void* take() {
        if (!unused) grow();
        void* const p = unused.get();
        unused = *static_cast<AnyPtr*>(p);
        fill_element(*this, p);
        return p;
    }
    void give_back(void* p) { *static_cast<AnyPtr*>(p) = unused; unused = {guest::to_guest(p)}; }
};
static_assert(sizeof(ClassPool) == 0x24);
void release_class_pools();                             // at the end of a level

void* copy_bytes(void* to, const void* from, uint32_t count);
void* fill_bytes(void* to, uint32_t value, uint32_t count);
} // namespace xmn::zge
