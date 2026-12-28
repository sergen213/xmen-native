#pragma once
// Everything that the heroes take from the physics (Havok 3): the layouts of its objects, its functions, and the original functions of the
// game that read such objects. This is the list of what src/physics has to give them; nothing else in this module knows an address or a field
// of Havok, except as the types below.
//
// Who uses what:
//   a capsule that walks (character proxy)   hero_body.cpp, hero.cpp, iceman_flight.cpp, hero_targets.cpp (share_bodies)
//   the phantom around a hero                hero_life.cpp makes it, hero_body.cpp puts it into the world
//   spheres cast from step to step           wolverine_fight.cpp, nightcrawler_fight.cpp, iceman_aim.cpp (plough)
//   rays                                     attack_targets.cpp, hero_targets.cpp (is_visible), iceman_aim.cpp (find_walls, in a box phantom)
//   spheres along a beam                     ice_beam.cpp
//   everything in a box                      hero_targets.cpp (aim_throw)
#include "heroes/objects.h"
#include "movement/proxy.h"
#include "zge/physics_world.h"

namespace xmn::heroes {
struct Hero;
struct Support;

// ---- objects ----------------------------------------------------------------------------------------------------------------------
struct PhysicsObject {                             // counted
    uint32_t table;
    uint16_t size, references;                     // size 0: not counted
    void release();
};
template <class T> struct PhysicsArray {
    Ptr<T> data;
    int32_t count;
    uint32_t room;                                 // the highest bit: the memory belongs to somebody else
    static constexpr uint32_t kBorrowed = 0x80000000;
    uint32_t most() const { return room & 0x3fffffff; }
};
struct Collidable {
    port::addr shape;
    uint8_t unknown_04[4];
    port::addr motion;                             // 08: its transform begins with the axes, the place is at +30
    Ptr<Collidable> parent;                        // 0c: of a part of a shape
    int32_t owner_offset;                          // from here to the body or phantom; 0: none
    uint8_t unknown_14[4];
    uint8_t kind, unknown_19[3];
    uint32_t filter;                               // 1c: lower half: layer
    enum Kind : uint8_t { Body = 1, Phantom = 2 };
    port::addr owner() const { return owner_offset ? guest::to_guest(this) + owner_offset : 0; }
};
struct ContactPoint {
    Vector place, normal;                          // the distance is in normal.w
    uint8_t unknown_20[8];
    Ptr<Collidable> other;                         // 28
    uint32_t part;                                 // 2c: of its shape
};
static_assert(sizeof(ContactPoint) == 0x30);

// What the capsule may not go through while it moves.
struct Constraint {
    Vector plane, velocity;
    float friction, friction_at_rest, extra_up, extra_down;
    uint32_t priority;
    uint8_t unused[0xc];
};
static_assert(sizeof(Constraint) == 0x40);
struct ConstraintInput {
    uint8_t unknown_00[0x48];
    Ptr<Constraint> constraints;
    int32_t count;                                 // 4c
};
struct PushInput {
    Vector place, normal;
    float impulse;                                 // 20
    uint8_t unknown_24[0xc];
    Ptr<uint8_t> body;                             // 30: may be missing
};
struct PushOutput { Vector impulse, place; };

struct CapsuleSettings {
    Vector place, velocity;
    float friction, friction_at_rest;
    uint8_t unknown_28[8];
    Vector up;                                     // 30
    uint8_t unknown_40[8];
    port::addr phantom;                            // 48
    float keep_distance, radius;
    uint32_t most_planes;                          // 54
    uint8_t unknown_58[0x18];
};
struct Capsule {
    uint8_t unknown_00[0x10];
    Vector velocity;                               // 10
    uint8_t unknown_20[0x10];
    Ptr<uint8_t> phantom;
    uint8_t unknown_34[0x30];
    int32_t planes;                                // 64
    uint8_t unknown_68[0xc];
    PhysicsArray<ContactPoint> contacts;           // 74: what it touches now
    uint8_t unknown_80[0x40];
    Vector offset;                                 // c0: of its middle from the place of the hero
    PhysicsArray<port::addr> ignored;              // d0: bodies
    uint8_t unknown_dc[0x20];
    uint32_t is_casting;
};
static_assert(offsetof(CapsuleSettings, phantom) == 0x48 && offsetof(CapsuleSettings, most_planes) == 0x54 && offsetof(Capsule, planes) == 0x64 && offsetof(Capsule, offset) == 0xc0 && offsetof(Capsule, is_casting) == 0xfc);

struct Overlap { uint32_t unknown_00; Ptr<Collidable> other; uint32_t ignored; };
struct LedgeQuery { uint32_t unknown_00; Ptr<Collidable> other; uint32_t found; };
struct Physics { uint8_t unknown_00[0xc]; float now; }; // the world

// ---- queries ----------------------------------------------------------------------------------------------------------------------
struct Ray {
    Vector from, to;
    uint8_t filters[4];
    uint32_t filter;
    uint8_t unknown_28[8];
};
struct RayHit {
    Vector normal;
    uint32_t part;
    float distance;                                // part of the ray
};
struct NearestHit {                                // the nearest thing on a ray
    uint32_t table;                                // decides what counts
    float least;                                   // farther things are not reported any more
    uint8_t unknown_08[8];
    RayHit hit;                                    // 10
    uint8_t unknown_28[8];
    uint32_t what;                                 // 30: 0: nothing
    uint8_t unused[0xc];
    static constexpr uint32_t kWall = 0x7c3e58, kIce = 0x7cc464; // for Nightcrawler: walls; for Iceman: where ice can be
    void begin(uint32_t kind) {
        table = kind;
        least = hit.distance = 1;
        what = 0;
    }
};
static_assert(offsetof(NearestHit, what) == 0x30);
struct RayHits {                                   // everything on a ray
    uint32_t table;
    uint8_t unknown_04[0xc];
    struct Hit { RayHit hit; uint8_t unknown_18[8]; Ptr<Collidable> what; uint8_t unknown_24[0xc]; };
    PhysicsArray<Hit> found;                       // 10
    uint8_t unknown_1c[0x184];
    void end();
};
static_assert(sizeof(RayHits::Hit) == 0x30 && offsetof(RayHits::Hit, what) == 0x20);
struct Way { Vector to; float most_overlap, start_distance, unused[2]; }; // of a shape that is cast; what is nearer than start_distance is touched at the start
struct Contacts {                                  // what is on the way of a shape
    uint32_t table;
    float nearest;
    uint8_t unknown_08[8];
    PhysicsArray<ContactPoint> found;              // 10
    uint8_t unknown_1c[4];
    ContactPoint room[8];                          // 20
    void begin();
    void end();
};
static_assert(offsetof(Contacts, found) == 0x10 && offsetof(Contacts, room) == 0x20);
struct Pair { port::addr unknown_00, collidable; };
struct FirstContact {                              // the first thing on the way of a shape
    uint32_t table;
    float set_only_04;
    uint8_t found, unknown_09[0x23];
    float part, limit;                             // 2c
    uint8_t unused[0xc];
    static constexpr uint32_t kTable = 0x7c3d64, kEnded = 0x7ab528;
    FirstContact* begin(uint32_t limit_);
};
static_assert(offsetof(FirstContact, part) == 0x2c);
struct Caster : RayHits {                          // casts rays within a box that it has looked at before
    Ptr<uint8_t> phantom;                          // 1a0
    uint32_t done, unknown_1a8[2];
    Vector from, to;                               // 1b0: of the last ray
    float margin;
    void prepare(const Vector* from, const Vector* to);
    void cast(const Ray*);
};
static_assert(offsetof(Caster, phantom) == 0x1a0 && offsetof(Caster, margin) == 0x1d0);

namespace original {
template <class S> consteval port::Original<S> plain(port::addr at) { return {"xmen", at, port::Convention::Cdecl}; }
template <class S> consteval port::Original<S> cleaning(port::addr at) { return {"xmen", at, port::Convention::Stdcall}; }
template <class S> consteval port::Original<S> method(port::addr at) { return {"xmen", at, port::Convention::Thiscall}; }
using port::addr;
// ---- memory -----------------------------------------------------------------------------------------------------------------------
inline void* physics_memory() { return guest::ref<Ptr<void*>>(0x9b1660).get(); }
inline void* allocate_physics(uint32_t bytes, uint32_t kind) { return port::virtual_call<void*>(physics_memory(), 4, bytes, kind); }
inline void free_physics(addr p, uint32_t bytes, uint32_t kind) { port::virtual_call<void>(physics_memory(), 5, p, bytes, kind); }
constexpr uint32_t kOfArrays = 0x14;
template <class T> void free_array(const PhysicsArray<T>& a, uint32_t bytes = sizeof(T)) {
    if (!(a.room & PhysicsArray<T>::kBorrowed)) free_physics(guest::to_guest(a.data.get()), a.most() * bytes, kOfArrays);
}
template <class T> void clear_array(PhysicsArray<T>* a) { // as its own functions leave it
    free_array(*a);
    a->data = {};
    a->count = 0;
    a->room = (a->room & 0xc0000000) | PhysicsArray<T>::kBorrowed;
}

// ---- functions of Havok -----------------------------------------------------------------------------------------------------------
using zge::grow_array, zge::reserve_array;
inline movement::Proxy* proxy_of(void* capsule) { return static_cast<movement::Proxy*>(capsule); }
inline void set_body_place(void* capsule, const Vector* v) { proxy_of(capsule)->set_place(v); }
inline constexpr auto set_phantom_place = method<void(uint8_t*, const Vector*, uint32_t)>(0x6fc4f0);
inline constexpr auto make_capsule_shape = method<PhysicsObject*(PhysicsObject*, const Vector*, const Vector*, float)>(0x6d7f40);
inline constexpr auto make_sphere = method<PhysicsObject*(PhysicsObject*, float)>(0x6d6670);
inline constexpr auto make_shape_phantom = method<PhysicsObject*(PhysicsObject*, PhysicsObject*, const Matrix*, uint32_t)>(0x6fa350);
inline constexpr auto make_box_phantom = method<PhysicsObject*(PhysicsObject*, const zge::Box*, uint32_t)>(0x6fb720);
inline constexpr auto add_to_phantom = method<void(uint8_t*, Collidable*)>(0x6fb620);
inline constexpr auto cast_ray = method<void(void*, const void*, void*)>(0x6f5f20);
inline constexpr auto meet_in_shape_phantom = method<void(PhysicsObject*, Collidable*)>(0x6fa250);
inline constexpr auto destroy_shape_phantom = method<void(PhysicsObject*)>(0x6fa390);
inline constexpr auto add_contact = method<void(void*, const void*)>(0x6d4da0);
inline constexpr auto sort_contacts = method<void(void*)>(0x6d5000);
inline constexpr auto sort_ray_hits = method<void(void*)>(0x6d8dc0);
inline constexpr auto mass_of_motion = method<zge::x87(uint8_t*)>(0x6fbd70);
inline constexpr auto listen_to_overlaps = method<void(uint8_t*, addr)>(0x6f59b0);
inline constexpr auto add_phantom = method<void(void*, uint8_t*)>(0x6f6870);
inline constexpr auto remove_phantom = method<void(void*, uint8_t*)>(0x6f6450);
inline const Vector* place_of_capsule(Capsule* c) { return proxy_of(c)->place(); }
inline constexpr auto cast_shape = method<void(void*, addr, const void*, void*, uint32_t)>(0x6f6620);
inline constexpr auto find_contacts = method<void(void*, addr, uint32_t, void*)>(0x6f9060);
inline void read_capsule_settings(void* capsule, CapsuleSettings* to) { proxy_of(capsule)->get(reinterpret_cast<movement::ProxyInfo*>(to)); }
inline void set_capsule_settings(void* capsule, const CapsuleSettings* s) { proxy_of(capsule)->set(reinterpret_cast<const movement::ProxyInfo*>(s)); }
inline void listen_to_capsule(Capsule* c, addr listener) { proxy_of(c)->add_listener(guest::ptr<movement::Proxy::Listener>(listener)); }
inline void ignore_capsule(Capsule* c, addr listener) { proxy_of(c)->remove_listener(guest::ptr<movement::Proxy::Listener>(listener)); }
inline constexpr auto set_box_of_phantom = method<void(uint8_t*, const zge::Box*)>(0x6fb380);
inline constexpr auto cast_ray_in_phantom = method<void(uint8_t*, const void*, void*)>(0x6fb480);

// ---- its fields and virtual functions ----------------------------------------------------------------------------------------------
inline addr collidable_in(const void* body_or_phantom) { return guest::to_guest(body_or_phantom) + 0x14; }
inline bool is_in_world(const PhysicsObject* o) { return guest::ref<addr>(guest::to_guest(o) + 8) != 0; }
inline Ptr<uint8_t> motion_of(addr body) { return guest::ref<Ptr<uint8_t>>(body + 0x50); }
inline uint32_t kind_of_motion(addr body) { return port::virtual_call<uint32_t>(motion_of(body).get(), 2); }
constexpr uint32_t kFixedMotion = 6;
inline uint8_t fixed_flag_of(addr body) { return guest::ref<uint8_t>(body + 0x91); }
inline uint8_t tells_touch(addr body) { return guest::ref<uint8_t>(body + 0x92); }
inline const Vector& place_of(addr collidable) { return guest::ref<Vector>(guest::ref<addr>(collidable + 8) + 0x30); }
inline uint32_t collision_rules(const void* world) { return guest::ref<uint32_t>(guest::to_guest(world) + 0x74); }
inline void find_in_box(const void* world, const zge::Box* box, PhysicsArray<Pair>* pairs) {
    port::virtual_call<void>(guest::ref<Ptr<void*>>(guest::to_guest(world) + 0x64).get(), 10, box, pairs);
}
inline addr body_of_entity(void* entity) { return port::Original<addr(void*)>{"xmen", 0x412920, port::Convention::Thiscall}(entity); }
inline const Vector& velocity_of_body(addr body) { return guest::ref<Vector>(guest::to_guest(motion_of(body).get()) + 0xd0); }
inline const Vector& place_of_phantom(const void* phantom) { return guest::ref<Vector>(guest::to_guest(phantom) + 0xa0); }
inline void cast_phantom(void* phantom, const Vector* from, const Way* to, FirstContact* found) { port::virtual_call<void>(phantom, 12, from, to, found, 0u); }
// The box around a body where it stands now.
inline void read_box(addr collidable, addr body, zge::Box* to) { port::virtual_call<void>(guest::ref<Ptr<uint8_t>>(collidable).get(), 3, guest::to_guest(motion_of(body).get()) + 0x10, 0u, to); }
inline const Vector* velocity_of_capsule(Capsule* c) { return proxy_of(c)->get_speed(); }
// Tables of the collectors, and of the box phantom that collects the walls around Iceman.
constexpr addr kContactsTable = 0x7ab534, kRayHitsTable = 0x7bba50, kIcemanPhantomTable = 0x7cc430;

inline constexpr auto wake_body = method<void(addr body)>(0x6f4ed0);
inline constexpr auto set_motion = method<void(addr body, uint32_t kind, uint32_t, uint32_t)>(0x6faa70);
inline constexpr auto refresh_filter = method<void(void* world, addr body, uint32_t, uint32_t)>(0x6f7ae0);

// ---- functions of the game around it -----------------------------------------------------------------------------------------------
inline constexpr auto entity_of = plain<addr(Collidable*)>(0x4e0630);
inline constexpr auto collidable_of = plain<addr(addr)>(0x4578f0);
inline constexpr auto read_material = plain<uint32_t(uint32_t, uint32_t, uint32_t*)>(0x4dc070);
inline constexpr auto make_hero_phantom = method<PhysicsObject*(PhysicsObject*, Hero*, PhysicsObject*, const Matrix*, uint32_t)>(0x46be40);
inline constexpr auto make_ray_hits = method<void(void*)>(0x52c180);
inline constexpr auto ignore_body = method<void(void*, addr)>(0x4cd1d0);
inline constexpr auto make_capsule_settings = method<void(CapsuleSettings*)>(0x4fcb00);
inline constexpr auto make_capsule = method<Capsule*(void*, const CapsuleSettings*, Hero*)>(0x4cd0a0);
inline constexpr auto look_below = method<void(Capsule*, const Vector*, Support*)>(0x4ccc30);
inline constexpr auto velocity_at = method<void(uint8_t*, const ContactPoint*, Vector*)>(0x4cd6d0);
inline constexpr auto side_of_contact = plain<uint32_t(const ContactPoint*)>(0x4cc700);
inline Physics* physics() { return static_cast<Physics*>(zge::physics_world()); } // 0 without a level
// What stands behind the things the physics names, as addresses; 0: nothing.
inline port::addr object_behind(Collidable* c) { return guest::to_guest(zge::object_behind(c)); }
inline port::addr object_behind(port::addr body) { return guest::to_guest(zge::object_behind_body(guest::ptr<zge::RigidBody>(body))); }
inline port::addr body_behind(Collidable* c) { return guest::to_guest(zge::body_of_collidable(c)); }
} // namespace original

inline void RayHits::end() {
    table = original::kRayHitsTable;
    original::free_array(found);
}
inline void Contacts::begin() {
    table = original::kContactsTable;
    nearest = 3.40282347e+38f;
    found = {{guest::to_guest(&room[0])}, 0, PhysicsArray<ContactPoint>::kBorrowed | uint32_t(std::size(room))};
}
inline void Contacts::end() { original::free_array(found); }
} // namespace xmn::heroes
