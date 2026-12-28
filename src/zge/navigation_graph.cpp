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
    float unknown_0c[4];
    uint32_t unknown_1c, value_bytes;
    float radius, unknown_28;
    uint16_t unknown_2e, unknown_30;
    uint8_t unknown_32, unknown_33, unused[2];
};
static_assert(sizeof(OldRecord) == 0x34);
constexpr uint32_t kRecordBytes = 0x34;

struct SearchHeap {                                      // "zbinHeap": entry 0 stays empty
    uint32_t capacity, used, unknown_08;
    addr entries;                                        // 8 bytes each
};
static_assert(sizeof(SearchHeap) == 0x10);

addr allocate(uint32_t bytes) { return bytes ? guest::to_guest(engine_heap().allocate(16, bytes)) : 0; }
void start_heap(SearchHeap& heap, uint32_t capacity) {
    heap.entries = allocate(capacity * 8 + 8);
    heap.capacity = capacity;
    heap.unknown_08 = 0;
    heap.used = 0;
    ref<uint32_t>(heap.entries) = 0;
    ref<uint32_t>(heap.entries + 4) = 0;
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
            std::memcpy(p->unknown_0c, o.unknown_0c, sizeof p->unknown_0c);
            p->unknown_2e = o.unknown_2e;
            p->unknown_30 = o.unknown_30;
            p->radius = o.radius;
            p->unknown_28 = o.unknown_28;
            p->unknown_32 = o.unknown_32;
            p->unknown_33 = o.unknown_33;
            p->unknown_1c = o.unknown_1c;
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
        p->unknown_38 = 0;
        append(ptr<PointerArray>(ref<addr>(original::kNavPoints)), p);
    }

    ref<uint16_t>(original::kNavLinkCount) = header->links;
    ref<uint16_t>(original::kNavSecondLinkCount) = header->second_links;
    if (header->links) ref<addr>(original::kNavLinks) = allocate(header->links * 2u);
    if (header->second_links) ref<addr>(original::kNavSecondLinks) = allocate(header->second_links * 2u);
    read_links(r, ref<addr>(original::kNavLinks), header->links);
    read_links(r, ref<addr>(original::kNavSecondLinks), header->second_links);

    // What the search for a way needs: two heaps of the open points and three words for each point.
    const uint32_t points = header->points, capacity = points < 10 ? 10 : points;
    ref<uint32_t>(original::kNavSearchUnknown) = 0;
    start_heap(ref<SearchHeap>(original::kNavFirstHeap), capacity);
    ref<addr>(original::kNavFirstWords) = allocate(points * 4);
    ref<addr>(original::kNavSecondWords) = allocate(points * 4);
    start_heap(ref<SearchHeap>(original::kNavSecondHeap), capacity);
    ref<addr>(original::kNavThirdWords) = allocate(points * 4);
    return 1;
}
int nearer_point(NavPoint* p, NearestPoint* n) {
    measure(p, n);
    return 1;
}
int nearer_point_of_kind(NavPoint* p, NearestPoint* n) {
    if (p->kind == n->kind) measure(p, n);
    return 1;
}
} // namespace xmn::zge
