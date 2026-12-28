#pragma once
// Forms of our functions that a table of bindings can take: member functions, references and overloads.
#include "port/port.h"

namespace xmn::zge {
namespace detail {
template <class A> struct Form { using Type = A; static A give(A a) { return a; } };
template <class A> struct Form<A&> { using Type = A*; static A& give(A* a) { return *a; } };
template <auto F> struct Plain;
template <class R, class... A, R (*F)(A...)> struct Plain<F> { static R call(typename Form<A>::Type... a) { return F(Form<A>::give(a)...); } };
template <class T, class R, class... A, R (T::*F)(A...)> struct Plain<F> { static R call(T* self, typename Form<A>::Type... a) { return (self->*F)(Form<A>::give(a)...); } };
template <class T, class R, class... A, R (T::*F)(A...) const> struct Plain<F> { static R call(const T* self, typename Form<A>::Type... a) { return (self->*F)(Form<A>::give(a)...); } };
}
template <auto F> inline constexpr auto plain = &detail::Plain<F>::call;                       // plain<&String::destroy>
template <class Signature> constexpr Signature* pick(Signature* f) { return f; }                // pick<void(List*)>(&clear)
template <class Signature, class T> constexpr Signature T::* pick(Signature T::* f) { return f; }
// For a function that only rewritten functions call, and that the original had copied into them or has lost its other callers: the table
// names it, so that it counts, but it is never compared (see port::Binding::library).
constexpr port::Binding only_new_callers(port::Binding b) {
    b.library = true;
    return b;
}
} // namespace xmn::zge
