#pragma once
// Addresses of the original program that this module still needs.
#include "port/port.h"
#include "zge/math.h"

namespace xmn::movement {
struct Body;
struct Phantom;
struct Contacts;
}
namespace xmn::movement::original {
using port::addr;
template <class S> consteval port::Original<S> plain(addr at) { return {"xmen", at, port::Convention::Cdecl}; }
template <class S> consteval port::Original<S> method(addr at) { return {"xmen", at, port::Convention::Thiscall}; }
template <class T> struct Global {
    addr at;
    T& operator*() const { return guest::ref<T>(at); }
    T* operator->() const { return &guest::ref<T>(at); }
};
// The C library of the program has other last digits than ours.
inline zge::x87 arc_cosine(zge::x87 v) { return port::OriginalAt<long double(long double), port::At::St0, port::At::St0>{0x775a10}(v); }

constexpr float kFarthest = 3.40282347e+38f;
// ---- the physics: only world.cpp calls these
inline constexpr auto set_phantom_place = method<void(Phantom*, const zge::Vector*, float distance)>(0x6fc4f0);
inline constexpr auto sort_contacts = method<void(Contacts*)>(0x6d5000);
inline constexpr auto wake_body = method<void(Body*)>(0x6f4ed0);
inline constexpr auto add_body_listener = method<void(Body*, void*)>(0x6f5010), remove_body_listener = method<void(Body*, void*)>(0x6f4e10);
inline constexpr auto add_phantom_listener = method<void(Phantom*, void*)>(0x6f5970), remove_phantom_listener = method<void(Phantom*, void*)>(0x6f58d0);
inline constexpr auto set_property = method<void(Phantom*, uint32_t key, void* value, uint32_t)>(0x6fbab0);
inline constexpr auto remove_property = method<void(Phantom*, void* old, uint32_t key)>(0x6fb9f0);
inline constexpr auto grow_array = plain<void(void* array, uint32_t bytes)>(0x6d2430);
inline constexpr auto reserve_array = plain<void(void* array, int32_t most, uint32_t bytes)>(0x6d23c0);
inline constexpr Global<guest::Ptr<uint8_t>> heap{0x9b1660};

// ---- tables of functions
inline constexpr addr kContactsTable = 0x7ab534;
inline constexpr addr kCountedTable = 0x7aeaf8, kProxyTable = 0x7f392c, kProxyBodyTable = 0x7f3914, kProxyPhantomTable = 0x7f38fc, kBodyListenerTable = 0x7b75e8, kPhantomListenerTable = 0x7f38b8;
inline constexpr addr kContextTable = 0x7f39e4, kStatesTable = 0x7f3a54, kJumpingTable = 0x7f3a14, kInAirTable = 0x7f3a38, kOnGroundTable = 0x7f3a68;
} // namespace xmn::movement::original
