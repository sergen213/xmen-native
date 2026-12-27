#pragma once
// The capsule that walks for a character: the game's own class on top of Havok's hkCharacterProxy.
//
// What it asks of the physics (all in physics_original.h): "slide" (0x711090) moves it and collects what it touches, "cast" (0x712b10) and
// "collect_support" (0x711ac0) only look. Everything they find passes through the two collectors here, which leave out what the capsule ignores.
#include "world/original.h"
#include "zge/entity.h"

namespace xmn::world {
using SceneEntity = zge::Entity;
struct CharacterProxy {
    addr table;
    uint16_t bytes, users;                                 // as in every counted object of Havok
    addr body_listener, phantom_listener;                  // what the bodies and phantoms that it touches tell it
    uint32_t unknown_10[8];
    addr phantom;
    uint32_t unknown_34[9];
    float keep_distance;
    uint32_t unknown_5c[6];
    Ptr<original::PlaneOfProxy> planes;                    // what it touches
    int32_t plane_count;
    uint32_t plane_room, unknown_80[3];
    original::PhysicsArray bodies, phantoms;               // the owners of what it touches
    uint32_t unknown_a4[3];
    Ptr<SceneEntity> entity;                                    // from here on the game's own
    uint32_t unknown_b4[3];
    Vec shape_offset;
    original::PhysicsArray ignored;                        // places of bodies
    addr own_ignored[8];
    uint32_t is_casting;

    static CharacterProxy* construct(CharacterProxy*, const original::ProxyInfo*, SceneEntity*);
    static void destruct(CharacterProxy*);
    static CharacterProxy* destroy(CharacterProxy*, uint32_t with_memory);
    static void step(CharacterProxy*, const original::StepInfo*, const Vec* gravity);
    static void cast(CharacterProxy*, const Vec* way, original::PointCollector*);
    static uint32_t casts(CharacterProxy*);
    static uint32_t takes(CharacterProxy*, const original::FoundPoint*); // 0: it ignores what was found
    static void ignore(CharacterProxy*, original::BodyPlace*);
    static void forget(CharacterProxy*, original::BodyPlace*);             // no longer touches it
    // The shape that carries it best; 0 if none has a slope of at least "least" (as a cosine).
    static void find_ground(CharacterProxy*, addr* shape, uint32_t* part, const Vec* up, float least);
    static int ground_lies_below(CharacterProxy*, float distance);
};
static_assert(sizeof(CharacterProxy) == 0x100 && offsetof(CharacterProxy, phantom) == 0x30 && offsetof(CharacterProxy, keep_distance) == 0x58);
static_assert(offsetof(CharacterProxy, planes) == 0x74 && offsetof(CharacterProxy, bodies) == 0x8c && offsetof(CharacterProxy, phantoms) == 0x98);
static_assert(offsetof(CharacterProxy, entity) == 0xb0 && offsetof(CharacterProxy, ignored) == 0xd0 && offsetof(CharacterProxy, is_casting) == 0xfc);

void begin_collector(original::PointCollector*, addr proxy);
void end_collector(original::PointCollector*);             // gives back the memory of its list
void destruct_collector(original::PointCollector*);
void collect_point(original::PointCollector*, const original::FoundPoint*);
void collect_closest_point(original::ClosestCollector*, const original::FoundPoint*);

// Hears of every capsule. Who is touched by a body or a capsule learns it, but by the same body only once in a second.
struct ProxyListener {
    static constexpr uint32_t kPairs = 20;
    struct Pair { Ptr<SceneEntity> toucher, touched; float time; };
    SceneEntity entity;
    addr listener;
    Pair pairs[kPairs];
    uint32_t pair_count;

    struct Planes { Ptr<original::PlaneOfProxy> items; int32_t count; };
    static ProxyListener* construct(ProxyListener*);
    static ProxyListener* destroy(ProxyListener*, uint32_t with_memory);
    static uint32_t message(ProxyListener*, uint32_t what, void* data);
    static void update(ProxyListener*, float dt);
    static void join(ProxyListener*, CharacterProxy*);     // the listener may be 0
    static void leave(ProxyListener*, CharacterProxy*);
    // Havok's calls; they come with the address of the member "listener".
    static void hear_of_planes(addr self, const Planes*, const original::ProxyMotion*);
    static void hear_of_push(addr self, void* proxy, const original::ProxyPushesBody*, void* result);
};
static_assert(sizeof(ProxyListener) == 0x120 && offsetof(ProxyListener, pairs) == 0x2c && offsetof(ProxyListener, pair_count) == 0x11c);
void leave_registry(SceneEntity*);                              // of the level
} // namespace xmn::world
