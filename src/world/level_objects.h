#pragma once
// What the chunks "NPTH" of a level bring (the game calls them fast paths): three maps from a name to what a chunk of one kind describes.
// No mission of the game holds such a chunk, so the maps stay empty.
#include "movement/containers.h"

namespace xmn::world {
struct LevelObjects {
    movement::ObjectMap npnx, npsp, npit;               // named after the chunks whose readers fill them
};
static_assert(sizeof(LevelObjects) == 0x24);

int start_level_objects();                              // makes the maps and registers the readers
int end_level_objects();                                // always 1
void release_level_objects(LevelObjects*);              // everything in the maps
LevelObjects* level_objects();
} // namespace xmn::world
