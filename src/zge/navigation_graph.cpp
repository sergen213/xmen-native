#include "zge/navigation_graph.h"
#include "zge/chunk_file.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/text.h"
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
struct Header { uint16_t version, points, links, second_links; };
struct OldRecord {                                       // of version 2: without the kind
    float position[3];
    Quaternion orientation;
    uint32_t name, value_bytes;
    float radius, height;
    uint16_t first_link, first_second_link;
    uint8_t link_count, second_link_count, unused[2];
};
static_assert(sizeof(OldRecord) == 0x34);
constexpr uint32_t kRecordBytes = 0x34;

addr allocate(uint32_t bytes) { return bytes ? guest::to_guest(engine_heap().allocate(16, bytes)) : 0; }
// The open points of a search: the smallest key comes first.
void start_queue(PriorityQueue& queue, uint32_t capacity) {
    const addr entries = allocate(capacity * 8 + 8);
    queue.entries = {entries};
    queue.capacity = capacity;
    queue.largest_first = 0;
    queue.used = 0;
    queue.entries.get()[0] = {0, 0};
}
void read_links(ChunkReader* r, addr to, uint16_t count) {
    for (uint16_t i = 0; i < count; ++i) r->read(ptr(to + i * 2), 2);
}
void measure(const NavPoint* p, NearestPoint* n) {
    const Vector& from = *n->from;
    const float dx = from.x - p->position[0], dy = from.y - p->position[1], dz = from.z - p->position[2];
    float d = float(__builtin_sqrtl(x87(dz) * dz + x87(dy) * dy + x87(dx) * dx) - p->radius);
    if (!(d > 0.0f)) d = 0;
    if (n->distance > d) {
        n->distance = d;
        n->point = ptr_to(const_cast<NavPoint*>(p));
    }
}
} // namespace

int load_navigation_graph(ChunkReader* r) {
    static const char kName[] = "NavPoint";
    const uint32_t name = name_hash(0, kName);
    const port::Temporary<Header> header;
    *header = {};
    r->read(&*header, sizeof(Header));
    ref<addr>(original::kNavPoints) = guest::to_guest(create_array(header->points));
    if (!ref<addr>(original::kNavPointPool)) ref<addr>(original::kNavPointPool) = guest::to_guest(create_pool(sizeof(NavPoint), 4, 0, 0, 0));

    const port::Temporary<BufferForm> form;
    *form = {};
    const port::Temporary<OldRecord> old_record;
    for (uint16_t i = 0; i < header->points; ++i) {
        auto* const p = static_cast<NavPoint*>(take(ptr<Pool>(ref<addr>(original::kNavPointPool))));
        *p = {};
        if (header->version == 2) {
            OldRecord& o = *old_record;
            r->read(&o, kRecordBytes);
            std::memcpy(p->position, o.position, sizeof p->position);
            p->orientation = o.orientation;
            p->first_link = o.first_link;
            p->first_second_link = o.first_second_link;
            p->radius = o.radius;
            p->height = o.height;
            p->link_count = o.link_count;
            p->second_link_count = o.second_link_count;
            p->name = o.name;
            p->value_bytes = o.value_bytes;
            p->kind = 1;
        } else {
            r->read(p, kRecordBytes);
        }
        if (p->value_bytes) {                            // one row of bytes; the original leaves the lowest two bits to chance
            form->form = ((p->value_bytes & 0x3ff) | 0x400) << 6 | 0xc;
            form->values = 0;
            Buffer* const values = create_buffer(&*form);
            p->values = ptr_to(values);
            values->name = name;
            r->read(ptr(values->rows), form->form >> 6 & 0x3ff);
        } else {
            p->values = {};
        }
        p->search_stamp = 0;
        append(ptr<PointerArray>(ref<addr>(original::kNavPoints)), p);
    }

    ref<uint16_t>(original::kNavLinkCount) = header->links;
    ref<uint16_t>(original::kNavSecondLinkCount) = header->second_links;
    if (header->links) ref<addr>(original::kNavLinks) = allocate(header->links * 2u);
    if (header->second_links) ref<addr>(original::kNavSecondLinks) = allocate(header->second_links * 2u);
    read_links(r, ref<addr>(original::kNavLinks), header->links);
    read_links(r, ref<addr>(original::kNavSecondLinks), header->second_links);

    // What the searches need: two queues and three words for each point.
    const uint32_t points = header->points, capacity = points < 10 ? 10 : points;
    ref<addr>(original::kPausedSearch) = 0;
    start_queue(ref<PriorityQueue>(original::kOpenPoints), capacity);
    ref<addr>(original::kSearchCosts) = allocate(points * 4);
    ref<addr>(original::kSearchSources) = allocate(points * 4);
    start_queue(ref<PriorityQueue>(original::kLinkQueue), capacity);
    ref<addr>(original::kLinkDepths) = allocate(points * 4);
    return 1;
}
int start_navigation() {
    ref<uint16_t>(original::kNavLinkCount) = 0;
    ref<uint16_t>(original::kNavSecondLinkCount) = 0;
    ref<addr>(original::kNavLinks) = 0;
    ref<addr>(original::kNavSecondLinks) = 0;
    ref<addr>(original::kNavPoints) = 0;
    ref<addr>(original::kNavPointPool) = 0;
    ref<uint32_t>(original::kNavUnused) = 0;
    ref<addr>(original::kPausedSearch) = 0;

    // The searches that wait for their turn: the largest priority first. Entry 0 is larger than all.
    auto& waiting = ref<PriorityQueue>(original::kWaitingSearches);
    constexpr uint32_t kRoom = 0x80;
    waiting.entries = {allocate(kRoom * 8 + 8)};
    waiting.capacity = kRoom;
    waiting.largest_first = 1;
    waiting.used = 0;
    waiting.entries.get()[0] = {0xffffffff, 0};

    add_chunk_handler(chunk_id("SDNP"), original::kLoadNavigationGraph);
    add_chunk_handler(chunk_id("NMFE"), original::kReadSceneFile);
    add_chunk_handler(chunk_id("SDNM"), original::kLoadNavMaps);
    ref<addr>(original::kNavMaps) = 0;
    if (!ref<addr>(original::kNavPointPool)) ref<addr>(original::kNavPointPool) = guest::to_guest(create_pool(sizeof(NavPoint), 4, 0, 0, 0));
    ref<uint32_t>(original::kNavigationStarted) = 1;
    return 1;
}
int end_navigation() {
    end_navigation_of_level();
    if (const addr pool = ref<addr>(original::kNavPointPool)) destroy(ptr<Pool>(pool));
    ref<addr>(original::kNavPointPool) = 0;
    auto& waiting = ref<PriorityQueue>(original::kWaitingSearches);
    if (waiting.entries) {
        engine_heap().release(waiting.entries.get());
        waiting.entries = {};
    }
    return 1;
}
void end_navigation_of_level() {
    const auto release = [](addr at) {
        if (const addr block = ref<addr>(at)) engine_heap().release(ptr(block));
    };
    ref<uint16_t>(original::kNavLinkCount) = 0;
    ref<uint16_t>(original::kNavSecondLinkCount) = 0;
    release(original::kNavLinks);
    release(original::kNavSecondLinks);
    ref<addr>(original::kNavLinks) = 0;
    ref<addr>(original::kNavSecondLinks) = 0;
    if (PointerArray* const points = nav_points()) {
        Pool* const pool = ptr<Pool>(ref<addr>(original::kNavPointPool));
        for (uint32_t i = 0, count = points->count; i < count; ++i) free_nav_point(static_cast<NavPoint*>(points->items.get()[i].get()), pool);
        clear(points, {}, nullptr);
        destroy(points);
    }
    ref<addr>(original::kNavPoints) = 0;
    ref<uint32_t>(original::kNavUnused) = 0;
    ref<PriorityQueue>(original::kWaitingSearches).used = 0;
    const auto release_and_forget = [&](addr at) {
        if (!ref<addr>(at)) return;
        release(at);
        ref<addr>(at) = 0;
    };
    release_and_forget(original::kOpenPoints + offsetof(PriorityQueue, entries));
    release(original::kSearchCosts);
    release(original::kSearchSources);
    ref<addr>(original::kSearchCosts) = 0;
    ref<addr>(original::kSearchSources) = 0;
    release_and_forget(original::kLinkQueue + offsetof(PriorityQueue, entries));
    release_and_forget(original::kLinkDepths);
    free_nav_maps();
}
int free_nav_point(NavPoint* p, Pool* pool) {
    if (p->values) release(p->values.get());
    give_back(pool, p);
    return 1;
}

int load_nav_maps(ChunkReader* r) {
    struct MapHeader { uint16_t version, count; };
    const port::Temporary<MapHeader> header;
    *header = {};
    r->read(&*header, sizeof(MapHeader));
    ref<addr>(original::kNavMaps) = guest::to_guest(create_array(header->count));
    if (!ref<addr>(original::kNavMapPool)) ref<addr>(original::kNavMapPool) = guest::to_guest(create_pool(sizeof(NavMap), 4, 0, 0, 0));

    struct Corners { float low[3], high[3]; };
    const port::Temporary<Corners> corners;
    for (uint32_t i = 0; i < header->count; ++i) {
        auto* const map = static_cast<NavMap*>(take(ptr<Pool>(ref<addr>(original::kNavMapPool))));
        *map = {};
        *corners = {};
        r->read(&*corners, sizeof(Corners));
        map->low = {corners->low[0], corners->low[1], corners->low[2], 0};
        map->high = {corners->high[0], corners->high[1], corners->high[2], 0};
        r->read(&map->cell, 4);
        r->read(&map->bytes, 4);
        map->walkable = {allocate(map->bytes)};
        if (map->bytes) r->read(map->walkable.get(), map->bytes);
        append(nav_maps(), map);
    }
    return 1;
}
int free_nav_map(NavMap* map, Pool* pool) {
    if (map->walkable) {
        engine_heap().release(map->walkable.get());
        map->walkable = {};
    }
    give_back(pool, map);
    return 1;
}
void free_nav_maps() {
    if (PointerArray* const maps = nav_maps()) {
        Pool* const pool = ptr<Pool>(ref<addr>(original::kNavMapPool));
        for (uint32_t i = 0, count = maps->count; i < count; ++i) free_nav_map(static_cast<NavMap*>(maps->items.get()[i].get()), pool);
        clear(maps, {}, nullptr);
        destroy(maps);
        ref<addr>(original::kNavMaps) = 0;
    }
    if (const addr pool = ref<addr>(original::kNavMapPool)) {
        destroy(ptr<Pool>(pool));
        ref<addr>(original::kNavMapPool) = 0;
    }
}

PointerArray* nav_points() { return ptr<PointerArray>(ref<addr>(original::kNavPoints)); }
NavPoint* nav_point(uint32_t index) {
    const PointerArray* const points = nav_points();
    return int32_t(index) < int32_t(points->count) ? static_cast<NavPoint*>(points->items.get()[index].get()) : nullptr;
}
const uint16_t* nav_links() { return ptr<const uint16_t>(ref<addr>(original::kNavLinks)); }
const uint16_t* nav_second_links() { return ptr<const uint16_t>(ref<addr>(original::kNavSecondLinks)); }
PointerArray* nav_maps() { return ptr<PointerArray>(ref<addr>(original::kNavMaps)); }
int nearer_point(NavPoint* p, NearestPoint* n) {
    measure(p, n);
    return 1;
}
int nearer_point_of_kind(NavPoint* p, NearestPoint* n) {
    if (p->kind == n->kind) measure(p, n);
    return 1;
}
} // namespace xmn::zge
