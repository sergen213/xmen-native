// Effect orders and the holders of effects.
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/effect_order.h"

namespace xmn::zge {
namespace {
using port::At;
using port::method;
using port::registers;

constexpr port::Binding kHolders[] = {
    registers<plain<&ObjectHolder::hang>, At::None, At::Eax, At::Ecx>(0x43b090, "zge::ObjectHolder.hang"),
    method<plain<&ObjectHolder::set_listener>>(0x43b0b0, "zge::ObjectHolder.set_listener"),
    method<plain<&ObjectHolder::held_object>>(0x43b0d0, "zge::ObjectHolder.held_object"),
    method<plain<&ObjectHolder::construct>>(0x43b0e0, "zge::ObjectHolder.construct"),
    method<plain<&ObjectHolder::destroy>>(0x43b110, "zge::ObjectHolder.destroy"),
    method<plain<&EffectOrder::construct>>(0x43b140, "zge::EffectOrder.construct"),
};
} // namespace

std::vector<std::span<const port::Binding>> effect_order_bindings() { return {kHolders}; }
} // namespace xmn::zge
