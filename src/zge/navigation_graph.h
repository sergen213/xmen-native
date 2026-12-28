#pragma once
// The navigation graph of a level (chunk SDNP, "znavpt"): points with their links, and what the search for a way works with.
#include "zge/containers.h"
#include "zge/geometry.h"
#include "zge/math.h"

namespace xmn::zge {
struct ChunkReader;
struct NavPoint {
    float position[3];
    float unknown_0c[4];
    uint32_t unknown_1c, value_bytes;                    // value_bytes: of values
    float radius, unknown_28;
    uint8_t kind, unknown_2d;                            // kind: of version 2 always 1
    uint16_t unknown_2e, unknown_30;
    uint8_t unknown_32, unknown_33;
    Ptr<Buffer> values;                                  // 0: the point has none
    uint32_t unknown_38;
};
static_assert(sizeof(NavPoint) == 0x3c);
struct NearestPoint {                                    // what the two questions below are asked with
    Ptr<const Vector> from;
    Ptr<NavPoint> point;
    float distance;                                      // to its edge; 0 inside
    uint8_t kind;
};
static_assert(sizeof(NearestPoint) == 0x10);

int load_navigation_graph(ChunkReader*);                 // always 1
int nearer_point(NavPoint*, NearestPoint*);              // asked for one point after another; always 1
int nearer_point_of_kind(NavPoint*, NearestPoint*);      // the same, of the wanted kind only
} // namespace xmn::zge
