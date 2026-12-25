#pragma once
// Everything of the physics (Havok) that this module calls. It will be replaced by src/physics; nothing else here knows its functions.
#include "heroes/hero_body.h"

namespace xmn::heroes::original {
template <class S> consteval port::Original<S> plain(port::addr at) { return {"xmen", at, port::Convention::Cdecl}; }
template <class S> consteval port::Original<S> cleaning(port::addr at) { return {"xmen", at, port::Convention::Stdcall}; }
template <class S> consteval port::Original<S> method(port::addr at) { return {"xmen", at, port::Convention::Thiscall}; }
using port::addr;
inline constexpr auto grow_array = plain<void(void*, uint32_t)>(0x6d2430);
inline constexpr auto set_body_place = method<void(uint8_t*, const Vector*)>(0x70fb90);
inline constexpr auto set_phantom_place = method<void(uint8_t*, const Vector*, uint32_t)>(0x6fc4f0);
inline constexpr auto make_capsule_shape = method<PhysicsObject*(PhysicsObject*, const Vector*, const Vector*, float)>(0x6d7f40);
inline constexpr auto make_sphere = method<PhysicsObject*(PhysicsObject*, float)>(0x6d6670);
inline constexpr auto make_shape_phantom = method<PhysicsObject*(PhysicsObject*, PhysicsObject*, const Matrix*, uint32_t)>(0x6fa350);
inline constexpr auto make_box_phantom = method<PhysicsObject*(PhysicsObject*, const zge::Box*, uint32_t)>(0x6fb720);
inline constexpr auto reserve_array = plain<void(void*, int32_t, uint32_t)>(0x6d23c0);
inline constexpr auto add_to_phantom = method<void(uint8_t*, Collidable*)>(0x6fb620);
inline constexpr auto cast_ray = method<void(void*, const void*, void*)>(0x6f5f20);
inline constexpr auto sort_ray_hits = method<void(void*)>(0x6d8dc0);
inline constexpr auto mass_of_motion = method<zge::x87(uint8_t*)>(0x6fbd70);
inline void* allocate_physics(uint32_t bytes, uint32_t kind) { return port::virtual_call<void*>(guest::ref<Ptr<void*>>(0x9b1660).get(), 4, bytes, kind); }
inline constexpr auto listen_to_overlaps = method<void(uint8_t*, addr)>(0x6f59b0);
inline constexpr auto add_phantom = method<void(void*, uint8_t*)>(0x6f6870);
inline constexpr auto remove_phantom = method<void(void*, uint8_t*)>(0x6f6450);
inline constexpr auto place_of_capsule = method<const Vector*(Capsule*)>(0x70fb80);
inline constexpr auto cast_shape = method<void(void*, addr, const void*, void*, uint32_t)>(0x6f6620);
inline constexpr auto find_contacts = method<void(void*, addr, uint32_t, void*)>(0x6f9060);
inline void free_physics(addr p, uint32_t bytes, uint32_t kind) { port::virtual_call<void>(guest::ref<Ptr<void*>>(0x9b1660).get(), 5, p, bytes, kind); }
inline constexpr auto set_capsule = method<void(uint8_t*, const CapsuleSettings*)>(0x70fbe0);
inline constexpr auto set_capsule_shape = method<void(uint8_t*, const CapsuleSettings*)>(0x70fd00);
inline constexpr auto listen_to_capsule = method<void(Capsule*, addr)>(0x710680);
inline constexpr auto ignore_capsule = method<void(Capsule*, addr)>(0x710630);
inline constexpr auto set_box_of_phantom = method<void(uint8_t*, const zge::Box*)>(0x6fb380);
inline constexpr auto cast_ray_in_phantom = method<void(uint8_t*, const void*, void*)>(0x6fb480);
} // namespace xmn::heroes::original
