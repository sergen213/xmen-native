#include "world/setters.h"
#include "port/frame.h"
#include "world/original.h"

namespace xmn::world {
addr create_effect(EffectOrder* order) {
    if (!order->definition && order->name) order->definition = original::effect_record(order->name);
    if (!order->definition) return 0;
    order->name = guest::ref<uint32_t>(order->definition + 0xc);
    void* const memory = original::effect_pool().take();
    port::Frame::plain(8).next_call(1);                    // what starts with the effect finds garbage on the stack
    const addr effect = original::construct_ordered_effect(memory, order);
    // Nobody sets the two bytes behind the flags of an order, and the effect copies them.
    port::garbage(guest::ptr(effect + 0x92), 2);
    return effect;
}
void set_effect_matrix(addr effect, const Matrix* to) {
    constexpr uint8_t kMoved = 2;
    guest::ref<Matrix>(effect + 0x40) = *to;
    guest::ref<uint8_t>(effect + 0x91) |= kMoved;
}
} // namespace xmn::world
