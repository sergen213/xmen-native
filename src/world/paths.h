#pragma once
// What the game asks of paths: the place of a path (zge/paths.h) nearest to something, and of the fast paths of the level objects.
#include "world/base.h"
#include "world/level_objects.h"
#include "zge/paths.h"

namespace xmn::world {
// A place on a fast path.
struct FastPathPlace {
    Ptr<FastPath> path;
    movement::Array<uint32_t> list;                        // empty in all that is seen here
    uint32_t list_room[4];                                 // the room that `list` begins with
    uint32_t point;                                        // the straight piece that begins at this point
    float part;                                            // how far along it, 0 to 1
};
static_assert(sizeof(FastPathPlace) == 0x28);

// Paths where the game holds them as addresses, with its vectors.
inline zge::Path* path_at(addr a) { return guest::ptr<zge::Path>(a); }
inline const Vec& path_place(addr path, float at) { return *reinterpret_cast<const Vec*>(zge::place_on_path(path_at(path), at)); }
inline Vec& path_direction(addr path, float at) { return *reinterpret_cast<Vec*>(zge::direction_of_path(path_at(path), at)); }

// The nearest point of the path (not the nearest place of its curves); its number.
uint32_t nearest_segment(const zge::Path*, const Vec* place);
// The nearest place near a point of the path: goes from point `segment` to nearer ones, leaves the nearest there, and looks at the two
// curves beside it. The part of the whole length before the place; `distance` gets what the curve search gives for it.
float nearest_on_path_from(const Vec* place, uint32_t* segment, const zge::Path*, float* distance);
float nearest_on_whole_path(const Vec* place, const zge::Path*, float* distance); // the same, looking at every curve
x87 progress_near(const zge::Path*, const Vec* place, uint32_t* segment);
x87 nearest_on_path(const zge::Path*, const Vec* place);
// The nearest place of any fast path that the asker may use; if the first one is barred to it, any other one replaces it.
FastPathPlace* find_fast_path_place(const Vec* place, LevelObjects*, FastPathPlace* result, uint8_t asker);
FastPathPlace* nearest_on_fast_path(const FastPath*, const Vec* place, FastPathPlace* to); // the straight piece at the nearest point
Vec* fast_path_position(const FastPathPlace*, Vec* to);
} // namespace xmn::world
