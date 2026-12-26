#include "zge/zones.h"
#include "zge/camera.h"
#include "zge/chunk_file.h"
#include "zge/memory.h"
#include "zge/original.h"
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr addr kZonesOn = 0x4a912a0, kBoxCorners = 0x85d2e8;
constexpr uint32_t kMostBoxes = 128;
struct ZoneRecord { uint32_t name; float low[3], high[3]; uint32_t neighbours, flags; Quaternion turn; };
struct ZoneTables { float boxes[kMostBoxes][6]; };       // zones get their places from the end, see kFirstZone
Pool* pool() { return ptr<Pool>(ref<addr>(original::kZonePool)); }
template <class T> T* element(Link* l) { return reinterpret_cast<T*>(static_cast<PoolLink*>(l) + 1); }
void clear_tables() {
    ref<uint32_t>(original::kFirstZone) = kMostBoxes;
    ref<ZoneTables>(original::kZoneBoxes) = {};
    std::memset(ptr(original::kZones), 0, kMostBoxes * 4);
}
} // namespace

int start_zones() {
    ref<uint32_t>(kZonesOn) = 1;
    clear_tables();
    ref<addr>(original::kZonePool) = guest::to_guest(create_pool(sizeof(Zone), 64, 0, 0, 0));
    add_chunk_handler(0x5356505a, 0x4b6ae0);             // ZPVS
    add_chunk_handler(0x48535650, 0x594ff0);             // PVSH
    add_chunk_handler(0x4f535650, 0x477260);             // PVSO: read_zone()
    return 1;
}
int remove_zones() {
    while (pool() && pool()->used.first) {
        Zone* const z = element<Zone>(pool()->used.first.get());
        if (z->neighbours) engine_heap().release(z->neighbours.get());
        give_back(pool(), z);
    }
    clear_tables();
    const Pool* const cameras = ptr<Pool>(ref<addr>(original::kCameraPool));
    bool first = true;
    for (Link* l = cameras ? cameras->used.first.get() : nullptr; l; l = l->next.get()) {
        Camera* const c = element<Camera>(l);
        if (c->kind != Camera::World) continue;
        if (first) ref<addr>(original::kCurrentCamera) = guest::to_guest(c);
        first = false;
        c->zone = {};
    }
    return 1;
}
Zone* create_zone(uint32_t neighbours) {
    auto* const z = static_cast<Zone*>(take(pool()));
    if (!z) return nullptr;
    *z = {};
    if (uint32_t& free = ref<uint32_t>(original::kFirstZone)) {
        --free;
        z->box = ptr_to<const float>(ref<ZoneTables>(original::kZoneBoxes).boxes[free]);
        ptr<Ptr<Zone>>(original::kZones)[free] = ptr_to(z);
    }
    if (neighbours) {
        z->neighbour_count = uint16_t(neighbours);
        z->neighbours.value = guest::to_guest(engine_heap().allocate(16, neighbours * 4));
    }
    return z;
}
Quaternion* planes_of(const Box* box, const Matrix* place, Quaternion planes[6]) {
    Vector corners[8];
    const Vector *const r = place->row;
    for (uint32_t i = 0; i < 8; ++i) {
        const float x = (i & 1 ? box->low : box->high).x, y = (i & 2 ? box->low : box->high).y, z = (i & 4 ? box->low : box->high).z;
        const auto at = [&](float Vector::*c) { return x * r[0].*c + y * r[1].*c + (z * r[2].*c + r[3].*c); };
        corners[i] = {at(&Vector::x), at(&Vector::y), at(&Vector::z), 0};
    }
    for (int i = 0; i < 6; ++i) {
        const uint8_t* const three = ptr<uint8_t>(kBoxCorners + i * 4);
        const Vector &a = corners[three[0]], &b = corners[three[1]], &c = corners[three[2]];
        const Vector u{b.x - c.x, b.y - c.y, b.z - c.z, 0}, v{a.x - b.x, a.y - b.y, a.z - b.z, 0};
        Vector n{u.y * v.z - v.y * u.z, u.z * v.x - v.z * u.x, u.x * v.y - v.x * u.y, 0};
        normalize(&n, &n);
        planes[i] = {n.x, n.y, n.z, 0.0f - (a.z * n.z + a.y * n.y + n.x * a.x)};
    }
    return planes;
}
int read_zone(ChunkReader* r, void*) {
    const port::Temporary<ZoneRecord> f;
    r->read(&*f);
    Zone* const z = create_zone(f->neighbours);
    z->flags = uint16_t(f->flags);
    z->neighbour_count = uint16_t(f->neighbours);
    z->name = f->name;
    Box box{{f->low[0], f->low[1], f->low[2], 1.0f}, {f->high[0], f->high[1], f->high[2], 1.0f}};
    Matrix& m = z->from_world;
    m = {};
    m.row[0].x = m.row[1].y = m.row[2].z = m.row[3].w = 1.0f;
    if (!is_identity(f->turn)) {
        z->flags |= Zone::WithPlanes;
        const auto middle = [&](float Vector::*c) { return 0.0f - ((box.high.*c - box.low.*c) * 0.5f + box.low.*c); };
        const float x = middle(&Vector::x), y = middle(&Vector::y), depth = middle(&Vector::z);
        m.row[3].x = x; m.row[3].y = y; m.row[3].z = depth;
        const Box given = box;
        box_around(&z->own_box, &m, &given);
        set_axes(&m, f->turn);
        m.row[3].x = 0.0f - x; m.row[3].y = 0.0f - y; m.row[3].z = 0.0f - depth;
        box_around(&box, &m, &z->own_box);
        planes_of(&z->own_box, &m, z->planes);
    }
    auto* const to = const_cast<float*>(z->box.get());
    to[0] = box.low.x; to[1] = box.low.y; to[2] = box.low.z;
    to[3] = box.high.x; to[4] = box.high.y; to[5] = box.high.z;
    for (uint32_t i = 0; i < z->neighbour_count; ++i) r->read(&z->neighbours.get()[i], 4);
    return 1;
}
int find_neighbours() {
    const auto zone_named = [](uint32_t name) -> Zone* {
        for (Link* l = pool()->used.first.get(); l; l = l->next.get()) if (element<Zone>(l)->name == name) return element<Zone>(l);
        return nullptr;
    };
    if (pool()) for (Link* l = pool()->used.first.get(); l; l = l->next.get()) {
        const Zone& z = *element<Zone>(l);
        for (uint32_t i = z.neighbour_count; i--;) z.neighbours.get()[i] = ptr_to(zone_named(z.neighbours.get()[i].value));
    }
    return 1;
}
} // namespace xmn::zge
