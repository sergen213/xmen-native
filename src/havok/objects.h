#pragma once
// Where Havok 3 keeps things, as far as Jolt needs it. All names with "collidable" are the part of a body or phantom at +0x14.
#include "physics/physics.h"
#include "runtime/guest.h"

namespace xmn::havok {
using guest::addr, guest::ref;
constexpr addr kWorld = 0x4aaf3a0, kFilter = 0x4aaf3a4;    // the world and its group filter, set by 0x41d5a0
struct List { addr items; int32_t count; };                // hkArray

inline float contact_distance_of(addr world) { return ref<float>(ref<addr>(world + 0x74) + 8); } // hkCollisionInput: closer things are in contact
inline physics::Vec3 vec(addr a) { return {ref<float>(a), ref<float>(a + 4), ref<float>(a + 8)}; }
inline addr collidable_of(addr thing) { return thing + 0x14; }
inline addr shape_of(addr collidable) { return ref<addr>(collidable); }
inline addr transform_of(addr collidable) { return ref<addr>(collidable + 8); } // 3 columns and the place, 16 bytes each
inline uint32_t filter_of(addr collidable) { return ref<uint32_t>(collidable + 0x1c); }
inline physics::Filter filter(uint32_t f) { return {uint8_t(f & 31), uint16_t(f >> 16), uint8_t(f >> 5 & 31), uint8_t(f >> 10 & 31)}; }

// A body (0x7f2e60): its motion, and what the motion keeps. Lengths of 16 bytes for vectors.
inline bool is_body(addr thing) { return ref<uint8_t>(collidable_of(thing) + 0x18) == 1; }
inline addr motion_of(addr body) { return ref<addr>(body + 0x50); }
inline bool is_free(addr body) {                           // sphere, box, and the two that calm themselves down
    const addr table = ref<addr>(motion_of(body));
    return table == 0x7f2d64 || table == 0x7f2de4 || table == 0x7f3634 || table == 0x7f36b4;
}
inline bool is_led(addr body) { return ref<addr>(motion_of(body)) == 0x7f357c; }  // moved by the game
inline addr ragdoll_of(addr body) {                        // 0: not a part of one. Property 1 leads to the object of the game that owns the body
    const List all = ref<List>(body + 0x44);
    for (int32_t i = 0; i < all.count; ++i)
        if (const addr p = all.items + 16 * uint32_t(i); ref<uint32_t>(p) == 1) return ref<addr>(p + 8) && ref<addr>(ref<addr>(p + 8)) == 0x7fb118 ? ref<addr>(p + 8) : 0;
    return 0;
}
inline List joints_of(addr ragdoll) {                      // hkaRagdollInstance at +1c, its hkConstraintInstance at +14
    const addr parts = ref<addr>(ragdoll + 0x1c);
    return parts ? ref<List>(parts + 0x14) : List{};
}
// The limits of a joint (0x6cdec0, 0x6fca20), the first end belonging to the body at +10 of the joint, the second to the one at +14.
constexpr addr kRagdollJoint = 0x7f090c, kLimitedHinge = 0x7f2ff0;
inline physics::Vec3 speed_of(addr body) { return vec(motion_of(body) + 0xd0); }
inline physics::Vec3 spin_of(addr body) { return vec(motion_of(body) + 0xe0); }

// A phantom with a shape keeps a list of the things near it. Moving it asks only those, the last first, and does not look at the filters again,
// which may have changed since. Classes of the game leave some out: the ice beam takes only what can be hurt (0x59ea30).
// `stride`: 4 (hkSimpleShapePhantom), or 8 (hkCachingShapePhantom), where an agent stands before each. Returns the place in the list or -1.
inline int32_t place_in_list(addr phantom, addr collidable, uint32_t stride) {
    const List near = ref<List>(phantom + 0x120);
    for (int32_t i = near.count; i-- > 0;)
        if (ref<addr>(near.items + stride * uint32_t(i) + stride - 4) == collidable) return i;
    return -1;
}
// Every body and phantom of the world: the fixed island, the active and the sleeping ones, then the phantoms.
template <class F> void each_thing(addr world, F&& f) {
    const auto island = [&](addr i) {
        const List bodies = ref<List>(i + 0x34);
        for (int32_t n = 0; n < bodies.count; ++n) f(ref<addr>(bodies.items + 4 * uint32_t(n)));
    };
    if (const addr fixed = ref<addr>(world + 0x30)) island(fixed);
    for (const uint32_t at : {0x38u, 0x44u}) {
        const List islands = ref<List>(world + at);
        for (int32_t n = 0; n < islands.count; ++n) island(ref<addr>(islands.items + 4 * uint32_t(n)));
    }
    const List phantoms = ref<List>(world + 0xb0);
    for (int32_t n = 0; n < phantoms.count; ++n) f(ref<addr>(phantoms.items + 4 * uint32_t(n)));
}
} // namespace xmn::havok
