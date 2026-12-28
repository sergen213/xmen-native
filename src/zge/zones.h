#pragma once
// The rooms of a level as its file has them (chunks PVSO): a box, perhaps turned, and which other rooms can be seen from it.
#include "zge/level_grid.h"

namespace xmn::zge {
struct ChunkReader;
int start_zones();                                       // always 1
int remove_zones();                                      // at the end of a level; also from the main cameras. Always 1
Zone* create_zone(uint32_t unseen);
int read_zone(ChunkReader*, void*);                      // always 1. The zones it leaves out are only names now
int find_unseen_zones();                                   // the zones behind the names. Always 1
Quaternion* planes_of(const Box*, const Matrix* place, Quaternion planes[6]); // of a box that stands there
} // namespace xmn::zge
