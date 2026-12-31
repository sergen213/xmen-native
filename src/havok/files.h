#pragma once
// Reading Havok's data from memory: a stream over a block, an archive that reads numbers from a stream, and the code of the trees over meshes.
#include "havok/memory.h"

namespace xmn::havok {
struct MemoryReader {                                      // hkMemoryStreamReader
    Counted head;
    addr block;
    uint32_t position, size;                               // position size + 1: a read found nothing left
    int32_t mark;                                          // -1: none
    uint32_t ownership;                                    // 0: a copy, released at the end; 1: released at the end; else borrowed
    MemoryReader* open(addr data, uint32_t bytes, uint32_t whose);
    void close();
    MemoryReader* destroy(uint32_t release);               // close(), and the reader's memory when the lowest bit is set
    bool* is_ok(bool* result) const;
    int32_t read(addr to, int32_t bytes);                  // how many
};
static_assert(sizeof(MemoryReader) == 0x1c);

struct Archive {                                           // hkBinaryArchive
    Counted head;
    addr reader;
    uint8_t swap;                                          // the data has the other byte order
    uint8_t unused_0d[3];
    Archive* open(addr stream_reader, uint32_t swap_bytes);
    void close();
    Archive* destroy(uint32_t release);
    void read_items(addr to, int32_t bytes_each, int32_t count);
    int32_t read_bytes(addr to, int32_t bytes);
};
static_assert(sizeof(Archive) == 0x10);

addr read_tree_code(Archive*);                             // a new hkMoppCode: four numbers that place it, its length, its bytes
} // namespace xmn::havok
