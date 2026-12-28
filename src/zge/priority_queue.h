#pragma once
// A queue of the engine, as a binary heap: the entry with the smallest key comes first, or with `largest_first` the largest. Entry 0 holds a key
// that no other one passes; the heap begins at entry 1. Searches for a way and the timers of the game wait in such queues.
#include "port/port.h"

namespace xmn::zge {
using port::addr;
using port::Ptr;
struct QueueEntry { uint32_t key; addr item; };
struct PriorityQueue {
    int32_t capacity, used;
    uint32_t largest_first;
    Ptr<QueueEntry> entries;

    void create(uint32_t largest_first_, int32_t capacity_); // room for at least 10
    void destroy();                                          // gives the entries back
    int add(uint32_t key, addr item);                        // 0: it is full
    QueueEntry* take();                                      // the first one, in static memory until the next take(); 0 if there is none
    QueueEntry* first() const;                               // 0 if there is none
    int remove(addr item);                                   // the first entry with it; 0: it does not wait
    int is_empty() const { return used == 0; }
private:
    bool before(uint32_t a, uint32_t b) const { return largest_first ? a > b : a < b; }
    void sift_down(int32_t at, QueueEntry);
};
static_assert(sizeof(PriorityQueue) == 0x10);
} // namespace xmn::zge
