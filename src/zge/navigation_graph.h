#pragma once
// Where characters can go in a level. The navigation graph (chunk SDNP, "znavpt") is a set of points with links between them; the
// navigation maps (chunk SDNM, "znavmap") are grids of squares that can be walked on. The searches in both are in world/navigation.h.
#include "zge/containers.h"
#include "zge/geometry.h"
#include "zge/math.h"

namespace xmn::zge {
struct ChunkReader;
struct Pool;
// A point of the graph: a standing cylinder. It reaches from position.y - height to position.y.
struct NavPoint {
    float position[3];
    Quaternion orientation;                              // of the axes in which world::closest_point squeezes a place into the point
    uint32_t name, value_bytes;                          // name: a hash; value_bytes: of values
    float radius, height;
    uint8_t kind, unknown_2d;                            // kind: of version 2 always 1; links are only walked between points of one kind
    uint16_t first_link, first_second_link;              // in nav_links() and nav_second_links()
    uint8_t link_count, second_link_count;
    Ptr<Buffer> values;                                  // 0: the point has none
    uint32_t search_stamp;                               // of the last search for a link (world::find_nav_node) that has done this point
};
static_assert(sizeof(NavPoint) == 0x3c && offsetof(NavPoint, name) == 0x1c && offsetof(NavPoint, radius) == 0x24);
struct NearestPoint {                                    // what the two questions below are asked with
    Ptr<const Vector> from;
    Ptr<NavPoint> point;
    float distance;                                      // to its edge; 0 inside
    uint8_t kind;
};
static_assert(sizeof(NearestPoint) == 0x10);

struct NavMap {
    Vector low, high;                                    // the box that the grid covers
    float cell;                                          // the side of a square
    uint32_t bytes;                                      // of walkable
    Ptr<uint32_t> walkable;                              // a bit for each square, the squares along z first
    uint32_t unused_2c;
};
static_assert(sizeof(NavMap) == 0x30);

// A queue of the engine (0x466500), as a binary heap: entry 0 stays empty.
struct QueueEntry { uint32_t key; addr item; };
struct SearchQueue {
    uint32_t capacity, used, largest_first;
    Ptr<QueueEntry> entries;
};
static_assert(sizeof(SearchQueue) == 0x10);

int start_navigation();                                  // the queue of the waiting searches and the readers of the chunks. Always 1
int end_navigation();                                    // always 1
void end_navigation_of_level();                          // the graph, what the searches need and the maps

int load_navigation_graph(ChunkReader*);                 // always 1
int load_nav_maps(ChunkReader*);                         // always 1
int free_nav_point(NavPoint*, Pool*);                    // always 1
int free_nav_map(NavMap*, Pool*);                        // always 1
void free_nav_maps();
int nearer_point(NavPoint*, NearestPoint*);              // asked for one point after another; always 1
int nearer_point_of_kind(NavPoint*, NearestPoint*);      // the same, of the wanted kind only

PointerArray* nav_points();                              // of NavPoint; 0 without a graph
NavPoint* nav_point(uint32_t index);                     // 0 behind the last one
const uint16_t* nav_links();                             // numbers of points; NavPoint::first_link counts in these
const uint16_t* nav_second_links();                      // a second set, which the search for a way does not follow
PointerArray* nav_maps();                                // of NavMap; 0 without any
} // namespace xmn::zge
