#pragma once
// The properties of a class in the order in which the original makes them: name in scripts and first value. They are taken apart in the
// opposite order.
#include "menus/property.h"
#include <tuple>

namespace xmn::menus {
template <class C, class P> struct Part { P C::*member; world::OriginalText name; typename P::Value first; };
template <class C, class P> constexpr Part<C, P> part(P C::*member, world::OriginalText name, std::type_identity_t<typename P::Value> first = {}) { return {member, name, first}; }

template <class Object, class... P> void construct_parts(Object* o, const std::tuple<P...>& all) {
    std::apply([o](const auto&... p) { ((o->*p.member).construct(p.name, o, p.first), ...); }, all);
}
template <class Object, class... P> void destruct_parts(Object* o, const std::tuple<P...>& all) {
    [&]<size_t... I>(std::index_sequence<I...>) {
        ((o->*std::get<sizeof...(P) - 1 - I>(all).member).destruct(), ...);
    }(std::index_sequence_for<P...>{});
}
} // namespace xmn::menus
