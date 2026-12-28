#pragma once
// How characters find their way: questions about the points of the navigation graph, about the squares of the navigation maps, and the
// search for a way through the graph (A*, done in slices of a frame). The data are in zge/navigation_graph.h.
#include "world/base.h"
#include "zge/callback.h"
#include "zge/navigation_graph.h"

namespace xmn::world {
// A search for a way, and its result. The nodes are NavPoints.
struct Way {
    addr from, to;
    addr nodes;                                            // room for the addresses of the way: from `from` (not stored) to `to`
    uint32_t room;
    zge::Callback<int(addr from, addr to)> cost, estimate; // of the step to a neighbour, and of the rest to the goal
    int32_t count;                                         // nodes of the way; -1: there is none, -2: not finished
};
static_assert(sizeof(Way) == 0x1c);
// What a search for the link that holds a place works with (find_nav_node).
struct LinkSearch {
    float place[3];
    uint32_t unused_0c, unused_10;                         // set to 0
    int32_t found, most_steps;                             // most_steps: links away from the node where it starts, at most 4
    Ptr<addr> ends;                                        // the two nodes of the link
};
static_assert(sizeof(LinkSearch) == 0x20);

// ---- nodes --------------------------------------------------------------------------------------------
addr nearest_nav_node(const Vec* place);                   // by the distance to its edge; 0 without a graph
addr nav_node_near(const Vec* place, uint8_t kind);        // the same, among the nodes of one kind
float nav_node_height(const zge::NavPoint*);
addr nav_node_values(const zge::NavPoint*);                // its block of values, 0: none
int nav_node_holds(const zge::NavPoint*, const Vec* place);
addr find_nav_node_named(uint32_t name);                   // 0: there is none
void for_each_nav_node(zge::Callback<int(addr node, void*)> visit, void* context); // until it returns 0
addr nav_neighbour(const zge::NavPoint*, uint32_t index);  // over its link `index`; 0 for a bad number
int second_neighbour_count(const zge::NavPoint*);          // the node itself, the last one, included
addr second_neighbour(zge::NavPoint*, int32_t index);
// Is the place inside a node, or inside a link between two nodes? Looks at the node `start` (0: the nearest one) and follows its links,
// `most_steps` links far. 1 and the two nodes in `ends` (the same twice for a node), else 0. Without `ends`, on a level that has
// navigation maps, it only asks can_stand.
int find_nav_node(addr start, const Vec* place, addr* ends, int32_t most_steps);
void search_link(LinkSearch*, const addr* start);
void check_link(LinkSearch*);                              // the link between the two nodes of `ends`
int reset_search_stamp(zge::NavPoint*);                    // always 1
// The place itself if the node holds it, else the nearest place of the node.
void closest_point(const zge::NavPoint*, Vec* to, const Vec* from);

// ---- navigation maps ----------------------------------------------------------------------------------
zge::NavMap* find_nav_map(const Vec* place);               // the map that covers the place, 0: none
int can_stand(const Vec* place);
// Can one walk `length` from `from` in the direction `way`? Asks the maps every `step`.
int is_way_free(const Vec* from, const Vec* way, float length, float step);

// ---- the search for a way ------------------------------------------------------------------------------
int way_cost(const zge::NavPoint* from, const zge::NavPoint* to); // ten times the distance; cost and estimate of the searches of characters
int run_way_search(Way*, uint32_t deadline);               // 1: paused at the deadline (-1: none); it goes on with the next call
// Runs waiting searches, the largest priority first, for `budget` of the clock (-1: without limit) and as long as their priority is
// at least `lowest`. How many it finished; they are listed in `finished` if that is not null, and it stops after `most` (0: no limit).
uint32_t run_way_searches(uint32_t budget, addr* finished, uint32_t most, uint32_t lowest);
void search_way(Way*, uint32_t priority);                  // queues it
int stop_way_search(Way*);                                 // takes it out of the queue
} // namespace xmn::world
