#include "zge/effect_order.h"
#include "zge/memory.h"
#include "zge/original.h"

namespace xmn::zge {
using guest::ref;

EffectOrder* EffectOrder::construct(uint32_t of, addr holder) {
    table = original::kEffectOrderTable;
    matrix = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    name = of;
    definition = 0;
    owner = holder;
    cleared_80 = 0;
    for (uint32_t i = 0; i < 4; ++i) entry[i] = 0;
    flags = 2;
    return this;
}
ObjectHolder* ObjectHolder::construct(addr of, addr listener, void* with) {
    original::construct_holder(this, of, listener, with);
    object = of;
    table = original::kObjectHolderTable;
    return this;
}
ObjectHolder* ObjectHolder::destroy(uint32_t with_memory) {
    table = original::kObjectHolderTable;
    original::destroy_holder(this);
    if (with_memory & 1) ref<ClassPool>(original::kHolderPool).give_back(this);
    return this;
}
void ObjectHolder::set_listener(addr listener, addr with) {
    moved = listener;
    context = with;
}
addr ObjectHolder::held_object() const { return flags & Gone ? 0 : target; }
void ObjectHolder::hang(Held* what) {
    if (held) held->previous = ptr_to(what);
    what->next = held;
    held = ptr_to(what);
    port::virtual_call<void>(what, 2, this);
}
} // namespace xmn::zge
