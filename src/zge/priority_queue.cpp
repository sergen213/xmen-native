#include "zge/priority_queue.h"
#include "zge/memory.h"

namespace xmn::zge {
namespace {
constexpr uint32_t kTaken = 0x4a552a4;                       // where take() leaves the entry
}
void PriorityQueue::create(uint32_t largest_first_, int32_t capacity_) {
    constexpr int32_t kLeast = 10;
    const int32_t room = capacity_ < kLeast ? kLeast : capacity_;
    const uint32_t bytes = uint32_t(room) * sizeof(QueueEntry) + sizeof(QueueEntry);
    void* const memory = bytes ? engine_heap().allocate(16, bytes) : nullptr;
    largest_first = largest_first_;
    entries = {guest::to_guest(memory)};
    capacity = room;
    used = 0;
    entries.get()[0] = {largest_first_ ? 0xffffffffu : 0u, 0};
}
void PriorityQueue::destroy() {
    if (!entries) return;
    engine_heap().release(entries.get());
    entries = {};
}
int PriorityQueue::add(uint32_t key, addr item) {
    if (used == capacity) return 0;
    int32_t at = ++used;
    QueueEntry* const e = entries.get();
    for (int32_t parent = at / 2; before(key, e[parent].key); parent = at / 2) {
        e[at] = e[parent];
        at = parent;
    }
    e[at] = {key, item};
    return 1;
}
void PriorityQueue::sift_down(int32_t at, QueueEntry moving) {
    QueueEntry* const e = entries.get();
    for (int32_t child = at * 2; child <= used; child = at * 2) {
        if (child != used && before(e[child + 1].key, e[child].key)) ++child;
        if (!before(e[child].key, moving.key)) break;
        e[at] = e[child];
        at = child;
    }
    e[at] = moving;
}
QueueEntry* PriorityQueue::take() {
    if (!used) return nullptr;
    auto* const taken = guest::ptr<QueueEntry>(kTaken);
    *taken = entries.get()[1];
    const QueueEntry last = entries.get()[used];
    --used;
    sift_down(1, last);
    return taken;
}
QueueEntry* PriorityQueue::first() const { return used ? entries.get() + 1 : nullptr; }
int PriorityQueue::remove(addr item) {
    if (!used) return 0;
    int32_t at = 1;
    while (entries.get()[at].item != item)
        if (++at > used) return 0;
    const QueueEntry last = entries.get()[used];
    --used;
    sift_down(at, last);                                     // sic: the last one never rises above its new parent
    return 1;
}
} // namespace xmn::zge
