#pragma once
// The arrays of the physics objects, ours: listeners, properties and the lists of a world, growing as the original's do (0x6d2430: to twice the
// room, one at first). A removed listener leaves its place empty, the next one added takes it; listeners are told last first.
#include "runtime/guest.h"

namespace xmn::bodies {
using guest::addr, guest::ref;

// Where the objects of this file come from. kind: of the original's memory. Else the memory of the game's physics.
struct BodyHeap { addr (*take)(uint32_t bytes, uint32_t kind); void (*give)(addr, uint32_t bytes, uint32_t kind); };
void use_body_heap(BodyHeap);                              // tests, and the comparison beside the original's objects
addr take_memory(uint32_t bytes, uint32_t kind);           // zeroed
void give_memory(addr, uint32_t bytes, uint32_t kind);
constexpr uint32_t kArrayMemory = 0x14, kBodyMemory = 0x2a, kMotionMemory = 0x2b, kWorldMemory = 0x2c;

struct Array {                                             // hkArray
    addr items;
    int32_t count;
    uint32_t room;                                         // bit 31: the items are not the array's to release
    static constexpr uint32_t kForeign = 0x80000000, kRoom = 0x3fffffff;
    uint32_t size() const { return room & kRoom; }
};
static_assert(sizeof(Array) == 12);
inline constexpr Array kEmptyArray{0, 0, Array::kForeign};

// The next item, of `bytes`; the caller fills it.
addr append(Array&, uint32_t bytes);
void release(Array&, uint32_t bytes);                      // the memory, not the array

// Listeners: addresses, 0 for a place that was left.
void add_listener(Array&, addr listener);
void remove_listener(Array&, addr listener);               // one that is not there: nothing
// Tells the listeners one of their virtual functions about `about`, the last first. One that takes itself off is not asked again.
using Tell = void (*)(addr listener, uint32_t slot, addr about);
void tell_listeners(const Array&, uint32_t slot, addr about, Tell);
// The same, then the empty places go (a world's lists).
void tell_and_tidy(Array&, uint32_t slot, addr about, Tell);
} // namespace xmn::bodies
