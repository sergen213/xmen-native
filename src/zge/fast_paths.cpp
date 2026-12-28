#include "zge/fast_paths.h"
#include "zge/chunk_file.h"
#include "zge/geometry.h"
#include "zge/memory.h"
#include "zge/original.h"
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
uint32_t& paths_read() { return ref<uint32_t>(original::kFastPathsRead); }
FastPathTable* tables() { return ptr<FastPathTable>(ref<addr>(original::kFastPaths)); }
addr allocate(uint32_t bytes) { return bytes ? guest::to_guest(engine_heap().allocate(16, bytes)) : 0; }
void release_and_forget(addr global) {
    engine_heap().release(ptr(ref<addr>(global)));
    ref<addr>(global) = 0;
}
} // namespace

int register_fast_path_readers() {
    ref<uint32_t>(original::kFastPathRoom) = 0;
    ref<addr>(original::kFastPaths) = 0;
    ref<addr>(original::kFastPathPoints) = 0;
    add_chunk_handler(chunk_id("ZFPH"), original::kReadFastPathHeader);
    add_chunk_handler(chunk_id("ZFPD"), original::kReadFastPath);
    add_chunk_handler(chunk_id("ZFPT"), original::kReadFastPathValues);
    return 1;
}
int read_fast_path_header(ChunkReader* r) {
    const port::Temporary<uint32_t> keys;
    r->read(ptr(original::kFastPathRoom), 4);
    r->read(&*keys, 4);
    const uint32_t room = ref<uint32_t>(original::kFastPathRoom);
    if (room) {
        const addr table = allocate(room * sizeof(FastPathTable));
        ref<addr>(original::kFastPaths) = table;
        std::memset(ptr(table), 0, ref<uint32_t>(original::kFastPathRoom) * sizeof(FastPathTable));
    } else {
        ref<addr>(original::kFastPaths) = 0;
    }
    if (*keys) {
        const addr block = allocate(*keys * sizeof(FastPathKey));
        ref<addr>(original::kFastPathPoints) = block;
        // As many keys are cleared as there are paths, not as there are keys.
        std::memset(ptr(block), 0, ref<uint32_t>(original::kFastPathRoom) * sizeof(FastPathKey));
    } else {
        ref<addr>(original::kFastPathPoints) = 0;
    }
    ref<uint32_t>(original::kFastPathPointsRead) = 0;
    paths_read() = 0;
    return 1;
}
int read_fast_path(ChunkReader* r) {
    FastPathTable& path = tables()[paths_read()];
    FastPathKey* const key = ptr<FastPathKey>(ref<addr>(original::kFastPathPoints) + ref<uint32_t>(original::kFastPathPointsRead) * sizeof(FastPathKey));
    r->read(&path.name, 4);
    r->read(&path.count, 4);
    path.keys = ptr_to(key);
    for (uint32_t i = 0; i < path.count; ++i)
        for (uint32_t& word : key[i].words) r->read(&word, 4);
    ref<uint32_t>(original::kFastPathPointsRead) += path.count;
    ++paths_read();
    return 1;
}
int read_fast_path_values(ChunkReader* r) {
    FastPathTable& path = tables()[paths_read() - 1];
    const uint32_t bytes = r->level->child_bytes - 4;
    const port::Temporary<BufferForm> form;
    *form = {(bytes & 0x3ff) << 6 | 0x1000c, 0};          // the original leaves the lowest two bits to chance
    if (Buffer* const b = create_buffer(&*form)) {
        r->read(&b->name, 4);
        r->read(reinterpret_cast<uint8_t*>(b) + sizeof(Buffer), bytes);
        path.values = ptr_to(b);
    }
    return 1;
}
int forget_fast_paths() {
    release_fast_paths();
    return 1;
}
int release_fast_paths() {
    if (ref<addr>(original::kFastPaths)) {
        for (uint32_t i = 0; i < paths_read(); ++i)
            if (const Ptr<Buffer> values = tables()[i].values) release(values.get());
        release_and_forget(original::kFastPaths);
    }
    if (ref<addr>(original::kFastPathPoints)) release_and_forget(original::kFastPathPoints);
    ref<uint32_t>(original::kFastPathRoom) = 0;
    return 1;
}
} // namespace xmn::zge
