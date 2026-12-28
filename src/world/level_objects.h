#pragma once
// What the chunks "NPTH" of a level bring (the game calls them fast paths): three maps from a name to what a chunk of one kind describes.
// No mission of the game holds such a chunk, so the maps stay empty.
#include "movement/containers.h"
#include "world/base.h"
#include <cstddef>

namespace xmn::world {
struct LevelObjects {
    movement::ObjectMap npnx, npsp, npit;               // named after the chunks whose readers fill them
};
static_assert(sizeof(LevelObjects) == 0x24);
// A node of NPNX (0x50 bytes), one end of a fast path.
struct PathNode {
    uint8_t unknown_00[0x40];
    uint8_t closed;                                      // set by the lights: 0 on the group whose turn it is, 1 on the one before
    uint8_t unknown_41[0xf];
};
static_assert(sizeof(PathNode) == 0x50);
// A fast path, as NPSP describes it (0x48 bytes).
struct FastPath {
    uint32_t name;
    movement::Array<uint8_t[32]> points;                 // each begins with its place
    movement::Array<uint32_t> list;                      // +10
    uint32_t list_room[5], unknown_30[2];                // +1c: the room that `list` begins with
    uint32_t value_bytes;                                // +38, of values
    addr values;
    uint32_t askers;                                     // +40: 0 anyone, else only the askers whose bit it has (number 1: bit 0)
    uint8_t unknown_44, unused_45[3];
};
static_assert(sizeof(FastPath) == 0x48 && offsetof(FastPath, askers) == 0x40);

uint8_t register_level_object_readers();                // of the chunks NPTH, NPNX, NPSP and NPIT; always 1
void open_next_node_groups(LevelObjects*);              // as lights at a crossing: each entry of NPIT opens its groups of nodes one after another
int finish_level_objects_frame(int);                    // always 1
int start_level_objects();                              // makes the maps and registers the readers
int end_level_objects();                                // always 1
void release_level_objects(LevelObjects*);              // everything in the maps
LevelObjects* level_objects();
} // namespace xmn::world
