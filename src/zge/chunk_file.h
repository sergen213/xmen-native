#pragma once
// Files made of nested chunks ("zIFF"): four letters, a length, the contents. Whoever wants to know a kind of chunk registers a reader for
// its letters; read_chunks() walks through one level and calls them.
#include "zge/files.h"

namespace xmn::zge {
constexpr uint32_t chunk_id(const char (&s)[5]) { return uint32_t(uint8_t(s[0])) | uint32_t(uint8_t(s[1])) << 8 | uint32_t(uint8_t(s[2])) << 16 | uint32_t(uint8_t(s[3])) << 24; }
struct ChunkLevel {
    uint32_t id, bytes;                                 // of the chunk that is open
    int32_t start, end, position;                       // from the beginning of the file part; start: of the header
    uint32_t child_id, child_bytes;                     // the chunk that is read now
    int32_t child_start;
    uint32_t left() const { return uint32_t(child_start - position) + child_bytes + 8; }
};
struct ChunkReader {
    Ptr<File> file;
    Callback<void(ChunkReader*, void*)> after_each;
    uint32_t base;                                      // where the part begins in the file
    uint32_t total;                                     // these two are for the progress that a loading screen shows
    uint32_t done_before;
    char name[128];
    Ptr<ChunkLevel> level;
    ChunkLevel levels[8];

    uint32_t read(void* to, uint32_t bytes);            // out of the current chunk; how many there were
    uint32_t read_all(void* to) { return read(to, level->child_bytes); }
    template <class T> void read(T* to) { read(static_cast<void*>(to), sizeof(T)); }
};
static_assert(sizeof(ChunkLevel) == 0x20 && sizeof(ChunkReader) == 0x198);
using ReadChunk = Callback<int(ChunkReader*, void* context)>; // 0: stop reading
struct ChunkHandler { uint32_t id; ReadChunk read; Ptr<ChunkHandler> next; uint32_t unknown_0c; };

void add_chunk_handler(uint32_t id, addr read);         // the first one for an id counts
ChunkReader* open_chunks(File*, uint32_t id, uint32_t bytes); // id -1: no header, bytes (0: the file) are the contents
void close(ChunkReader*);
int read_chunks(ChunkReader*, void* context);           // everything in the open chunk; 0 if a handler stopped it
int handle_chunk(ChunkReader*, void* context);          // the chunk at hand alone, not gone past; 0 if its handler says stop
void read_header(ChunkReader*);                         // of the next chunk; read_chunks() does it itself
int enter_chunk(ChunkReader*);                          // always 1
int leave_chunk(ChunkReader*);                          // 0 at the end of the outer chunk
int32_t seek_chunk(ChunkReader*, int32_t offset, uint32_t origin); // origin 0: contents of the open chunk, 1: here. -1 at its end
int set_progress(addr tell, void* context, float interval); // tell(name, position, total, context). Always 1
int start_chunks();                                     // always 1
int read_chunk_file(const char* path, void* context, uint32_t id);

// Packs: many animations or models in one file, found by the hash of their names.
struct Pack {
    Ptr<File> file;
    int32_t count;
    uint32_t unknown_08;
    int32_t current;
    Ptr<uint32_t> names, places, sizes, packed_sizes;   // sizes: 28 bits; the upper four tell the alignment. packed_sizes 0: not compressed
    AnyPtr texts;
};
static_assert(sizeof(Pack) == 0x24);
Pack* open_pack(const char* path);                      // 0 if it does not work
int close(Pack*);                                       // always 1
uint32_t size_of_selected(const Pack*);                 // rounded up to its alignment
uint32_t alignment_of_selected(const Pack*);            // 16 if the file names none
int select(Pack*, uint32_t name);                       // 0: not there
int read_selected(Pack*, void* to, addr done);
int for_each(Pack*, Callback<void(Pack*, uint32_t name, uint32_t bytes, void*)>, void* context); // always 1
int unpack(void* to, uint32_t* bytes, const void* from, uint32_t packed); // LZO1X; 0: done, and `bytes` is what came out
} // namespace xmn::zge
