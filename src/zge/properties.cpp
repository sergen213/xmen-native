#include "zge/properties.h"
#include "zge/chunk_file.h"
#include "zge/frame.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/text.h"
#include <cstdio>
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr uint32_t kHeapBytes = 0x20000, kItemsPerChunk = 0x20, kPerChunk = 0x80;
constexpr uint32_t kTextRoom = 0x20;

struct PointHeader { uint32_t bytes, id, type, name; uint16_t number, unknown_12; float place[3]; Quaternion turn; }; // of the chunk "SDPT"
static_assert(sizeof(PointHeader) == 0x30);
struct DataHeader { uint32_t bytes, first, second; };   // of the chunk "SDTD", which no file of the game holds
struct SceneData { uint32_t first, second, bytes, unknown_0c; Ptr<uint8_t> data; };
static_assert(sizeof(SceneData) == 0x14);
struct PointHandler { Callback<int(void*, ScenePoint*)> take; AnyPtr context; }; // 0: the point is not wanted

Ptr<Pool>& points() { return ref<Ptr<Pool>>(original::kScenePointPool); }
Ptr<Pool>& data_pool() { return ref<Ptr<Pool>>(original::kSceneDataPool); }
Ptr<Pool>& items() { return ref<Ptr<Pool>>(original::kScenePointItemPool); }
Heap& point_heap() { return ref<Heap>(original::kScenePointHeap); }

template <class Run> ScenePoint* each_point(Run run) {  // until run() answers
    const Pool* const pool = points().get();
    for (Link* l = pool ? pool->used.first.get() : nullptr; l; l = l->next.get()) {
        ScenePoint* const p = reinterpret_cast<ScenePoint*>(static_cast<PoolLink*>(l) + 1);
        if (run(*p)) return p;
    }
    return nullptr;
}
const PropertySet& set_at(addr set) { return ref<PropertySet>(set); }
} // namespace

// ---- property sets ------------------------------------------------------------------------------------------------------------------------------
PropertyBlock property(addr set, uint32_t block) { return set_at(set).blocks.value + (set_at(set).layout >> 6 & 0x3ff) * block; }
uint32_t kind_of_properties(addr set) { return set_at(set).kind; }
PropertyBlock properties_numbered(addr set, uint32_t face) {
    const addr numbers = set + 0x18;
    uint32_t block;
    switch (set_at(set).layout >> 2 & 0xf) {
    case 0: block = ref<uint8_t>(numbers + face); if (block == 0xff) return 0; break;
    case 1: block = ref<uint16_t>(numbers + face * 2); if (block == 0xffff) return 0; break;
    default: return 0;
    }
    return property(set, block);
}
bool has_property(PropertyBlock block, uint32_t, uint32_t bit) { return ref<uint8_t>(block + (bit >> 3)) >> (bit & 7) & 1; }
void set_flag_byte(PropertyBlock block, uint32_t, uint32_t bit, uint32_t value) { ref<uint8_t>(block + (bit >> 3)) = uint8_t(value); }
uint8_t flag_property(PropertyBlock block, uint32_t, uint32_t at) { return ref<uint8_t>(block + at); }
uint32_t whole_property(PropertyBlock block, uint32_t, uint32_t at) { return ref<uint32_t>(block + at); }
void set_number_property(PropertyBlock block, uint32_t, uint32_t at, uint32_t value) { ref<uint32_t>(block + at) = value; }
float number_property(PropertyBlock block, uint32_t, uint32_t at) { return ref<float>(block + at); }
uint32_t* color_property(PropertyBlock block, uint32_t, uint32_t at, uint32_t* to) {
    *to = ref<uint32_t>(block + at);
    return to;
}
Vector* place_property(PropertyBlock block, uint32_t, uint32_t at, Vector* to) {
    std::memcpy(&to->x, ptr(block + at), 12);
    to->w = 0;
    return to;
}
char* text_property(PropertyBlock block, uint32_t, uint32_t at, char* to) {
    std::strncpy(to, ptr<const char>(block + at), kTextRoom);
    to[kTextRoom - 1] = 0;
    return to;
}

// ---- scene points ---------------------------------------------------------------------------------------------------------------------------
int create_scene_point_pools() {
    if (!points()) points() = ptr_to(create_pool(sizeof(ScenePoint), kPerChunk, 0, 0, 0));
    if (!data_pool()) data_pool() = ptr_to(create_pool(sizeof(SceneData), kPerChunk, 0, 0, 0));
    return 1;
}
int start_scene_points() {
    const addr memory = guest::to_guest(engine_heap().allocate(16, kHeapBytes));
    ref<addr>(original::kScenePointHeapMemory) = memory;
    point_heap().create(memory, memory + kHeapBytes, "ScenePts Heap");
    ref<uint32_t>(original::kScenePointCall) = 0;
    points() = {};
    data_pool() = {};
    items() = {};
    ref<PointHandler>(original::kScenePointCallback).take = {};
    create_scene_point_pools();
    add_chunk_handler(chunk_id("ZFSD"), original::kReadSceneFile);
    add_chunk_handler(chunk_id("SDPT"), original::kReadScenePoint);
    add_chunk_handler(chunk_id("SDTD"), original::kReadSceneData);
    return 1;
}
int end_scene_points() {
    if (auto& call = ref<Ptr<FrameCall>>(original::kScenePointCall); call) {
        remove_frame_call(call.get());
        call = {};
    }
    ref<uint32_t>(original::kScenePointUnknown) = 0;
    for (Ptr<Pool>* const pool : {&points(), &data_pool(), &items()}) {
        if (!*pool) continue;
        destroy(pool->get());
        *pool = {};
    }
    if (addr& memory = ref<addr>(original::kScenePointHeapMemory); memory) {
        point_heap().close();
        engine_heap().release(ptr(memory));
        memory = 0;
    }
    return 1;
}
void forget_scene_points() {
    for (const Ptr<Pool>* const pool : {&points(), &data_pool()}) {
        if (*pool) give_back_all(pool->get());
        drop_empty_chunks(pool->get());                 // the original also asks this of a pool that is not there
    }
    if (items()) {
        destroy(items().get());
        items() = {};
    }
    point_heap().reset();
    create_scene_point_pools();
}
int read_scene_point(ChunkReader* r) {
    const port::Temporary<PointHeader> header;          // files are read into the memory of the game
    r->read(&*header);
    const PointHeader& h = *header;
    auto* const p = static_cast<ScenePoint*>(take(points().get()));
    std::memset(static_cast<void*>(p), 0, sizeof *p);
    p->type = h.type;
    p->name = h.name;
    p->number = h.number;
    p->label = ref<uint32_t>(original::kLevelNumber) << 24 | h.id;
    p->place = {h.place[0], h.place[1], h.place[2], 1};
    p->turn = h.turn;
    if (r->level->child_bytes != h.bytes) {
        // Behind the header: the name of the class, then the values.
        const uint32_t bytes = r->level->child_bytes - h.bytes - 4;
        r->read(&p->class_name);
        if (bytes) {
            p->values = guest::to_guest(point_heap().allocate(16, bytes));
            p->values_bytes = bytes & 0xffff;
            r->read(ptr(p->values), bytes);
        }
    }
    const PointHandler& handler = ref<PointHandler>(original::kScenePointCallback);
    if (handler.take && !handler.take(handler.context.get(), p)) give_back(points().get(), p);
    return 1;
}
int read_scene_data(ChunkReader* r) {
    const port::Temporary<DataHeader> header;
    r->read(&*header);
    const DataHeader& h = *header;
    auto* const d = static_cast<SceneData*>(take(data_pool().get()));
    d->first = h.first;
    d->second = h.second;
    d->data = {};
    if (r->level->child_bytes != h.bytes) {
        const uint32_t bytes = r->level->child_bytes - h.bytes - 4;
        d->data = ptr_to(static_cast<uint8_t*>(point_heap().allocate(16, bytes)));
        d->bytes = bytes;
        r->read(&d->unknown_0c);
        r->read(d->data.get(), bytes);
    }
    return 1;
}
ScenePoint* find_place(uint32_t type, uint32_t name, uint32_t number) {
    return each_point([=](const ScenePoint& p) { return (p.type == type || !type) && (p.name == name || !name) && p.number == number; });
}
ScenePoint* place_of_name(uint32_t type, uint32_t name) {
    return each_point([=](const ScenePoint& p) {
        if (p.type != type) return false;
        if (!p.number && p.name == name) return true;
        char digits[16];
        std::snprintf(digits, sizeof digits, "%05d", p.number);
        for (int i = 4; i >= 0; --i) if (name_hash(p.name, digits + i) == name) return true;
        return false;
    });
}
uint16_t collect_objects(List* to, uint32_t type, uint32_t name) {
    uint32_t count = 0;
    *to = {};
    each_point([&](ScenePoint& p) {
        if ((type && p.type != type) || (name && p.name != name)) return false;
        if (!items()) items() = ptr_to(create_pool(sizeof(ScenePointItem), kItemsPerChunk, 0, 0, 0));
        auto* const item = static_cast<ScenePointItem*>(take(items().get()));
        item->point = ptr_to(&p);
        push_back(to, item);
        ++count;
        return false;
    });
    return uint16_t(count);
}
void forget_objects(List* l) {
    Pool* const pool = items().get();
    while (Link* const item = l->first.get()) {
        remove(l, item);
        give_back(pool, item);
    }
}
} // namespace xmn::zge
