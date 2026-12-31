#include "bodies/listeners.h"
#include "zge/physics_memory.h"

namespace xmn::bodies {
namespace {
BodyHeap g_heap{[](uint32_t bytes, uint32_t kind) { return guest::to_guest(zge::take_block(bytes, kind)); },
                [](addr block, uint32_t bytes, uint32_t kind) { zge::free_block(guest::ptr(block), bytes, kind); }};
}
void use_body_heap(BodyHeap heap) { g_heap = heap; }
addr take_memory(uint32_t bytes, uint32_t kind) {
    const addr block = g_heap.take(bytes, kind);
    std::memset(guest::ptr(block), 0, bytes);
    return block;
}
void give_memory(addr block, uint32_t bytes, uint32_t kind) { g_heap.give(block, bytes, kind); }

addr append(Array& a, uint32_t bytes) {
    if (uint32_t(a.count) == a.size()) {
        const uint32_t room = a.count ? uint32_t(a.count) * 2 : 1;
        const addr block = take_memory(room * bytes, kArrayMemory);
        if (a.count) std::memcpy(guest::ptr(block), guest::ptr(a.items), uint32_t(a.count) * bytes);
        release(a, bytes);
        a.items = block;
        a.room = (a.room & 0x40000000) | room;
    }
    return a.items + uint32_t(a.count++) * bytes;
}
void release(Array& a, uint32_t bytes) {
    if (!(a.room & Array::kForeign) && a.items) give_memory(a.items, a.size() * bytes, kArrayMemory);
}

void add_listener(Array& a, addr listener) {
    for (int32_t i = 0; i < a.count; ++i)
        if (!ref<addr>(a.items + 4 * uint32_t(i))) {
            ref<addr>(a.items + 4 * uint32_t(i)) = listener;
            return;
        }
    ref<addr>(append(a, 4)) = listener;
}
void remove_listener(Array& a, addr listener) {
    for (int32_t i = 0; i < a.count; ++i)
        if (ref<addr>(a.items + 4 * uint32_t(i)) == listener) {
            ref<addr>(a.items + 4 * uint32_t(i)) = 0;
            return;
        }
}
void tell_listeners(const Array& a, uint32_t slot, addr about, Tell tell) {
    for (int32_t i = a.count; i-- > 0;)                    // the items may move while they are told
        if (const addr listener = ref<addr>(a.items + 4 * uint32_t(i))) tell(listener, slot, about);
}
void tell_and_tidy(Array& a, uint32_t slot, addr about, Tell tell) {
    tell_listeners(a, slot, about, tell);
    for (int32_t i = a.count; i-- > 0;) {
        if (ref<addr>(a.items + 4 * uint32_t(i))) continue;
        --a.count;
        std::memmove(guest::ptr(a.items + 4 * uint32_t(i)), guest::ptr(a.items + 4 * uint32_t(i + 1)), 4 * uint32_t(a.count - i));
    }
}
} // namespace xmn::bodies
