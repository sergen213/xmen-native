#include "zge/memory.h"
#include "zge/original.h"
#include <algorithm>
#include <bit>
#include <cstdlib>
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
using guest::to_guest;
int engine_heap_fill = [] {
    const char* const v = std::getenv("XMN_ENGINE_HEAP_FILL");
    return v && *v ? int(std::strtoul(v, nullptr, 16) & 0xff) : -1;
}();
namespace {
template <class T> Ptr<T> to(T* p) { return {to_guest(p)}; }
AnyPtr to(void* p) { return {to_guest(p)}; }
constexpr uint32_t kHeader = sizeof(UsedBlock);
constexpr uint32_t kSmallestRest = sizeof(FreeBlock);     // a piece must be larger than this to be free on its own

// ---- free space: everything here moves in the order of the original, because small pieces overlap ------------------
void start(FreeSpace& s, void* owner, addr from, uint32_t bytes) {
    s.owner = to(owner);
    if (from && bytes) {
        auto* const all = ptr<FreeBlock>(from);
        s.first = to(all);
        s.count = 1;
        all->next = all->previous = to(&s.end);
        all->key = bytes;
        create(&s.by_size, original::kKeyLess, 1);
        insert(&s.by_size, all);
    } else {
        s.first = to(&s.end);
        s.count = 0;
        if (s.by_size.root.get() != tree_end()) {
            s.by_size.root = to(tree_end());
            s.by_size.count = 0;
            s.by_size.repeats = 0;
        }
    }
}
void leave(FreeSpace& s, FreeBlock* b) {
    b->previous->next = b->next;
    b->next->previous = b->previous;
    if (s.first.get() == b) s.first = b->next;
    --s.count;
}
// Address of a header at `from` or later so that the memory behind it is aligned.
addr header_place(addr from, uint32_t alignment) {
    addr user = (from + alignment - 1) & ~(alignment - 1);
    while (user - from < kHeader) user += alignment;
    return user - kHeader;
}
} // namespace
UsedBlock* cut_front(FreeSpace* space, FreeBlock* b, uint32_t alignment, uint32_t* wanted) {
    FreeSpace& s = *space;
    uint32_t& bytes = *wanted;
    const addr header = header_place(to_guest(b), alignment);
    const uint32_t rest_bytes = b->key - bytes;
    if (rest_bytes > kSmallestRest) {
        auto* const rest = ptr<FreeBlock>(to_guest(b) + bytes);
        rest->key = rest_bytes;
        erase(&s.by_size, b);
        insert(&s.by_size, rest);
        rest->next = b->next;
        rest->previous = b->previous;
        b->previous->next = to(rest);
        b->next->previous = to(rest);
        if (s.first.get() == b) s.first = to(rest);
    } else {
        erase(&s.by_size, b);
        bytes = b->key;
        leave(s, b);
    }
    return ptr<UsedBlock>(header);
}
UsedBlock* cut_back(FreeSpace* space, addr* place_of_piece, uint32_t alignment, uint32_t* wanted) {
    FreeSpace& s = *space;
    addr& region = *place_of_piece;
    uint32_t& bytes = *wanted;
    auto* const b = ptr<FreeBlock>(region);
    const uint32_t rest_bytes = b->key - bytes;
    const addr place = region + rest_bytes, header = header_place(place, alignment);
    if (rest_bytes > kSmallestRest) {
        b->key = rest_bytes;
        erase(&s.by_size, b);
        insert(&s.by_size, b);
        region = place;
    } else {
        erase(&s.by_size, b);
        bytes = b->key;
        leave(s, b);
    }
    return ptr<UsedBlock>(header);
}
// before: the last free block below the piece, or the end of the list
void put_behind(FreeSpace* space, FreeBlock* before, FreeBlock* piece, uint32_t bytes) {
    FreeSpace& s = *space;
    FreeBlock* const end = &s.end;
    FreeBlock* const after = before == end ? s.first.get() : before->next.get();
    const bool touches_after = after != end && to_guest(piece) + bytes == to_guest(after);
    if (before != end && to_guest(before) + before->key == to_guest(piece)) {
        if (touches_after) {
            before->key += after->key + bytes;
            erase(&s.by_size, after);
            erase(&s.by_size, before);
            insert(&s.by_size, before);
            before->next = after->next;
            after->next->previous = to(before);
            --s.count;
        } else {
            before->key += bytes;
            erase(&s.by_size, before);
            insert(&s.by_size, before);
        }
    } else if (touches_after) {
        piece->previous = after->previous;
        after->previous->next = to(piece);
        piece->next = after->next;
        after->next->previous = to(piece);
        piece->key = after->key + bytes;
        erase(&s.by_size, after);
        insert(&s.by_size, piece);
        if (s.first.get() == after) s.first = to(piece);
    } else {
        if (before == end) {
            after->previous = to(piece);
            piece->next = to(after);
            piece->previous = to(end);
            piece->key = bytes;
            s.first = to(piece);
        } else {
            before->next = to(piece);
            after->previous = to(piece);
            piece->next = to(after);
            piece->previous = to(before);
            piece->key = bytes;
        }
        ++s.count;
        insert(&s.by_size, piece);
    }
}
void put_free(FreeSpace* s, addr region, uint32_t bytes) {
    auto* const piece = ptr<FreeBlock>(region);
    FreeBlock* const end = &s->end;
    if (s->first.get() == end) {
        s->first = to(piece);
        piece->key = bytes;
        piece->previous = piece->next = to(end);
        ++s->count;
        insert(&s->by_size, piece);
        return;
    }
    if (s->first.value > region) { put_behind(s, end, piece, bytes); return; }
    for (FreeBlock* b = s->first.get(); b && b != end; b = b->next.get()) {
        if (b->next.get() == end || (to_guest(b) < region && b->next.value > region)) { put_behind(s, b, piece, bytes); return; }
    }
}
void start_free(FreeSpace* s, void* owner, addr from, uint32_t bytes) { start(*s, owner, from, bytes); }

// ---- heap --------------------------------------------------------------------------------------------------------
namespace {
uint32_t power_of_two(uint32_t alignment) { return std::max(16u, std::bit_ceil(alignment)); }
// Everything that has to be cut out: header, alignment, contents.
uint32_t whole_size(uint32_t alignment, uint32_t bytes) { return ((bytes + 15) & ~15u) + (~(alignment - 1) & (alignment + 15)) + alignment - 16; }
void* enter(Heap& h, UsedBlock* b, addr region, uint32_t bytes) {
    h.used += bytes;
    h.free -= bytes;
    ++h.allocations;
    b->size = bytes;
    b->region = region;
    h.first->previous = to(b);
    b->previous = to(&h.end);
    b->next = h.first;
    h.first = to(b);
    ++h.blocks;
    fill_unset(b + 1, region + bytes - to_guest(b + 1));
    return b + 1;
}
}
void Heap::create(addr from, addr until, const char* text) {
    memory_end = (until + 15) & ~15u;
    memory = (from + 15) & ~15u;
    size = memory_end - memory;
    std::strncpy(name, text, sizeof name);
    name[15] = 0;
    reset();
}
void Heap::reset() {
    free = size;
    used = 0;
    allocations = 0;
    start(space, this, memory, size);
    self = to(this);
    first = to(&end);
    blocks = 0;
}
void Heap::close() {
    memory = memory_end = size = 0;
    start_free(&space, this, 0, 0);
    self = to(this);
    first = to(&end);
    blocks = 0;
}
// For comparisons: everything but the FreeBlock that will stand in front.
void tell_released(const UsedBlock* b) { port::block_released(b->region + sizeof(FreeBlock), b->size - sizeof(FreeBlock)); }
void tell_taken(const UsedBlock* b) { port::block_taken(b->region, b->size); }
namespace {
uint32_t scattered() {                                   // XMN_ENGINE_HEAP_SCATTER, see memory.h
    static uint32_t state = [] { const char* const v = std::getenv("XMN_ENGINE_HEAP_SCATTER"); return v ? uint32_t(std::strtoul(v, nullptr, 0)) : 0; }();
    if (!state) return 0;
    state ^= state << 13, state ^= state >> 17, state ^= state << 5;
    return state % 5 * 16;
}
} // namespace
void* Heap::allocate(uint32_t alignment, uint32_t bytes) {
    if (this == &ref<Heap>(original::kEngineHeap)) bytes += scattered(); // the small heaps have no room to spare
    alignment = power_of_two(alignment);
    uint32_t whole = whole_size(alignment, bytes);
    auto* const piece = static_cast<FreeBlock*>(lower_bound(&space.by_size, &whole));
    if (!piece) return nullptr;
    UsedBlock* const b = cut_front(&space, piece, alignment, &whole);
    enter(*this, b, to_guest(piece), whole);
    tell_taken(b);
    return b + 1;
}
void* Heap::allocate_high(uint32_t alignment, uint32_t bytes) {
    alignment = power_of_two(alignment);
    uint32_t whole = whole_size(alignment, bytes);
    FreeBlock* const none = &space.end;
    FreeBlock* piece = space.first.get();
    if (piece == none) return nullptr;
    while (piece->next.get() != none) piece = piece->next.get();
    while (piece != none && piece->key < whole) piece = piece->previous.get();
    if (piece == none) return nullptr;
    addr region = to_guest(piece);
    UsedBlock* const b = cut_back(&space, &region, alignment, &whole);
    enter(*this, b, region, whole);
    tell_taken(b);
    return b + 1;
}
void Heap::release(void* p) {
    const addr a = to_guest(p);
    if (a < memory || a >= memory_end) return;
    UsedBlock* const b = static_cast<UsedBlock*>(p) - 1;
    const addr region = b->region;
    const uint32_t bytes = b->size;
    tell_released(b);
    b->previous->next = b->next;
    b->next->previous = b->previous;
    if (first.get() == b) first = b->next;
    --blocks;
    put_free(&space, region, bytes);
    used -= bytes;
    free += bytes;
}
void* Heap::resize(void* p, uint32_t bytes) {
    if (bytes == 0) { release(p); return nullptr; }
    const addr a = to_guest(p);
    if (a < memory || a >= memory_end) return nullptr;
    UsedBlock* const b = static_cast<UsedBlock*>(p) - 1;
    const uint32_t room = b->region + b->size - a;
    if (bytes > room) {
        void* const moved = allocate(16, bytes);
        if (!moved) return nullptr;
        std::memcpy(moved, p, room);
        release(p);
        return moved;
    }
    const addr last = (a + bytes + 15) & ~15u;
    const uint32_t rest = b->region + b->size - last;
    if (int32_t(rest) > int32_t(kSmallestRest)) {
        put_free(&space, last, rest);
        b->size -= rest;
        used -= rest;
        free += rest;
    }
    ++allocations;
    return p;
}
void start_engine_heap() {
    if (ref<uint32_t>(original::kEngineHeapReady)) return;
    ref<Heap>(original::kEngineHeap).create(original::kEngineHeapMemory, original::kEngineHeapEnd, "Engine Heap");
    ref<uint32_t>(original::kEngineHeapReady) = 1;
}
Heap& engine_heap() {
    start_engine_heap();
    return ref<Heap>(original::kEngineHeap);
}
void* allocate_zeroed(Heap* h, uint32_t count, uint32_t bytes) {
    void* const p = h->allocate(16, count * bytes);
    if (p) std::memset(p, 0, count * bytes);
    return p;
}

// ---- operator new ---------------------------------------------------------------------------------------------------
void push_back(PointerVector* vector, const AnyPtr* value) {
    PointerVector& v = *vector;
    const AnyPtr added = *value;
    const uint32_t count = v.last.get() - v.first.get(), room = v.room.get() - v.first.get();
    if (count == room) {
        const uint32_t more = std::max(room + room / 2, count + 1);
        auto* const items = static_cast<AnyPtr*>(c_malloc(more * 4));
        std::memcpy(items, v.first.get(), count * 4);
        if (v.first) c_free(v.first.get());
        v.first = to(items);
        v.last = to(items + count);
        v.room = to(items + more);
    }
    *v.last.get() = added;
    v.last = to(v.last.get() + 1);
}
AnyPtr* copy_words(const AnyPtr* last, const AnyPtr* first, AnyPtr* to) {
    for (; first != last; ++first, ++to) *to = *first;
    return to;
}
AnyPtr* copy_words_from(const AnyPtr* first, AnyPtr* to, const PointerVector*, const AnyPtr* last) { return copy_words(last, first, to); }
AnyPtr* fill_words(const AnyPtr* value, AnyPtr* to, uint32_t count) {
    for (; count; --count) *to++ = *value;
    return to;
}
void insert_words(PointerVector* vector, AnyPtr* where, uint32_t count, const AnyPtr* value) {
    PointerVector& v = *vector;
    const AnyPtr added = *value;                        // it may lie inside the vector
    AnyPtr *const first = v.first.get(), *const last = v.last.get();
    const uint32_t size = first ? uint32_t(last - first) : 0, room = first ? uint32_t(v.room.get() - first) : 0;
    if (!count) return;
    if (room < size + count) {
        constexpr uint32_t kMost = 0x3fffffff;          // more the original refuses with an exception
        const uint32_t more = std::max(kMost - room / 2 < room ? 0 : room + room / 2, size + count);
        auto* const items = static_cast<AnyPtr*>(c_malloc(more * 4));
        copy_words(last, where, fill_words(&added, copy_words(where, first, items), count));
        if (first) c_free(first);
        v.first = to(items);
        v.last = to(items + size + count);
        v.room = to(items + more);
    } else if (uint32_t(last - where) < count) {
        copy_words(last, where, where + count);
        fill_words(&added, last, count - uint32_t(last - where));
        v.last = to(last + count);
        for (AnyPtr* i = where; i != last; ++i) *i = added;
    } else {
        v.last = to(copy_words(last, last - count, last));
        std::memmove(where + count, where, (last - count - where) * 4);
        for (AnyPtr* i = where; i != where + count; ++i) *i = added;
    }
}
void construct_array(guest::addr first, uint32_t size, int32_t count, guest::addr constructor) {
    for (; count > 0; --count, first += size) port::Original<void(guest::addr)>::call(constructor, port::Convention::Thiscall, first);
}
void* operator_new(uint32_t bytes) {
    if (bytes) return engine_heap().allocate(16, bytes);
    void* const p = c_malloc(0);
    const AnyPtr added = to(p);
    push_back(&ref<PointerVector>(original::kEmptyBlocks), &added);
    return p;
}
void operator_delete(void* p) {
    if (!p) return;
    auto& empty = ref<PointerVector>(original::kEmptyBlocks);
    for (AnyPtr*i = empty.first.get(), *const last = empty.last.get(); i && i != last; ++i) {
        if (i->get() != p) continue;
        c_free(p);
        std::memmove(i, i + 1, (last - i - 1) * 4);
        empty.last = to(last - 1);
        return;
    }
    engine_heap().release(p);
}

// ---- pool --------------------------------------------------------------------------------------------------------------
namespace {
uint32_t stride(const Pool* p) { return ((p->bytes + 15) & ~15u) + sizeof(PoolLink); }
PoolLink* link_of(void* element) { return static_cast<PoolLink*>(element) - 1; }
void set_chunk(Pool* p, uint32_t count, bool exact) {
    p->flags = uint16_t(exact ? p->flags | Pool::Exact : p->flags & ~Pool::Exact);
    p->per_chunk = uint16_t(std::max(count & ~0x70000u, exact ? 1u : 16u));
}
Pool* fill_in(Pool* p, uint32_t bytes, uint32_t per_chunk, addr allocate, addr release, addr destroy) {
    *p = {};
    p->allocate = {allocate};
    p->release = {release ? release : original::kRelease};
    p->bytes = bytes;
    p->destroy = {destroy};
    set_chunk(p, per_chunk, per_chunk & Pool::kExact);
    grow(p);
    set_chunk(p, p->per_chunk / 4, p->flags & Pool::Exact); // later ones are smaller
    if (auto* const all = ref<Ptr<PointerArray>>(original::kPools).get()) append(all, p);
    return p;
}
}
int start_pools() {
    if (ref<uint32_t>(original::kPoolsReady)) return 1;
    std::memset(ptr(original::kPoolsReady), 0, 6 * 4);
    ref<uint32_t>(original::kPoolsReady) = 1;
    ref<Ptr<PointerArray>>(original::kPools) = to(create_array(0x80));
    return 1;
}
int end_pools() {
    if (!ref<uint32_t>(original::kPoolsReady)) return 1;
    destroy(ref<Ptr<PointerArray>>(original::kPools).get());
    ref<addr>(original::kPools) = 0;
    ref<uint32_t>(original::kPoolsReady) = 0;
    return 1;
}
int start_array_pool() {
    if (ref<uint32_t>(original::kArrayPoolReady)) return 1;
    ref<uint32_t>(original::kArrayPoolReady) = 1;
    ref<Ptr<Pool>>(original::kArrayPool) = to(create_pool(sizeof(PointerArray), 0x880, 0, 0, 0));
    return 1;
}
int end_array_pool() {
    if (!ref<uint32_t>(original::kArrayPoolReady)) return 1;
    destroy(ref<Ptr<Pool>>(original::kArrayPool).get());
    ref<addr>(original::kArrayPool) = 0;
    ref<uint32_t>(original::kArrayPoolReady) = 0;
    return 1;
}
Pool* create_pool(uint32_t bytes, uint32_t per_chunk, addr allocate, addr release, addr destroy) {
    start_pools();
    auto* const p = static_cast<Pool*>(engine_heap().allocate(16, sizeof(Pool)));
    return fill_in(p, bytes, per_chunk, allocate ? allocate : original::kAllocateChunk, release, destroy);
}
Pool* create_pool_high(uint32_t bytes, uint32_t per_chunk, addr allocate, addr release, addr destroy) {
    start_pools();
    auto* const p = static_cast<Pool*>(engine_heap().allocate_high(16, sizeof(Pool)));
    return fill_in(p, bytes, per_chunk, allocate ? allocate : original::kAllocateChunkHigh, release, destroy);
}
int destroy(Pool* p) {
    auto* const all = ref<Ptr<PointerArray>>(original::kPools).get();
    int32_t i = 0;
    while (i < all->count && all->items.get()[i].get() != p) ++i;
    if (i >= all->count) return 0;
    remove_at(all, i);
    while (Link* const link = p->used.first.get()) {
        if (p->destroy) p->destroy.at_depth(0x10, static_cast<PoolLink*>(link) + 1);
        if (p->used.first.get() == link) remove(&p->used, link); // destroy() may have given it back
    }
    while (p->unused.first) remove(&p->unused, p->unused.first.get());
    while (Link* const chunk = p->chunks.first.get()) {
        remove(&p->chunks, chunk);
        if (p->release.at == original::kRelease) engine_heap().release(chunk); // others are never called
    }
    engine_heap().release(p);
    return 1;
}
void grow(Pool* p) {
    const uint32_t step = stride(p), count = p->per_chunk;
    auto* const chunk = static_cast<PoolLink*>(p->allocate(count * step + sizeof(PoolLink)));
    push_back(&p->chunks, chunk);
    for (uint32_t i = 0; i < count; ++i) push_front(&p->unused, ptr<Link>(to_guest(chunk + 1) + i * step));
}
void* take(Pool* p) {
    if (!p->unused.first) grow(p);
    auto* const link = static_cast<PoolLink*>(p->unused.first.get());
    remove(&p->unused, link);
    push_front(&p->used, link);
    p->most_used = int32_t(std::max(uint32_t(p->most_used), uint32_t(p->used.count)));
    port::block_taken(to_guest(link + 1), p->bytes);
    fill_unset(link + 1, p->bytes);
    return link + 1;
}
void give_back(Pool* p, void* element) {
    port::block_released(to_guest(element), p->bytes);
    Link* const link = link_of(element);
    remove(&p->used, link);
    push_front(&p->unused, link);
}
void give_back_all(Pool* p) { while (p->used.first) give_back(p, static_cast<PoolLink*>(p->used.first.get()) + 1); }
void* resize_block(void* block, uint32_t bytes) { return engine_heap().resize(block, bytes); }
void drop_empty_pool_chunks() {                         // the list keeps its place in `current`, as all walks of such lists do
    const auto all = [] { return ref<Ptr<PointerArray>>(original::kPools).get(); };
    PointerArray* a = all();
    if (!a->count) { a->current = -1; return; }
    a->current = 0;
    for (AnyPtr p = a->items.get()[0]; p;) {
        drop_empty_chunks(static_cast<Pool*>(p.get()));
        a = all();
        if (a->current < 0 || a->current + 1 >= a->count) { a->current = -1; return; }
        p = a->items.get()[++a->current];
    }
}
void drop_empty_chunks(Pool* p) {
    const uint32_t bytes = p->per_chunk * stride(p) + sizeof(PoolLink); // the first chunk was larger, but only this much of it is looked at
    for (Link *chunk = ptr<Link>(p->chunks.first->next.value), *next; chunk; chunk = next) { // the first one stays
        next = chunk->next.get();
        const auto inside = [&](const Link* l) { return to_guest(l) >= to_guest(chunk) && to_guest(l) < to_guest(chunk) + bytes; };
        const Link* used = p->used.first.get();
        while (used && !inside(used)) used = used->next.get();
        if (used) continue;
        for (Link *l = p->unused.first.get(), *after; l; l = after) {
            after = l->next.get();
            if (inside(l)) remove(&p->unused, l);
        }
        remove(&p->chunks, chunk);
        p->release(chunk);
    }
}

// ---- pool of a class -------------------------------------------------------------------------------------------------------
void ClassPool::create(Heap* h, uint32_t source_line, uint32_t bytes, uint32_t count, uint32_t align, const char* source, uint32_t, bool) {
    auto& all = ref<Ptr<ClassPool>>(original::kClassPools);
    next = all;
    all = to(this);
    heap = to(h);
    line = source_line;
    chunks = unused = {};
    per_chunk = uint16_t(count);
    alignment = uint16_t(std::max(align, 4u));
    stride = uint16_t((bytes + align - 1) & ~(align - 1));
    chunk_bytes = (uint32_t(per_chunk) * stride + align + 7) & ~(align - 1);
    file = to(source);
    kind = 2;
}
void fill_element(const ClassPool& pool, void* element) {
    if (engine_heap_fill < 0) return;
    auto* const e = static_cast<char*>(element);
    char kept[16];
    const original::KeptField* field = nullptr;
    for (const original::KeptField& k : original::kKeptFields)
        if (k.pool == to_guest(&pool)) field = &k;
    if (field) std::memcpy(kept, e + field->offset, field->bytes);
    std::memset(e + 4, engine_heap_fill, pool.stride - 4);
    if (field) std::memcpy(e + field->offset, kept, field->bytes);
}
void ClassPool::grow() {
    auto* const chunk = static_cast<AnyPtr*>(heap->allocate(alignment, chunk_bytes));
    chunk[0] = chunks;
    addr element = to_guest(chunk) + chunk_bytes - uint32_t(per_chunk) * stride;
    chunks = {to_guest(chunk)};
    chunk[1] = {element};
    // The original counts with 16 bits: a pool for 0 elements would never end.
    for (uint32_t i = 1; i < per_chunk; ++i, element += stride) ref<addr>(element) = element + stride;
    ref<addr>(element) = 0;
    unused = chunk[1];
    // A new element has no last owner: what is kept from one starts at 0 (the original reads what the heap held there).
    for (const original::KeptField& k : original::kKeptFields)
        if (k.pool == to_guest(this))
            for (uint32_t i = 0; i < per_chunk; ++i) std::memset(ptr(chunk[1].value + i * stride + k.offset), 0, k.bytes);
}
void ClassPool::release() {
    if (kind == 0) return;
    for (auto* chunk = static_cast<AnyPtr*>(chunks.get()); chunk;) {
        auto* const after = static_cast<AnyPtr*>(chunk->get());
        heap->release(chunk);
        chunk = after;
    }
    chunks = unused = {};
}
void ClassPool::leave_list() {
    release();
    auto& all = ref<Ptr<ClassPool>>(original::kClassPools);
    if (all.get() == this) { all = next; return; }
    ClassPool* p = all.get();
    if (!p) return;
    while (p->next.get() != this) p = p->next.get();
    p->next = next;
}
void release_class_pools() { for (ClassPool* p = ref<Ptr<ClassPool>>(original::kClassPools).get(); p; p = p->next.get()) if (p->kind == 2) p->release(); }

void* copy_bytes(void* to, const void* from, uint32_t count) { return std::memcpy(to, from, count); }
void* fill_bytes(void* to, uint32_t value, uint32_t count) { return std::memset(to, uint8_t(value), count); }
void drop_empty_pool_set(addr owner) {
    auto* const pools = ptr<Ptr<Pool>>(owner + 0x54);
    for (uint32_t i = 0; i < 24; ++i) {
        Pool* const p = pools[i].get();
        if (!p) return;
        if (!p->used.count) {
            destroy(p);
            pools[i] = {};
            return;
        }
        drop_empty_chunks(p);
    }
}
} // namespace xmn::zge
