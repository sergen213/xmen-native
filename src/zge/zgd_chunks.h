#pragma once
// What the chunks "ZGDF" to "ZGIC" fill: pools of items of which the files of the game hold one "ZGDF" with one "ZGDH" (Casey3.ZIT).
// No mission reads that file: the two readers are proven by reading only. The other readers are the original's.
#include "zge/chunk_file.h"

namespace xmn::zge {
int start_zgd_chunks();                                 // the readers and pools; always 1
int end_zgd_chunks();                                   // always 1
int read_zgdf_chunk(ChunkReader*, void*);               // what is inside it
int read_zgdh_chunk(ChunkReader*, void* item);          // a box; gives the new item to the chunk around it
} // namespace xmn::zge
