#pragma once
// Finds lines and triangles of the level that a hero can hold on to: ladders, ropes, poles, ledges, walls.
#include "world/movement.h"

namespace xmn::world {
// Where the numbers of the triangle's three corners stand, and how many the triangle has, up to 15.
uint32_t corners_of_triangle(addr mesh, uint32_t triangle, Ptr<const uint16_t>* corners);
enum class Found : uint32_t { Nothing, Edge, Wall };
struct EdgeSearch {
    enum Kinds : uint32_t { Flag60 = 1, Flag61 = 2, Flag62 = 4, Kind1 = 8, Kind2 = 0x10, Walls = 0x20, Kind3 = 0x40, Kind4 = 0x80, Flag63 = 0x100, Flag64 = 0x200, Kind5 = 0x400, Kind6 = 0x800 };
    Ptr<MovingHero> hero;
    Found found;
    uint32_t unknown_08[2];
    Rail edge;
    WallPart wall;
    float distance;                                        // e0: to the nearest one so far
    uint32_t kinds;
    float least_along;                                     // e8: how much it must lead his way; cosines
    float least_ahead, least_towards;
    uint32_t unknown_f4[3];
    Vec last_place;                                        // the nearest one on the edge that he holds now
    Vec place;
    uint32_t along_way;                                    // 1: where his way comes close to an edge, else where he is
};
static_assert(offsetof(EdgeSearch, edge) == 0x10 && offsetof(EdgeSearch, wall) == 0x80 && offsetof(EdgeSearch, distance) == 0xe0 && offsetof(EdgeSearch, last_place) == 0x100 && offsetof(EdgeSearch, along_way) == 0x120);
int find_edge(MovingHero*, Rail*, WallPart*, addr phantom, float least_along, float least_ahead, float least_towards, uint32_t kinds, uint32_t along_way); // a Found
// The point of the triangle nearest to the place, and the square of its distance.
void nearest_on_triangle(const Vec* place, const Vec* first, const Vec* second, const Vec* third, Vec* found, float* squared);
int look_at_object(EdgeSearch*, addr object);
int find_next_wall(MovingHero*, WallPart* to, addr phantom, float most_ahead, float most_slope, uint32_t not_the_same);
bool closest_points(const Vec* a, const Vec* b, const Vec* c, const Vec* d, Vec* on_ab, Vec* on_cd, float* s, float* t); // of two lines; false: parallel
x87 area_of_triangle(const Vec* corners);
} // namespace xmn::world
