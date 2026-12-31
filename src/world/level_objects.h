#pragma once
// What the chunks "NPTH" of a level bring (the game calls them fast paths): three maps from a name to what a chunk of one kind describes.
// No mission of the game holds such a chunk, so the maps stay empty.
#include "movement/containers.h"
#include "movement/world.h"
#include "world/base.h"
#include <cstddef>

namespace xmn::zge { struct ChunkReader; }
namespace xmn::world {
struct LevelObjects {
    movement::ObjectMap npnx, npsp, npit;               // named after the chunks whose readers fill them
};
static_assert(sizeof(LevelObjects) == 0x24);
// A node of NPNX (0x50 bytes), one end of a fast path.
struct FastPath;
struct PathNode {
    uint32_t name;
    movement::Array<Ptr<FastPath>> arriving, leaving;    // the paths that end here and those that begin here
    uint32_t unused_1c;
    Vec place;                                           // +20
    float unknown_30[4];                                 // +30, from the file
    uint8_t closed;                                      // set by the lights: 0 on the group whose turn it is, 1 on the one before
    uint8_t unknown_41[0xf];
};
static_assert(sizeof(PathNode) == 0x50 && offsetof(PathNode, closed) == 0x40);
struct FastPathPoint { Vec place, unknown_10; };             // both from the file
// A fast path, as NPSP describes it (0x48 bytes).
struct FastPath {
    uint32_t name;
    movement::Array<FastPathPoint> points;
    movement::Array<uint32_t> list;                      // +10
    uint32_t list_room[5];                               // +1c: the room that `list` begins with
    Ptr<PathNode> from, to;                              // +30
    uint32_t value_bytes;                                // +38, of values
    addr values;
    uint32_t askers;                                     // +40: 0 anyone, else only the askers whose bit it has (number 1: bit 0)
    uint8_t unknown_44, unused_45[3];
};
static_assert(sizeof(FastPath) == 0x48 && offsetof(FastPath, askers) == 0x40);

// Readers of the chunks; all give 1. `context`: the chunk reader and, for those inside "NPTH", the maps that are filled.
struct PathContext;
int read_fast_paths(zge::ChunkReader*, void*);            // "NPTH": the chunks inside
int read_path_node(zge::ChunkReader*, PathContext*);      // "NPNX"
int read_fast_path(zge::ChunkReader*, PathContext*);      // "NPSP"
int read_node_groups(zge::ChunkReader*, PathContext*);    // "NPIT"

uint8_t register_level_object_readers();                // of the chunks NPTH, NPNX, NPSP and NPIT; always 1
void open_next_node_groups(LevelObjects*);              // as lights at a crossing: each entry of NPIT opens its groups of nodes one after another
int finish_level_objects_frame(int);                    // always 1
int start_level_objects();                              // makes the maps and registers the readers
int end_level_objects();                                // always 1
void release_level_objects(LevelObjects*);              // everything in the maps
void empty_fast_path(FastPath*);                         // no points and no places of its own any more; the numbers are freed
void release_node_groups(addr value);                    // of an entry of NPIT
LevelObjects* level_objects();
} // namespace xmn::world
