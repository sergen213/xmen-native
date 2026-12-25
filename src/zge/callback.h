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
    explicit operator bool() const { return at != 0; }
    bool operator==(const Callback&) const = default;
};
static_assert(sizeof(Callback<void()>) == 4);

struct AnyPtr {                                         // to something without a type
    addr value = 0;
    void* get() const { return guest::ptr(value); }
    explicit operator bool() const { return value != 0; }
};
} // namespace xmn::zge
