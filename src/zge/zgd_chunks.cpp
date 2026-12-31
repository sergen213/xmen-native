#include "zge/zgd_chunks.h"
#include "zge/camera.h"
#include "zge/containers.h"
#include "zge/math.h"
#include "zge/scene_view.h"
#include "zge/frame.h"
#include "zge/geometry_file.h"
#include "zge/memory.h"
#include "zge/original.h"
#include <algorithm>
#include <array>
#include <cstring>

namespace xmn::zge {
namespace {
using guest::ptr;
using guest::addr;
using guest::ref;
constexpr addr kStarted = 0x4aadd2c, kItems = 0x4aadd30, kBoxes = 0x4aadd34, kEmitterItems = 0x4aadd38, kObjectItems = 0x4aadd3c;
constexpr addr kList = 0x4aadd40, kCall = 0x4aadd44, kFiles = 0x49c55f4, kUpdateName = 0x7fe5e4, kStamp = 0x49cf208;
// The readers and the update that are not all rewritten, by their places in the original.
constexpr addr kReadZgdf = 0x4b65b0, kReadZgdh = 0x4b65d0, kReadZgdi = 0x4b66c0, kReadZgde = 0x4b68e0, kReadZgmc = 0x4b6ae0, kReadZgic = 0x4b6b00, kUpdate = 0x4b77a0;
constexpr uint32_t tag(const char (&t)[5]) { return uint32_t(t[0]) | uint32_t(t[1]) << 8 | uint32_t(t[2]) << 16 | uint32_t(t[3]) << 24; }
struct Clump {
    addr kind;
    uint8_t unknown_04[0x6c];
    Vector around;                                       // +70: a ball that holds it, w: the radius
    uint8_t unknown_80[0x10];
    uint32_t stamps[2][2];                               // +90: the step at which it was drawn, by camera
};
static_assert(offsetof(Clump, around) == 0x70 && offsetof(Clump, stamps) == 0x90);
// Not rewritten: no mission has a clump.
void destroy_clump(void* item) { port::OriginalAt<void(void*), port::At::None, port::At::Edi>{0x4b6480}(item); }
void measure_clump(Clump* item, addr kind) { port::OriginalAt<void(Clump*, addr), port::At::None, port::At::Esi, port::At::Stack>{0x4c0970}(item, kind); }
void move_clump_part(addr part) { port::OriginalAt<void(addr), port::At::None, port::At::Edi>{0x4c0880}(part); }
void draw_clump(Clump* item) { port::OriginalAt<void(Clump*), port::At::None, port::At::Stack>{0x4c0770}(item); }
uint8_t* first_of_pool(addr where) {
    const Pool* const pool = ref<Ptr<Pool>>(where).get();
    PoolLink* const link = pool ? static_cast<PoolLink*>(pool->used.first.get()) : nullptr;
    return link ? reinterpret_cast<uint8_t*>(link + 1) : nullptr;
}
} // namespace

int start_clumps() {
    ref<uint32_t>(kStarted) = 1;
    add_chunk_handler(tag("ZGDF"), kReadZgdf);
    add_chunk_handler(tag("ZGDH"), kReadZgdh);
    add_chunk_handler(tag("ZGDI"), kReadZgdi);
    add_chunk_handler(tag("ZGDE"), kReadZgde);
    add_chunk_handler(tag("ZGMC"), kReadZgmc);
    add_chunk_handler(tag("ZGIC"), kReadZgic);
    ref<Ptr<Pool>>(kItems) = ptr_to(create_pool(0xa0, 0x80, 0, 0, 0));
    ref<Ptr<Pool>>(kBoxes) = ptr_to(create_pool(0x50, 0x40, 0, 0, 0));
    ref<Ptr<Pool>>(kEmitterItems) = ptr_to(create_pool(0x60, 0x100, 0, 0, 0));
    ref<Ptr<Pool>>(kObjectItems) = ptr_to(create_pool(0x60, 0x40, 0, 0, 0));
    ref<Ptr<PointerArray>>(kList) = ptr_to(create_pooled_array(0x80));
    if (!ref<uint32_t>(kCall)) {
        constexpr uint8_t kOrder = 0x3f;
        FrameCall* const c = add_to(ptr<FrameList>(kFiles), kOrder, kUpdate, nullptr, ptr<const char>(kUpdateName), 0x221);
        c->flags |= FrameCall::unknown_40000000;
        ref<uint32_t>(kCall) = guest::to_guest(c);
    }
    return 1;
}

// Items are never seen: no file of the missions fills the pool, and what destroys and draws one is not rewritten.
void forget_clumps() {
    while (auto* const item = first_of_pool(kItems)) destroy_clump(item);
    while (auto* const box = first_of_pool(kBoxes)) {
        destroy(reinterpret_cast<const Ptr<PointerArray>*>(box + 0x30)->get());
        give_back(ref<Ptr<Pool>>(kBoxes).get(), box);
    }
}
int update_clumps(void*) {
    PointerArray* const list = ref<Ptr<PointerArray>>(kList).get();
    if (!list->count) {
        list->current = -1;
        return 1;
    }
    for (auto* item = static_cast<Clump*>(first_of(list)); item; item = static_cast<Clump*>(next_of(list))) {
        if (sphere_in_view(ref<Ptr<Camera>>(original::kDrawingCamera).get(), &item->around) & 1) continue;
        measure_clump(item, item->kind);
        uint32_t* const stamp = item->stamps[ref<uint32_t>(original::kLookIndex)];
        const uint32_t now[2] = {ref<uint32_t>(kStamp), ref<uint32_t>(kStamp + 4)};
        if (stamp[0] == now[0] && stamp[1] == now[1]) continue;
        stamp[0] = now[0];
        stamp[1] = now[1];
        if (const addr part = ref<addr>(item->kind + 0x30)) move_clump_part(part);
        draw_clump(item);
    }
    list->current = -1;
    return 1;
}
int end_clumps() {
    if (!ref<uint32_t>(kStarted)) return 1;
    for (const addr pool : {kItems, kBoxes, kEmitterItems, kObjectItems}) destroy(ref<Ptr<Pool>>(pool).get());
    destroy(ref<Ptr<PointerArray>>(kList).get());
    ref<uint32_t>(kStarted) = 0;
    return 1;
}

int read_zgdf_chunk(ChunkReader* r, void*) {
    const port::Temporary<uint32_t> item;
    *item = 0;
    read_inner(r, &*item);
    return 1;
}

int read_zgdh_chunk(ChunkReader* r, void* out) {
    struct Box { float place[3], size[3]; uint32_t flags, unknown_1c; } record;
    std::array<uint32_t, 8> words{};
    r->read(words.data(), std::min<uint32_t>(r->level->child_bytes, sizeof words)); // the original has no bound
    std::memcpy(&record, words.data(), sizeof record);
    auto* const item = static_cast<uint8_t*>(take(ref<Ptr<Pool>>(kBoxes).get()));
    uint32_t* const word = reinterpret_cast<uint32_t*>(item);
    std::memset(item, 0, 0x50);
    word[9] = guest::to_guest(create_array(0x40));
    word[10] = guest::to_guest(create_array(0x10));
    *static_cast<addr*>(out) = guest::to_guest(item);
    word[8] = 0;                                         // the original stores a word of its frame that nothing sets ([esp+8] at 0x4b665c)
    word[11] = record.flags & 1;
    std::memcpy(item, record.place, 12);
    std::memcpy(item + 0x10, record.size, 12);
    return 1;
}
} // namespace xmn::zge
