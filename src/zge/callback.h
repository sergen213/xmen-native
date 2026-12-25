#pragma once
// A function pointer inside an object or an argument of the original: 4 bytes, cdecl.
#include "port/port.h"

namespace xmn::zge {
using port::Ptr;
using guest::addr;
template <class Signature> struct Callback;
template <class R, class... A> struct Callback<R(A...)> {
    addr at;
    R operator()(A... args) const { return port::Original<R(A...)>::call(at, port::Convention::Cdecl, args...); }
    // With the stack as deep as in the original, see port::call_at_depth. For callbacks that may lead anywhere.
    R at_depth(uint32_t bytes, A... args) const { port::call_at_depth(bytes); return (*this)(args...); }
    explicit operator bool() const { return at != 0; }
    bool operator==(const Callback&) const = default;
};
static_assert(sizeof(Callback<void()>) == 4);

template <class T> Ptr<T> ptr_to(T* p) { return {guest::to_guest(p)}; }

struct AnyPtr {                                         // to something without a type
    addr value = 0;
    void* get() const { return guest::ptr(value); }
    explicit operator bool() const { return value != 0; }
};
} // namespace xmn::zge
