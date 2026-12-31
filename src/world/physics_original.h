#pragma once
// All that this module takes from Havok: its functions and the fields of its objects. src/physics will take the place of this header.
#include "world/base.h"

namespace xmn::world {
struct Ray;
struct RayHits;
namespace original {
using port::Convention;
template <class S> constexpr port::Original<S> plain(addr at) { return {"xmen", at, Convention::Cdecl}; }
template <class S> constexpr port::Original<S> method(addr at) { return {"xmen", at, Convention::Thiscall}; }
inline constexpr auto cast_ray = method<void(void* world, const Ray*, RayHits*)>(0x6f5f20);
inline constexpr auto grow_array = plain<void(void* array, uint32_t bytes)>(0x6d2430);
inline addr allocate_physics(uint32_t bytes) { return port::virtual_call<addr>(guest::ptr(guest::ref<addr>(0x9b1660)), 4, bytes, 0x14); }
inline void release_physics(addr memory, uint32_t bytes) {
    port::garbage(guest::ptr(memory), bytes);
    port::virtual_call<void>(guest::ptr(guest::ref<addr>(0x9b1660)), 5, memory, bytes, 0x14);
}
inline addr allocate_physics_block(uint32_t bytes, uint32_t kind) { return port::virtual_call<addr>(guest::ptr(guest::ref<addr>(0x9b1660)), 4, bytes, kind); }
inline void release_physics_block(addr memory, uint32_t bytes, uint32_t kind) {
    port::garbage(guest::ptr(memory), bytes);
    port::virtual_call<void>(guest::ptr(guest::ref<addr>(0x9b1660)), 5, memory, bytes, kind);
}
inline constexpr auto construct_map = method<addr(addr memory)>(0x6d29a0); // hkStringMap: text -> number
inline constexpr auto destruct_map = method<void(addr map)>(0x6d29e0);
inline constexpr auto first_key = method<addr(addr map)>(0x6d2760);
inline constexpr auto find_key = method<addr(addr map, const char* key)>(0x6d2850);
inline constexpr auto is_valid_key = method<void(addr map, uint8_t* to, addr key)>(0x6d2b80);
inline constexpr auto value_of_key = method<addr(addr map, addr key)>(0x6d2780);
inline constexpr auto insert_key = method<void(addr map, const char* key, addr value)>(0x6d27a0);
inline constexpr auto remove_key = method<void(addr map, addr key)>(0x6d28d0);
// What the game knows a body by. The second word is never set: 0x6fbab0 copies it from its stack.
struct BodyProperty { uint32_t key, padding, value[2]; };
struct BodyProperties { Ptr<BodyProperty> items; int32_t count; };
inline void mark_property_padding(addr body) {
    const auto& all = guest::ref<BodyProperties>(body + 0x44);
    for (int32_t i = 0; i < all.count; ++i) port::garbage(&all.items.get()[i].padding, 4);
}
inline constexpr auto construct_capsule = method<addr(addr memory, const Vec* bottom, const Vec* top, float radius)>(0x6d7f40);
inline constexpr auto construct_sphere = method<addr(addr memory, float radius)>(0x6d6670);
inline constexpr auto remove_proxy_listener = method<void(addr proxy, addr*)>(0x710630);
inline constexpr auto sort_hits = method<void(RayHits*)>(0x6d8dc0);
inline constexpr auto construct_phantom = method<addr(addr memory, addr shape, const void* transform, uint32_t filter)>(0x6fa350); // hkSimpleShapePhantom
inline constexpr auto add_phantom_listener = method<void(addr phantom, void*)>(0x6f59b0);
inline constexpr auto add_phantom = method<void(addr world, addr phantom)>(0x6f6870);
inline constexpr auto remove_phantom = method<void(addr world, addr phantom)>(0x6f6450);
inline constexpr auto move_phantom = method<void(addr phantom, const void* transform)>(0x6fc490);
inline constexpr auto set_physics_rotation = method<void(void* transform, const Vec* rotation)>(0x70cb30);
inline constexpr auto physics_rotation_of = method<void(Vec* rotation, const void* transform)>(0x70c4d0);
inline constexpr auto physics_rotation_between = method<void(Vec* to, const Vec* from, const Vec* other, float part)>(0x70c5f0);
inline constexpr auto construct_body_info = method<void(void*)>(0x6fbc30);
inline constexpr auto construct_body = method<addr(addr memory, const void* info)>(0x6fae20);
inline constexpr auto set_body_property = method<void(addr body, uint32_t key, uint32_t low, uint32_t high)>(0x6fbab0);
inline constexpr auto take_body_property = method<void(addr body, void* to, uint32_t key)>(0x6fb9f0);
inline constexpr auto add_body = method<void(void* world, addr body, int active)>(0x6f6040);
inline constexpr auto remove_body = method<void(void* world, void* result, addr body)>(0x6f61e0);
inline constexpr auto set_body_transform = method<void(addr body, const void* transform)>(0x6fae00);
inline constexpr auto pull_body = plain<void(const void* place, const Vec* rotation, float per_second, addr body)>(0x716850);
inline constexpr auto wake_body = method<void(addr body)>(0x6f4ed0);
inline constexpr auto add_contact_listener = method<void(addr body, void*)>(0x6f5080);
inline constexpr auto add_proxy_listener = method<void(addr proxy, addr*)>(0x710680);
inline constexpr auto remove_phantom_listener = method<void(addr phantom, addr*)>(0x6f5920);
inline constexpr auto construct_state_manager = method<addr(addr)>(0x716e30);
inline constexpr auto construct_jump_state = method<addr(addr)>(0x716be0);
inline constexpr auto set_state_gain = method<void(addr, float)>(0x716c00);
inline constexpr auto set_character_state = method<void(addr manager, addr state, int which)>(0x716ec0);
inline constexpr auto construct_state_context = method<addr(addr, addr manager, int first)>(0x7165a0);
inline constexpr auto update_state = method<void(addr context, const void* input, Vec* velocity)>(0x716620);
inline constexpr auto velocity_of_proxy = method<const Vec*(addr proxy)>(0x70fbb0);
inline constexpr auto place_of_body = method<const Vec*(addr proxy)>(0x70fb80);
inline constexpr auto set_place_of_body = method<void(addr proxy, const Vec*)>(0x70fb90);
inline constexpr auto set_velocity_of_body = method<void(addr proxy, const Vec*)>(0x70fbc0);
// ---- fields of its objects: b a rigid body, p a phantom or a character proxy, w the world
struct PhysicsArray { Ptr<addr> items; int32_t count; uint32_t room; };
inline addr shape_place_of(addr b_or_p) { return b_or_p + 0x14; }         // "collidable": what lists of bodies hold
inline addr shape_of(addr b_or_p) { return guest::ref<addr>(shape_place_of(b_or_p)); }
inline bool is_body(addr shape_place) { return guest::ref<uint8_t>(shape_place + 0x18) == 1; } // else a phantom
inline addr owner_of(addr shape_place) { return shape_place + guest::ref<int32_t>(shape_place + 0x10); }
inline uint32_t& collision_filter(addr b_or_p) { return guest::ref<uint32_t>(b_or_p + 0x30); } // group << 16 | layer
inline bool is_in_world(addr b) { return guest::ref<addr>(b + 8) != 0; }
inline void* motion_of(addr b) { return guest::ptr(guest::ref<addr>(b + 0x50)); }
inline void set_body_velocity(addr b, const Vec* v) { port::virtual_call<void>(motion_of(b), 21, v); }
inline void apply_impulse(addr b, const Vec* v) { port::virtual_call<void>(motion_of(b), 23, v); }
inline const Vec& middle_of_body(addr b) { return guest::ref<Vec>(guest::to_guest(motion_of(b)) + 0x60); }
inline Matrix& transform_of_phantom(addr p) { return guest::ref<Matrix>(p + 0x70); }
inline Vec& shape_offset_of_proxy(addr p) { return guest::ref<Vec>(p + 0xc0); }
struct PlaneOfProxy { Vec place, normal; addr own; uint32_t own_part; addr touched; uint32_t part; }; // hkRootCdPoint, what the capsule touches; two BodyPlaces
inline const PlaneOfProxy* planes_of_proxy(addr p) { return guest::ref<Ptr<PlaneOfProxy>>(p + 0x74).get(); }
inline int32_t plane_count(addr p) { return guest::ref<int32_t>(p + 0x78); }
inline int32_t spare_planes(addr p) { return guest::ref<int32_t>(p + 0x64); }
inline void step_proxy(addr p, const void* step_info, const Vec* gravity) { port::virtual_call<void>(guest::ptr(p), 6, step_info, gravity); }
inline bool state_is_in_air(addr context) { return guest::ref<uint32_t>(context + 0xc) == 2; }
inline const Vec& gravity_of(addr w) { return guest::ref<Vec>(w + 0x20); }
inline const Vec& end_of_world(addr w) { return guest::ref<Vec>(w + 0x280); }
inline addr broad_phase_of(addr w) { return guest::ref<addr>(w + 0x64); }
inline void find_in_box(addr w, const void* box, void* pairs) { port::virtual_call<void>(guest::ptr(broad_phase_of(w)), 10, box, pairs); }
inline addr entity_of_proxy(addr p) { return guest::ref<addr>(p + 0xb0); } // the game's own class adds these two
inline PhysicsArray& ignored_by_proxy(addr p) { return guest::ref<PhysicsArray>(p + 0xd0); }
inline bool ragdoll_is_built(addr ragdoll) { return guest::ref<addr>(ragdoll + 0x1c) != 0; }
// ---- what its functions take and what it tells its listeners
struct BodyPlace {                                         // hkCollidable
    enum Kind : uint8_t { OfBody = 1, OfPhantom = 2 };
    addr shape;
    uint32_t part;
    Ptr<Matrix> transform;
    Ptr<BodyPlace> parent;
    int32_t owner_offset;
    uint32_t unknown_14;
    uint8_t kind, unknown_19[3];
    uint32_t filter;                                       // group << 16 | layer
    addr owner() const { return guest::to_guest(this) + owner_offset; }
    addr body() const { return kind == OfBody ? owner() : 0; }
};
static_assert(offsetof(BodyPlace, kind) == 0x18);
struct BodyInfo {                                          // hkRigidBodyCinfo
    uint32_t filter;
    addr shape;
    uint32_t unknown_08[2];
    Vec place;
    uint32_t unknown_20[12];
    Vec inertia[3], middle;
    float mass;
    uint32_t unknown_94, unknown_98, unknown_9c[5];
    uint8_t motion, unknown_b1[0xf];
};
static_assert(sizeof(BodyInfo) == 0xc0);
struct ProxyInfo {                                         // hkCharacterProxyCinfo
    Vec position;
    uint32_t unknown_10[4];
    float dynamic_friction, static_friction;
    uint32_t unknown_28[2];
    Vec up;
    float unknown_40, unknown_44;
    addr phantom;
    float keep_distance;
    uint32_t unknown_50, most_planes, unknown_58[10];
};
static_assert(offsetof(ProxyInfo, up) == 0x30 && offsetof(ProxyInfo, phantom) == 0x48 && offsetof(ProxyInfo, most_planes) == 0x54 && sizeof(ProxyInfo) == 0x80);
struct CharacterInput {                                    // hkCharacterInput
    float x, z;
    uint8_t jumps, unknown_09[7];
    Vec up, forward;
    uint8_t at_ladder, supported, unknown_32[14];
    Vec unknown_40, ground_velocity;
    uint32_t unknown_60[2];
    float dt, per_second;
    Vec position, velocity, gravity;
    addr user;
    uint32_t unknown_a4[3];
};
static_assert(offsetof(CharacterInput, dt) == 0x68 && offsetof(CharacterInput, user) == 0xa0);
inline constexpr auto set_phantom_transform = method<void(addr phantom, const Matrix*)>(0x6fc490);
inline constexpr addr kCharacterStateTable = 0x7aeaf8, kEnemyInAirTable = 0x7bb9bc, kEnemyOnGroundTable = 0x7bb9d8;
inline constexpr auto change_character_state = method<void(void* context, uint32_t state, const CharacterInput*, Vec* velocity)>(0x7165d0);
inline constexpr auto construct_in_air = method<void(void*)>(0x716c10);
inline constexpr auto construct_on_ground = method<void(void*)>(0x716f50);
inline float time_to_fall() { return guest::ref<float>(0x8cc508); }
struct StepInfo { float start, end, dt, per_second; };     // hkStepInfo
struct ProxyConstraint { float plane[4]; Vec velocity; float friction, unknown_24; uint32_t unknown_28, priority, unknown_30, unknown_34[3]; }; // hkSurfaceConstraintInfo
struct ProxyConstraints { uint32_t unknown_00[18]; Ptr<ProxyConstraint> list; int32_t count; }; // hkCharacterProxy asks with these
static_assert(sizeof(ProxyConstraint) == 0x40 && offsetof(ProxyConstraints, list) == 0x48);
struct ProxyTouchesBody { uint32_t unknown_00[4]; float normal[3]; uint32_t unknown_1c[3]; addr body; };
struct ProxyPushesBody { Vec place, normal; uint32_t unknown_20[2]; float speed, unknown_2c; addr body; };
static_assert(offsetof(ProxyTouchesBody, body) == 0x28 && offsetof(ProxyPushesBody, body) == 0x30);
struct PhantomTouches { uint32_t unknown_00; addr shape_place; uint32_t refused; };
struct BodyTouches { Ptr<BodyPlace> first; uint32_t place, unknown_08[2], speed, unknown_14, unknown_18; };
struct BodyLeaves { uint32_t unknown_00[2]; addr body; };
struct PlacePair { addr first, second; };                  // hkBroadPhaseHandlePair
inline constexpr auto place_of_handle = plain<BodyPlace*(addr handle)>(0x4578f0);
inline int kind_of_phantom(addr p) { return port::virtual_call<int>(guest::ptr(p), 4); }
enum : int { PhantomOfEntity = 4, ProxyPhantom = 5 };      // the two kinds of the game's own phantoms
inline void* entity_of_phantom(addr p) { return guest::ptr(guest::ref<addr>(p + 0x130)); }
inline uint8_t& body_is_fixed(addr b) { return guest::ref<uint8_t>(b + 0x91); }
inline int kind_of_motion(addr b) { return port::virtual_call<int>(motion_of(b), 2); }
inline constexpr int kKeyframed = 6;
inline const Vec& place_of_motion(addr b) { return guest::ref<Vec>(guest::to_guest(motion_of(b)) + 0x40); }
inline constexpr addr kGroupFilterType = 0x825190, kCollisionFilterType = 0x825170;
inline addr filter_of_world(addr w) { return guest::ref<addr>(w + 0x78); }
inline constexpr auto layers_collide = method<const uint8_t*(void* group_filter, uint8_t* to, uint32_t a, uint32_t b)>(0x6d6200);
struct CollisionInput { uint32_t unknown_00[13]; };
inline const CollisionInput& collision_input_of(addr w) { return guest::ref<Ptr<CollisionInput>>(w + 0x74).operator*(); }
struct TouchedPlaces { uint32_t unknown_00[2]; struct Item { uint32_t unknown_00[2]; addr place; uint32_t unknown_0c; }; Ptr<Item> items; int32_t count; uint32_t room; Item own[16]; };
inline constexpr auto construct_touched = method<void(TouchedPlaces*)>(0x4de950);
inline constexpr auto destruct_touched = method<void(TouchedPlaces*)>(0x4de980);
inline constexpr auto collect_touched = method<void(void* world, const void* shape_place, const CollisionInput*, TouchedPlaces*)>(0x6f9210);
// Collects what a capsule touches (xmenCharacterProxyCdPointCollector); on the stack.
struct PointCollector {
    addr table;
    float early_out;
    uint32_t unknown_08[2];
    Ptr<PlaneOfProxy> items;
    int32_t count;
    uint32_t room, unknown_1c;
    PlaneOfProxy own[8];
    addr proxy;                                            // 1a0
    uint32_t unknown_1a4[3];
};
static_assert(offsetof(PointCollector, own) == 0x20 && offsetof(PointCollector, proxy) == 0x1a0);
struct ClosestCollector { uint32_t unknown_00[12]; addr proxy; }; // xmenCharacterProxyClosestCdPointCollector: keeps only the nearest
struct FoundPoint { Vec place, normal; addr own, other; };        // hkCdPoint; the places may be inside of others
inline constexpr addr kCollectorTable = 0x7ab528;
inline constexpr auto add_point = method<void(PointCollector*, const FoundPoint*)>(0x6d4da0);
inline constexpr auto add_closest_point = method<void(ClosestCollector*, const FoundPoint*)>(0x6d5030);
// ---- the capsule that walks; what src/world/character_proxy.* needs of Havok's hkCharacterProxy
struct CastInput { Vec to; float most_overlap, start_distance; }; // hkLinearCastInput
struct ProxyMotion { uint32_t unknown_00[4]; Vec velocity; };     // hkSimplexSolverInput
inline constexpr auto construct_plain_proxy = method<void(void*, const ProxyInfo*)>(0x710e40);
inline constexpr auto destruct_plain_proxy = method<void(void*)>(0x710ef0);
inline constexpr auto slide = method<void(void* proxy, const StepInfo*, const Vec* gravity, PointCollector* start, PointCollector* way)>(0x711090);
inline constexpr auto cast_plain_proxy = method<void(void* proxy, const Vec* way, PointCollector*)>(0x712b10);
inline constexpr auto cast_shape = method<void(void* world, addr shape_place, const CastInput*, PointCollector*, PointCollector* start)>(0x6f6620);
inline constexpr auto remove_body_listener = method<void(addr body, addr*)>(0x6f4e10);
inline constexpr auto remove_overlap_listener = method<void(addr phantom, addr*)>(0x6f58d0);
inline constexpr addr kCharacterProxyTable = 0x7ab57c, kProxyBodyListenerTable = 0x7ab564, kProxyPhantomListenerTable = 0x7ab54c;
inline constexpr addr kProxyListenerTable = 0x7ab624, kProxyListenerInnerTable = 0x7ab608, kPlainProxyListenerTable = 0x7ab5a0;
inline constexpr addr kPlainProxyType = 0x822d7c, kCharacterProxyType = 0x822d9c;
inline const Vec& turn_of_motion(addr b) { return guest::ref<Vec>(guest::to_guest(motion_of(b)) + 0xe0); }
inline uint8_t& body_tells_touch(addr b) { return guest::ref<uint8_t>(b + 0x92); }
inline constexpr auto collect_support = method<void(addr proxy, PointCollector*)>(0x711ac0);
inline constexpr addr kPointCollectorTable = 0x7ab540;
// Objects that count their users and remember their size for the way back.
inline addr allocate_counted(uint32_t bytes, uint32_t kind) {
    const addr memory = allocate_physics_block(bytes, kind);
    guest::ref<uint16_t>(memory + 4) = uint16_t(bytes);
    return memory;
}
inline void add_user(addr o) { if (guest::ref<uint16_t>(o + 4)) ++guest::ref<uint16_t>(o + 6); }
inline const void* transform_of_body(addr b) { return guest::ptr(guest::ref<addr>(b + 0x50) + 0x10); }
inline constexpr auto construct_box = method<addr(addr memory, const Vec* half, float skin)>(0x6d7220);
inline float skin_of_boxes() { return guest::ref<float>(0x85b1ec); }
inline void remove_user(addr o) { if (guest::ref<uint16_t>(o + 4) && !--guest::ref<uint16_t>(o + 6)) port::virtual_call<void>(guest::ptr(o), 0, 1); }
inline const Vec& velocity_of_motion(addr b) { return guest::ref<Vec>(guest::to_guest(motion_of(b)) + 0xd0); }
inline float& most_turn_of_motion(addr b) { return guest::ref<float>(guest::to_guest(motion_of(b)) + 0xb8); } // radians in a second
inline float& unknown_cc_of_motion(addr b) { return guest::ref<float>(guest::to_guest(motion_of(b)) + 0xcc); }
inline constexpr auto mass_of_motion = method<x87(addr motion)>(0x6fbd70);
inline constexpr auto add_end_listener = method<void(addr body, void*)>(0x6f5010);
inline constexpr auto remove_contact_listener = method<void(addr body, void*)>(0x6f4e60);
// The place of a shape inside other shapes: the outermost one is that of the body.
inline addr outer_place(addr place) { while (const addr outer = guest::ref<addr>(place + 0xc)) place = outer; return place; }
inline constexpr auto construct_box_phantom = method<void*(void* memory, const Vec* low_and_high, uint32_t filter)>(0x6fb720); // hkAabbPhantom
inline constexpr auto destruct_box_phantom = method<void(void*)>(0x6fb7c0);
inline constexpr auto add_to_phantom = method<void(void*, addr shape_place)>(0x6fb620);
struct MassOfShape { float volume, mass; uint32_t unknown_08[2]; Vec middle, inertia[3]; }; // hkMassProperties
inline constexpr auto mass_of_sphere = plain<void(float radius, float mass, MassOfShape*)>(0x712b90);
inline constexpr auto set_place_of_free_body = method<void(addr body, const Vec*)>(0x6fadb0);
// Gives a body the speed that brings it to a place and a rotation; Havok's code, compiled into the game.
inline void drive_body(const Vec* rotation, addr body, const Vec* place, float per_second, float move, float turn, float most_speed, float most_turn) {
    port::OriginalAt<void(const Vec*, addr, const Vec*, float, float, float, float, float), port::At::None, port::At::Ecx, port::At::Edi>{0x4f50f0}(rotation, body, place, per_second, move, turn, most_speed, most_turn);
}
} // namespace original
} // namespace xmn::world
