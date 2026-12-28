#pragma once
// Memory that the game shares with the physics: blocks, arrays, and a pile for what lives as long as one function call.
#include "zge/containers.h"
#include <new>

namespace xmn::zge {
struct Pool;
struct PointerArray;
struct PhysicsMemory {                                   // as far as every kind of it has the same fields
    uint32_t table, unknown_04[3], unknown_10, unknown_14, users, unknown_1c;
    addr next, unknown_24, first, end;                   // 20: the pile
    uint32_t unknown_30[7];
    PhysicsMemory* construct();
    void set_pile(addr start, uint32_t bytes);
};
static_assert(offsetof(PhysicsMemory, next) == 0x20 && sizeof(PhysicsMemory) == 0x4c);
// The kind the game makes: pieces up to 8 KB come from pools of 24 sizes, larger ones from the heap of the engine.
struct FreeListMemory {                                  // zhkFreeListMemory
    static constexpr int32_t kSizes = 24;
    PhysicsMemory head;
    uint32_t unknown_4c;
    Ptr<PointerArray> large;                             // +50: what came from the heap
    Ptr<Pool> pools[kSizes];                             // +54, made at the first use
    static int32_t size_index(int32_t bytes);            // -1: too large for a pool
    static int32_t size_of_index(uint32_t index);        // -1: no such size
    void* allocate(int32_t bytes, uint32_t use);         // the kind of use counts for nothing here
    void release(void*);
    // The same pair under the names of the library; it goes through the table of the object.
    void* allocate_chunk(int32_t bytes, uint32_t use);
    void release_chunk(void*, int32_t bytes, uint32_t use);
    void destruct();
    FreeListMemory* destroy(uint32_t free);
};
static_assert(offsetof(FreeListMemory, large) == 0x50 && sizeof(FreeListMemory) == 0xb4);
void* take_block(uint32_t bytes, uint32_t kind);
void free_block(void*, uint32_t bytes, uint32_t kind);
// Give back in the opposite order.
void* take_scratch(uint32_t bytes);
void return_scratch(void*);
void grow_array(void* array, uint32_t bytes), reserve_array(void* array, int32_t most, uint32_t bytes); // bytes of one item

template <class T> struct PhysicsArray {
    static constexpr uint32_t kForeign = 0x80000000, kRoom = 0x3fffffff, kMemoryKind = 0x14;
    Ptr<T> items;
    int32_t count;
    uint32_t room;                                       // the top bit: the memory is not its own
    uint32_t size() const { return room & kRoom; }
    T* begin() const { return items.get(); }
    T* end() const { return items.get() + count; }
    T& operator[](int32_t i) const { return items.get()[i]; }
    T& add() {                                           // the new item keeps what the memory held
        if (count == int32_t(size())) grow_array(this, sizeof(T));
        return items.get()[count++];
    }
    void add(const T& v) { add() = v; }
    void reserve(int32_t n) {                            // for so many in all
        if (const int32_t most = int32_t(size()); most < n) reserve_array(this, n < 2 * most ? 2 * most : n, sizeof(T));
    }
    void remove(int32_t i) { items.get()[i] = items.get()[--count]; } // the last one takes the place
    void free() {
        if (!(room & kForeign)) free_block(items.get(), size() * sizeof(T), kMemoryKind);
    }
};

// A local variable on a boundary of 16 bytes that the library may read and write.
template <class T> class AlignedTemporary {
    struct alignas(4) Room { char bytes[sizeof(T) + 16]; };
    port::Temporary<Room> room_;
    T* object_ = ::new (guest::ptr((guest::to_guest(&*room_) + 15) & ~15u)) T{};
public:
    T& operator*() const { return *object_; }
    T* operator->() const { return object_; }
    T* get() const { return object_; }
};
class WorkMemory {                                       // lives until the end of the block
    void* memory_;
public:
    explicit WorkMemory(uint32_t bytes) : memory_(take_scratch((bytes + 16) & ~15u)) {}
    ~WorkMemory() { return_scratch(memory_); }
    WorkMemory(const WorkMemory&) = delete;
    WorkMemory& operator=(const WorkMemory&) = delete;
    addr at() const { return guest::to_guest(memory_); }
    template <class T> T* as() const { return static_cast<T*>(memory_); }
};
// An array in such memory. It may grow, then it moves into other memory.
template <class T> class WorkArray {
    mutable PhysicsArray<T> all_;
    void* start_;
public:
    WorkArray(int32_t count, int32_t most) : start_(take_scratch((uint32_t(most) * sizeof(T) + 16) & ~15u)) { all_ = {{guest::to_guest(start_)}, count, uint32_t(most) | PhysicsArray<T>::kForeign}; }
    ~WorkArray() {
        return_scratch(start_);
        all_.free();
    }
    WorkArray(const WorkArray&) = delete;
    WorkArray& operator=(const WorkArray&) = delete;
    PhysicsArray<T>* operator->() const { return &all_; }
    PhysicsArray<T>* get() const { return &all_; }
    T& operator[](int32_t i) const { return all_[i]; }
};
} // namespace xmn::zge
