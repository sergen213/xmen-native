#pragma once
// What the chunks "ZGDF" to "ZGIC" fill: pools of items of which the files of the game hold one "ZGDF" with one "ZGDH" (Casey3.ZIT).
// No mission reads that file: the two readers are proven by reading only. The other readers are the original's.
#include "zge/chunk_file.h"

namespace xmn::zge {
int start_clumps();                                 // the readers and pools; always 1
int end_clumps();                                   // always 1
void forget_clumps();                               // at the end of a level
int update_clumps(void*);                           // in every frame; always 1
int read_zgdf_chunk(ChunkReader*, void*);               // what is inside it
int read_zgdh_chunk(ChunkReader*, void* item);          // a box; gives the new item to the chunk around it
} // namespace xmn::zge
