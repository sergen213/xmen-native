#pragma once
// What Havok's questions to the world hand to the game: all the points near a shape, all the hits of a ray, nearest first.
#include "havok/objects.h"

namespace xmn::havok {
struct FoundPoint { float place[4], normal[4]; addr first, second; }; // a point between two collision bodies; normal[3]: the distance
struct ContactPoint {                                      // hkRootCdPoint: the bodies as a whole, and the part of each
    float place[4], normal[4];
    addr first_whole;
    uint32_t first_part;
    addr second_whole;
    uint32_t second_part;
};
struct RayHit {                                            // hkWorldRayCastOutput
    float normal[4];
    uint32_t part;
    float fraction;                                        // how far along the ray
    uint32_t unused_18[2];
    addr body;
    uint32_t unused_24[3];
};
static_assert(sizeof(ContactPoint) == 0x30 && sizeof(RayHit) == 0x30 && offsetof(RayHit, fraction) == 0x14);
struct AllPoints { addr table; float until; uint32_t unused_08[2]; Array found; };

void add_point(AllPoints*, const FoundPoint*);             // hkAllCdPointCollector
void sort_points(AllPoints*);                              // by distance
void sort_ray_hits(AllPoints*);                            // the list of hkAllRayHitCollector, by fraction
addr destroy_group_filter(addr filter, uint32_t release);  // the destructor of hkGroupFilter
} // namespace xmn::havok
