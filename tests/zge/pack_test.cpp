// Packs, chunks and paths, with a file system that lies in the memory of the test.
#include "runtime/internal.h"
#include "runtime/sync.h"
#include "zge/chunk_file.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/text.h"
#include <algorithm>
#include <cstring>
#include <functional>
#include <gtest/gtest.h>
#include <sys/mman.h>
#include <vector>

namespace xmn::zge { // the handlers of the chunks of a pack, bound by address in the game
int read_pack_count(ChunkReader*, Pack*);
int read_pack_names(ChunkReader*, Pack*);
int read_pack_sizes(ChunkReader*, Pack*);
int read_pack_places(ChunkReader*, Pack*);
int read_pack_texts(ChunkReader*, Pack*);
} // namespace xmn::zge
using namespace xmn;
using namespace xmn::zge;
namespace {
std::function<void()> g_body;
uint32_t body(uint32_t) { g_body(); return 0; }
std::vector<uint8_t> g_file;
size_t g_at;
int g_closed;
uint32_t fake_read(uint32_t, uint32_t to, uint32_t bytes, uint32_t) {
    bytes = uint32_t(std::min<size_t>(bytes, g_file.size() - g_at));
    std::memcpy(guest::ptr(to), g_file.data() + g_at, bytes);
    g_at += bytes;
    return bytes;
}
uint32_t fake_seek(uint32_t, uint32_t to, uint32_t, uint32_t) { g_at = to; return 1; }
uint32_t fake_size(uint32_t, uint32_t to, uint32_t) { guest::ref<uint32_t>(to) = uint32_t(g_file.size()); return 1; }
uint32_t fake_close(uint32_t, uint32_t) { ++g_closed; return 1; }
template <int (*F)(ChunkReader*, Pack*)> uint32_t handler(uint32_t r, uint32_t p) { return uint32_t(F(guest::ptr<ChunkReader>(r), guest::ptr<Pack>(p))); }
std::vector<std::pair<uint32_t, uint32_t>> g_seen;
uint32_t seen(uint32_t, uint32_t name, uint32_t bytes, uint32_t) { g_seen.emplace_back(name, bytes); return 0; }

void number(uint32_t v) { for (int i = 0; i < 4; ++i) g_file.push_back(uint8_t(v >> (i * 8))); }
void chunk(const char (&id)[5], std::initializer_list<uint32_t> contents) {
    number(chunk_id(id));
    number(uint32_t(contents.size() * 4));
    for (const uint32_t v : contents) number(v);
}
uint32_t heap_allocate(uint32_t bytes) { return guest::to_guest(engine_heap().allocate(16, bytes)); }
uint32_t heap_release(uint32_t p) { engine_heap().release(guest::ptr(p)); return 0; }
// The program is not there, but pools call their usual functions by address.
void stand_in(addr original, addr thunk) {
    ASSERT_EQ(mprotect(guest::ptr(original & ~0xfffu), 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC), 0);
    guest::ref<uint8_t>(original) = 0xe9;                // jmp
    guest::ref<uint32_t>(original + 1) = thunk - original - 5;
}
class Packs : public testing::Test {
protected:
    static void SetUpTestSuite() {
        ASSERT_TRUE(guest::init_memory());
        guest::init_thunks();
        guest::install_signal_handlers();
        ASSERT_EQ(mprotect(guest::ptr(original::kEngineHeap & ~0xfffu), 0x4002000, PROT_READ | PROT_WRITE), 0);
        for (const addr at : {original::kTreeEnd, original::kEmptyBlocks, original::kEngineHeapReady, original::kPools, original::kChunksReady, original::kFilePool, original::kPackPool}) ASSERT_EQ(mprotect(guest::ptr(at & ~0xfffu), 0x1000, PROT_READ | PROT_WRITE), 0);
    }
    static void on_guest(std::function<void()> f) {
        g_body = std::move(f);
        static const addr entry = guest::stdcall_thunk<body>("test body");
        const uint32_t threads[] = {guest::create_thread(entry, 0, 0, false, nullptr)};
        ASSERT_EQ(guest::wait_objects(threads, false, 20000), 0u);
    }
};
TEST_F(Packs, PathsFallApart) {
    char to[128];
    EXPECT_STREQ(folder_of(to, "a/b\\c.d.e"), "a/b\\");
    EXPECT_STREQ(folder_of(to, "plain.xml"), "");
    EXPECT_STREQ(base_name_of(to, "a/b\\c.d.e"), "c.d");
    EXPECT_STREQ(base_name_of(to, "a/plain"), "plain");
    EXPECT_STREQ(extension_of(to, "a/b\\c.d.xml"), "xml");
    EXPECT_EQ(extension_of(to, "a.long"), nullptr);
    const std::string longest(128, 'x');
    EXPECT_EQ(folder_of(to, longest.c_str()), nullptr);
    EXPECT_EQ(base_name_of(to, longest.c_str()), nullptr);
}
TEST_F(Packs, DirectoryAndContents) {
    on_guest([] {
        stand_in(original::kAllocateChunk, guest::cdecl_thunk<heap_allocate>("allocate"));
        stand_in(original::kRelease, guest::cdecl_thunk<heap_release>("release"));
        start_pools();
        start_chunks();
        guest::ref<Ptr<Pool>>(original::kPackPool) = ptr_to(create_pool(sizeof(Pack), 8, 0, 0, 0));
        guest::ref<Ptr<Pool>>(original::kFilePool) = ptr_to(create_pool(sizeof(File), 8, 0, 0, 0));
        add_chunk_handler(chunk_id("DIDF"), guest::cdecl_thunk<handler<read_pack_count>>("count"));
        add_chunk_handler(chunk_id("GRID"), guest::cdecl_thunk<handler<read_pack_names>>("names"));
        add_chunk_handler(chunk_id("DLEN"), guest::cdecl_thunk<handler<read_pack_sizes>>("sizes"));
        add_chunk_handler(chunk_id("OFST"), guest::cdecl_thunk<handler<read_pack_places>>("places"));
        add_chunk_handler(chunk_id("NAME"), guest::cdecl_thunk<handler<read_pack_texts>>("texts"));

        // Two entries behind a directory of 8 + 12 + 3 * 16 + 12 bytes. The first one asks for units of 2^3 bytes, the second for the usual 16.
        g_file.clear();
        g_at = 0;
        number(chunk_id("ZDIR"));
        number(72);
        chunk("DIDF", {2});
        chunk("GRID", {0x111, 0x222});
        chunk("DLEN", {0x40000005, 3});
        chunk("OFST", {80, 96});
        chunk("NAME", {0x00626100});
        ASSERT_EQ(g_file.size(), 80u);
        for (uint8_t i = 0; i < 32; ++i) g_file.push_back(i);

        auto* const system = guest::ptr<FileSystem>(guest::alloc(sizeof(FileSystem)));
        *system = {};
        system->read.at = guest::cdecl_thunk<fake_read>("read");
        system->seek.at = guest::cdecl_thunk<fake_seek>("seek");
        system->size.at = guest::cdecl_thunk<fake_size>("size");
        system->close.at = guest::cdecl_thunk<fake_close>("close");
        const auto file = [&] {
            auto* const f = static_cast<File*>(take(guest::ptr<Pool>(guest::ref<addr>(original::kFilePool))));
            *f = {};
            f->system = ptr_to(system);
            return f;
        };
        const int32_t before = engine_heap().blocks;
        auto* const p = static_cast<Pack*>(take(guest::ptr<Pool>(guest::ref<addr>(original::kPackPool))));
        const int32_t with_pack = engine_heap().blocks;
        *p = {};
        p->file = ptr_to(file());
        ChunkReader* const r = open_chunks(p->file.get(), chunk_id("ZDIR"), 0);
        EXPECT_EQ(read_chunks(r, p), 1);
        close(r);
        ASSERT_EQ(p->count, 2);
        EXPECT_EQ(p->names.get()[1], 0x222u);
        EXPECT_EQ(p->places.get()[1], 96u);
        EXPECT_STREQ(static_cast<const char*>(p->texts.get()) + 1, "ab");

        g_seen.clear();
        for_each(p, {guest::cdecl_thunk<seen>("seen")}, nullptr);
        ASSERT_EQ(g_seen.size(), 2u);
        EXPECT_EQ(g_seen[0], (std::pair<uint32_t, uint32_t>(0x111, 8)));

        EXPECT_EQ(select(p, 0x333), 0);
        ASSERT_EQ(select(p, 0x222), 1);
        uint8_t to[32];
        auto* const room = static_cast<uint8_t*>(guest::ptr(guest::alloc(32)));
        std::memset(room, 0xee, 32);
        EXPECT_EQ(read_selected(p, room, 0), 1);
        std::memcpy(to, room, 32);
        EXPECT_EQ(to[0], 16);
        EXPECT_EQ(to[15], 31);
        EXPECT_EQ(to[16], 0xee);
        p->current = p->count;
        EXPECT_EQ(read_selected(p, room, 0), 0);

        g_closed = 0;
        EXPECT_EQ(close(p), 1);
        EXPECT_EQ(g_closed, 1);
        EXPECT_GE(with_pack, before);
        EXPECT_LE(engine_heap().blocks, with_pack + 2);  // the pools of files and readers keep their memory; the four arrays are gone
    });
}
} // namespace
