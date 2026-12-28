#pragma once
// "Fast paths" (chunks ZFPH, ZFPD, ZFPT): tables of numbers for points along a path, read with a level and kept until it ends.
#include "zge/containers.h"

namespace xmn::zge {
struct Buffer;
struct ChunkReader;
struct FastPathKey { uint32_t words[8]; };              // as the file has them; nothing here reads them
struct FastPathTable {
    uint32_t name, count;
    Ptr<FastPathKey> keys;                              // within the keys of all paths
    uint32_t unknown_0c[2];
    Ptr<Buffer> values;                                 // of the chunk ZFPT, 0: none
};
static_assert(sizeof(FastPathTable) == 0x18);

int register_fast_path_readers();                       // always 1
int read_fast_path_header(ChunkReader*);                // how many paths and keys follow; always 1, like the next two
int read_fast_path(ChunkReader*);
int read_fast_path_values(ChunkReader*);                // of the path that was read last
int forget_fast_paths();                                // always 1
int release_fast_paths();                               // what forget_fast_paths() does; always 1
} // namespace xmn::zge
