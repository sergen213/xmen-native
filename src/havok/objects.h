#pragma once
// Where Havok 3 keeps things, as far as Jolt needs it. All names with "collidable" are the part of a body or phantom at +0x14.
#include "physics/physics.h"
#include "runtime/guest.h"

namespace xmn::havok {
using guest::addr, guest::ref;
constexpr addr kWorld = 0x4aaf3a0, kFilter = 0x4aaf3a4;    // the world and its group filter, set by 0x41d5a0
struct List { addr items; int32_t count; };                // hkArray

inline physics::Vec3 vec(addr a) { return {ref<float>(a), ref<float>(a + 4), ref<float>(a + 8)}; }
inline addr collidable_of(addr thing) { return thing + 0x14; }
inline addr shape_of(addr collidable) { return ref<addr>(collidable); }
inline addr transform_of(addr collidable) { return ref<addr>(collidable + 8); } // 3 columns and the place, 16 bytes each
inline uint32_t filter_of(addr collidable) { return ref<uint32_t>(collidable + 0x1c); }
inline physics::Filter filter(uint32_t f) { return {uint8_t(f & 31), uint16_t(f >> 16), uint8_t(f >> 5 & 31), uint8_t(f >> 10 & 31)}; }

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
