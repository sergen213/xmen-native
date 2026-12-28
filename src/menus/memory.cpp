#include "menus/memory.h"
#include "menus/original.h"

namespace xmn::menus {
namespace {
constexpr uint32_t whole_units(uint32_t bytes) { return bytes < 16 ? 16 : (bytes + 15) & ~15u; }
}

void* allocate_for_memory(uint32_t bytes) { return bytes ? zge::engine_heap().allocate(16, bytes) : nullptr; }
Memory* create_memory(uint32_t bytes, const Memory::Source* source) {
    for (Memory& m : original::memories()) {
        if (m.in_use) continue;
        m.in_use = 1;
        m.source = source ? *source : original::usual_memory();
        const uint32_t room = whole_units(bytes);
        auto* const first = static_cast<Block*>(m.source.allocate(room));
        if (!first) {
            m.in_use = 0;
            return nullptr;
        }
        auto* const last = reinterpret_cast<Block*>(reinterpret_cast<char*>(first) + room - sizeof(Block));
        m.first = {guest::to_guest(first)};
        m.last = {guest::to_guest(last)};
        m.search_from = {};
        last->is_free = 0;
        last->next = {};
        last->previous = m.first;
        first->is_free = 1;
        first->previous = {};
        first->next = m.last;
        return &m;
    }
    return nullptr;
}
void* take(Memory* m, uint32_t bytes) {
    constexpr uint32_t kLeastRest = 32;                     // a smaller rest stays with the block
    const uint32_t size = whole_units(bytes), wanted = size + uint32_t(sizeof(Block));
    Block* b = m->search_from ? m->search_from.get() : m->first.get();
    while (b && !(b->is_free && b->room() >= wanted)) b = b->next.get();
    if (!b) return nullptr;
    if (b->room() - wanted >= kLeastRest) {
        const Ptr<Block> rest{guest::to_guest(b) + wanted};
        rest->next = b->next;
        b->next->previous = rest;
        b->next = rest;
        rest->previous = {guest::to_guest(b)};
        rest->is_free = 1;
    }
    m->search_from = b->next;
    b->bytes = bytes;
    b->is_free = 0;
    port::block_taken(guest::to_guest(b + 1), b->room());
    zge::fill_unset(b + 1, b->room());
    return b + 1;
}
void* take(uint32_t bytes) { return take(original::menu_memory(), bytes); }
void release(void* p) {
    if (!p) return;
    Block* const b = static_cast<Block*>(p) - 1;
    original::menu_memory()->search_from = {};
    port::block_released(guest::to_guest(p), b->room());
    b->is_free = 1;
    if (Block* const n = b->next.get(); n->is_free) {
        b->next = n->next;
        n->next->previous = {guest::to_guest(b)};
    }
    if (Block* const before = b->previous.get(); before && before->is_free) {
        before->next = b->next;
        b->next->previous = b->previous;
    }
}
} // namespace xmn::menus
