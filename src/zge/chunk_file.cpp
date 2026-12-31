#include "zge/chunk_file.h"
#include "formats/lzo.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/text.h"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
Pool* pool(addr at) { return ptr<Pool>(ref<addr>(at)); }
struct FirstHeader { uint32_t id, bytes; };             // in static memory: the start of the file that is opened now
struct Progress { Callback<void(const char* name, uint32_t position, uint32_t total, void* context)> tell; AnyPtr context; float interval; };

void go_to(ChunkReader* r, int32_t position) {
    seek(r->file.get(), int32_t(r->base) + position);
    r->level->position = position;
}
void tell_progress(ChunkReader* r, uint32_t depth) {
    const auto& p = ref<Progress>(original::kProgress);
    const uint32_t position = r->file->position;
    port::call_at_depth(depth);
    p.tell(r->name, r->done_before + position, r->total, p.context.get());
}
void* work_memory(uint32_t bytes) { return bytes ? engine_heap().allocate_high(16, bytes) : nullptr; }
} // namespace

void read_header(ChunkReader* r) {
    ChunkLevel& l = *r->level;
    l.child_start = l.position;
    l.position += int32_t(read(r->file.get(), &l.child_id, 8));
}
uint32_t ChunkReader::read(void* to, uint32_t bytes) {
    if (!bytes) return 0;
    bytes = std::min(bytes, level->left());
    level->position += int32_t(zge::read(file.get(), to, bytes));
    return bytes;
}
void add_chunk_handler(uint32_t id, addr read) {
    auto& first = ref<Ptr<ChunkHandler>>(original::kChunkHandlers);
    for (const ChunkHandler* h = first.get(); h; h = h->next.get()) if (h->id == id) return;
    auto* const h = static_cast<ChunkHandler*>(take(pool(original::kChunkHandlerPool)));
    *h = {id, {read}, first, 0};
    first = ptr_to(h);
}
int32_t seek_chunk(ChunkReader* r, int32_t offset, uint32_t origin) {
    const int32_t to = origin == 0 ? r->level->start + offset + 8 : origin == 1 ? r->level->position + offset : 0;
    go_to(r, to);
    return to == r->level->end ? -1 : to;
}
int enter_chunk(ChunkReader* r) {
    if (!r->level) {
        const auto& header = ref<FirstHeader>(original::kFirstHeader);
        r->level = ptr_to(&r->levels[0]);
        r->level->id = header.id;
        r->level->bytes = header.bytes;
        r->level->start = ref<int32_t>(original::kFirstHeaderBytes) - 8;
    } else {
        const ChunkLevel* const outer = r->level.get();
        r->level = ptr_to(r->level.get() + 1);
        r->level->id = outer->child_id;
        r->level->bytes = outer->child_bytes;
        r->level->start = outer->position - 8;
    }
    ChunkLevel& l = *r->level;
    l.end = l.start + int32_t(l.bytes) + 8;
    l.position = l.child_start = l.start;
    if (l.child_start < 0) {                            // contents without a header
        l.child_id = l.id;
        l.child_bytes = l.bytes;
        l.position += 8;
    } else read_header(r);
    return 1;
}
int leave_chunk(ChunkReader* r) {
    r->level = ptr_to(r->level.get() - 1);
    const int32_t position = r->level->position;
    go_to(r, position);
    return position != r->level->end && position != -1;
}
ChunkReader* open_chunks(File* f, uint32_t id, uint32_t bytes) {
    auto* const r = static_cast<ChunkReader*>(take(pool(original::kChunkReaderPool)));
    auto& header = ref<FirstHeader>(original::kFirstHeader);
    r->base = f->position;
    if (id == ~0u) {
        const port::Temporary<uint32_t> all;
        *all = bytes;
        if (!bytes) size(f, &*all);
        header = {~0u, *all};
        ref<uint32_t>(original::kFirstHeaderBytes) = 0;
    } else {
        read(f, &header, 8);
        ref<uint32_t>(original::kFirstHeaderBytes) = 8;
        // The original gives the reader back here and then uses it all the same.
        if (header.id != id && header.id != chunk_id("ZLZO")) give_back(pool(original::kChunkReaderPool), r);
    }
    r->file = ptr_to(f);
    r->level = {};
    r->after_each = {};
    r->done_before = 0;
    r->total = header.bytes;
    copy_text(r->name, f->path);
    enter_chunk(r);
    return r;
}
void close(ChunkReader* r) {
    if (ref<Progress>(original::kProgress).tell) {
        ref<uint32_t>(original::kProgressTime) = ref<uint32_t>(original::kClock);
        tell_progress(r, 32);
    }
    give_back(pool(original::kChunkReaderPool), r);
}
int read_chunks(ChunkReader* r, void* context) {
    constexpr uint32_t kSaved = 28;                     // registers and local variables that the original keeps on the stack
    if (seek_chunk(r, 0, 0) == -1) return 1;
    read_header(r);
    int result = 1;
    for (bool more = true; more;) {
        const ChunkHandler* h = r->level->position < r->level->end ? ptr<ChunkHandler>(ref<addr>(original::kChunkHandlers)) : nullptr;
        while (h && h->id != r->level->child_id) h = h->next.get();
        if (h && !h->read.at_depth(kSaved + 12, r, context)) { result = 0; more = false; }
        else {
            if (h && r->after_each) r->after_each.at_depth(kSaved + 12, r, context);
            const ChunkLevel& l = *r->level;
            const int32_t next = l.child_start + int32_t(l.child_bytes) + 8;
            go_to(r, next);
            more = next != r->level->end && next != -1;
            if (more) {
                read_header(r);
                more = r->level->position != -1;
            }
        }
        const auto& progress = ref<Progress>(original::kProgress);
        if (!progress.tell) continue;
        const uint32_t now = ref<uint32_t>(original::kClock);
        if (!(double(now - ref<uint32_t>(original::kProgressTime)) > progress.interval)) continue;
        ref<uint32_t>(original::kProgressTime) = now;
        tell_progress(r, kSaved + 20);
    }
    return result;
}
int handle_chunk(ChunkReader* r, void* context) {
    if (r->level->position >= r->level->end) return 1;
    const ChunkHandler* h = ptr<ChunkHandler>(ref<addr>(original::kChunkHandlers));
    while (h && h->id != r->level->child_id) h = h->next.get();
    if (!h) return 1;
    if (!h->read.at_depth(12, r, context)) return 0;
    if (r->after_each) r->after_each.at_depth(12, r, context);
    return 1;
}
int set_progress(addr tell, void* context, float interval) {
    ref<Progress>(original::kProgress) = {{tell}, {guest::to_guest(context)}, interval};
    return 1;
}
int start_chunks() {
    std::memset(ptr(original::kChunksReady), 0, 48);
    ref<Ptr<Pool>>(original::kChunkHandlerPool) = ptr_to(create_pool(sizeof(ChunkHandler), 64, 0, 0, 0));
    ref<Ptr<Pool>>(original::kChunkReaderPool) = ptr_to(create_pool(sizeof(ChunkReader), 16, 0, 0, 0));
    ref<uint32_t>(original::kChunksReady) = 1;
    ref<addr>(original::kProgress) = 0;
    return 1;
}
int read_chunk_file(const char* path, void* context, uint32_t id) {
    constexpr uint32_t kLarge = 0x80000;                // these are read piece by piece
    File* const f = open(path, 1);
    if (!f) return 0;
    ref<uint32_t>(original::kProgressTime) = 0;
    ChunkReader* r = open_chunks(f, id, 0);
    uint32_t bytes = ref<FirstHeader>(original::kFirstHeader).bytes;
    if (bytes >= kLarge) {
        const int result = read_chunks(r, context);
        close(r);
        close(f);
        return result;
    }
    bytes += 8;
    void* const data = work_memory(bytes);
    seek(f, 0);
    read(f, data, bytes);
    close(f);
    File* const memory = open_memory(data, bytes);
    close(r);
    r = open_chunks(memory, id, 0);
    copy_text(r->name, path);
    const int result = read_chunks(r, context);
    close(r);
    close(memory);
    engine_heap().release(data);
    return result;
}
// ---- chunks that lead elsewhere --------------------------------------------------------------------------------------------
namespace {
constexpr uint32_t kInnerFrame = 32;                    // of the original functions below
// Reads chunks that lie in memory, on behalf of another reader.
int read_from_memory(const ChunkReader* outer, void* data, uint32_t bytes, void* context) {
    File* const f = open_memory(data, bytes);
    ChunkReader* const r = open_chunks(f, ~0u, bytes);
    r->total = outer->total;
    r->done_before = outer->file->position;
    copy_text(r->name, outer->name);
    const port::Deeper frame(kInnerFrame);
    const int result = read_chunks(r, context);
    close(r);
    close(f);
    engine_heap().release(data);
    return result;
}
} // namespace
int read_other_file(ChunkReader* r, void* context) {    // the chunk holds a file name, of which only the extension counts
    char* const name = static_cast<char*>(work_memory(r->level->child_bytes));
    r->read_all(name);
    struct Paths { char extension[4], path[256]; };
    const port::Temporary<Paths> p;
    char base[128];
    folder_of(p->path, r->name);
    base_name_of(base, r->name);
    extension_of(p->extension, name);
    const size_t length = std::strlen(p->path);
    std::snprintf(p->path + length, sizeof p->path - length, "%s.%s", base, p->extension);
    const int result = read_chunk_file(p->path, context, chunk_id("FORM"));
    engine_heap().release(name);
    return result != 0;
}
int read_inner(ChunkReader* r, void* context) {
    if (std::memcmp(r->file->path, "rd00", 4) == 0) {   // it is in memory already
        enter_chunk(r);
        const port::Deeper frame(kInnerFrame);
        const int result = read_chunks(r, context);
        leave_chunk(r);
        return result;
    }
    const uint32_t bytes = r->level->child_bytes;
    if (!bytes) return 1;
    void* const data = work_memory(bytes);
    r->read_all(data);
    return read_from_memory(r, data, bytes, context);
}
// LZO1X. Neither this nor the original knows how much room there is: the callers make it large enough for what was packed.
int unpack(void* to, uint32_t* bytes, const void* from, uint32_t packed) {
    *bytes = 0;
    if (!packed) return 0;
    const auto done = formats::lzo_unpack({static_cast<const uint8_t*>(from), packed}, {static_cast<uint8_t*>(to), size_t(INT32_MAX)});
    if (!done) return -1;
    *bytes = uint32_t(*done);
    return 0;
}
int read_packed(ChunkReader* r, void* context) {
    const uint32_t bytes = r->level->child_bytes;
    if (!bytes) return 1;
    auto* const packed = static_cast<uint32_t*>(work_memory(bytes));
    r->read_all(packed);
    const port::Temporary<uint32_t> unpacked;
    *unpacked = packed[0];
    void* const data = work_memory(*unpacked);
    unpack(data, &*unpacked, packed + 1, bytes - 4);
    engine_heap().release(packed);
    return read_from_memory(r, data, *unpacked, context);
}

// ---- packs ------------------------------------------------------------------------------------------------------------------------
namespace {
uint32_t aligned(uint32_t entry, uint32_t usual) {      // the upper four bits: 1 + power of two
    const uint32_t power = entry >> 28 ? entry >> 28 : usual, unit = 1u << ((power - 1) & 31);
    return ((entry & 0xfffffff) + unit - 1) / unit * unit;
}
} // namespace
uint32_t size_of_selected(const Pack* p) { return aligned(p->sizes.get()[p->current], 0); }
uint32_t alignment_of_selected(const Pack* p) {
    const uint32_t power = p->sizes.get()[p->current] >> 28;
    return 1u << ((power ? power : 5) - 1);
}
Pack* open_pack(const char* path) {
    if (!exists(path, nullptr)) return nullptr;
    File* const f = open(path, 1);
    if (!f) return nullptr;
    auto* const p = static_cast<Pack*>(take(pool(original::kPackPool)));
    *p = {};
    p->file = ptr_to(f);
    ChunkReader* const r = open_chunks(f, chunk_id("ZDIR"), 0);
    read_chunks(r, p);
    close(r);
    return p;
}
int close(Pack* p) {
    close(p->file.get());
    for (void* const memory : {static_cast<void*>(p->sizes.get()), static_cast<void*>(p->places.get()), p->texts.get(), static_cast<void*>(p->names.get()), static_cast<void*>(p->packed_sizes.get())}) if (memory) engine_heap().release(memory);
    give_back(pool(original::kPackPool), p);
    return 1;
}
int select(Pack* p, uint32_t name) {
    for (int32_t i = 0; i < p->count; ++i) if (p->names.get()[i] == name) { p->current = i; return 1; }
    return 0;
}
int read_selected(Pack* p, void* to, addr done) {
    const int32_t i = p->current;
    if (i == p->count) return 0;
    struct Done { addr function; uint32_t unknown; };
    const port::Temporary<Done> after_seek;
    *after_seek = {original::kPackDone, 0};
    seek(p->file.get(), int32_t(p->places.get()[i]), 0, done ? guest::to_guest(&*after_seek) : 0);
    if (!p->packed_sizes) {
        read(p->file.get(), to, aligned(p->sizes.get()[i], 5), done);
        return 1;
    }
    const uint32_t packed = p->packed_sizes.get()[i] & 0xfffffff, bytes = aligned((p->sizes.get()[i] & 0xf0000000) | packed, 5);
    void* const data = work_memory(bytes);
    read(p->file.get(), data, bytes, done);
    const port::Temporary<uint32_t> unpacked;
    unpack(to, &*unpacked, data, packed);
    engine_heap().release(data);
    return 1;
}
int for_each(Pack* p, Callback<void(Pack*, uint32_t, uint32_t, void*)> visit, void* context) {
    for (int32_t i = 0; i < p->count; ++i) {
        p->current = i;
        seek(p->file.get(), int32_t(p->places.get()[i]));
        visit(p, p->names.get()[p->current], aligned(p->sizes.get()[p->current], 0), context);
    }
    return 1;
}
namespace {
template <class T> int read_array(ChunkReader* r, Ptr<T>* to, uint32_t bytes) {
    *to = ptr_to(static_cast<T*>(work_memory(bytes)));
    if (bytes) r->read_all(to->get());
    return 1;
}
uint32_t bytes_of(const Pack* p) { return uint32_t(p->count) * 4; }
} // namespace
int read_pack_count(ChunkReader* r, Pack* p) { r->read_all(&p->count); return 1; }
int read_pack_names(ChunkReader* r, Pack* p) { return read_array(r, &p->names, bytes_of(p)); }
int read_pack_sizes(ChunkReader* r, Pack* p) { return read_array(r, &p->sizes, bytes_of(p)); }
int read_pack_places(ChunkReader* r, Pack* p) { return read_array(r, &p->places, bytes_of(p)); }
int read_pack_packed_sizes(ChunkReader* r, Pack* p) { return read_array(r, &p->packed_sizes, bytes_of(p)); }
int read_pack_texts(ChunkReader* r, Pack* p) {
    const uint32_t bytes = r->level->child_bytes;
    void* const texts = work_memory(bytes);
    p->texts = {guest::to_guest(texts)};
    if (bytes) r->read_all(texts);
    return 1;
}
int start_packs() {
    ref<uint32_t>(original::kPacksReady) = 1;
    ref<Ptr<Pool>>(original::kPackPool) = ptr_to(create_pool(sizeof(Pack), 8, 0, 0, original::kDestroyPack));
    constexpr uint32_t kIds[] = {chunk_id("DIDF"), chunk_id("GRID"), chunk_id("DLEN"), chunk_id("OFST"), chunk_id("CLEN"), chunk_id("NAME")};
    for (size_t i = 0; i < std::size(kIds); ++i) add_chunk_handler(kIds[i], original::kPackReaders[i]);
    return 1;
}
} // namespace xmn::zge
