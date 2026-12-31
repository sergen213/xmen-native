#include "zge/level_grid.h"
#include "zge/memory.h"
#include "zge/original.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr float kMargin = 0.001f;
constexpr float kLargestLight = 20;                     // a wider one is only found this near
constexpr int32_t kMostSectors = 512;                   // of one object
constexpr uint32_t kAlwaysVisible = 0x40000000;         // GraphicObject::flags
enum Mark : uint32_t { KnownMark = 0x80000, IsMark = 0x100000 }; // GraphicObject::draw_flags

Ptr<Sector>* place_of(const LevelGrid* g, int32_t x, int32_t y, int32_t z) { return &g->sectors.get()[(g->count[1] * x + y) * g->count[2] + z]; }
template <class Do> void each_place(const LevelGrid* g, const SectorRange& r, Do run) {
    const int32_t nx = g->count[0], ny = g->count[1], nz = g->count[2];
    for (int32_t x = std::max(r.x.from, 0); x <= r.x.to && x < nx; ++x)
        for (int32_t y = std::max(r.y.from, 0); y <= r.y.to && y < ny; ++y)
            for (int32_t z = std::max(r.z.from, 0); z <= r.z.to && z < nz; ++z)
                if (!run(x, y, z)) return;
}
// Into the list of every sector, or out of it. A sector is made even when there is nothing to take out.
void put(LevelGrid* g, const SectorRange& r, Ptr<PointerArray> Sector::*list, uint32_t room, void* item, uint32_t add) {
    each_place(g, r, [&](int32_t x, int32_t y, int32_t z) {
        Sector* s = place_of(g, x, y, z)->get();
        if (!s) s = create_sector(g, x, y, z);
        if (add) {
            if (!(s->*list)) s->*list = ptr_to(create_array_of_blocks(room));
            append((s->*list).get(), item);
        } else if (PointerArray* const a = (s->*list).get()) {
            for (int32_t i = 0; i < a->count; ++i) if (a->items.get()[i].get() == item) { remove_at(a, i); break; }
        }
        return true;
    });
}
bool holds(const float* box, const Box& b) {
    return b.low.x >= box[0] && box[3] >= b.high.x && b.low.y >= box[1] && box[4] >= b.high.y && b.low.z >= box[2] && box[5] >= b.high.z;
}
bool holds(const float* box, const Vector& v) { return v.x >= box[0] && box[3] >= v.x && v.y >= box[1] && box[4] >= v.y && v.z >= box[2] && box[5] >= v.z; }
template <class Inside> bool holds(const Zone* z, const Inside& what) { return holds(z->box.get(), what) && (!(z->flags & Zone::WithPlanes) || is_inside(z->planes, &what)); }
uint32_t& look_number(uint32_t look) { return ref<uint32_t>(original::kLook + look * 4); }
void leave_out_from(uint32_t look, const Zone* z) {
    if (!z) return;
    for (uint32_t i = z->unseen_count; i-- > 0;)
        if (Zone* const n = z->unseen.get()[i].get()) n->left_out[look] = n->flags & Zone::NeverLeftOut ? 0 : look_number(look);
}
} // namespace

uint32_t look_index() { return ref<uint32_t>(original::kLookIndex); }
bool is_left_out(const Zone* z) {
    const uint32_t look = look_index();
    return z->left_out[look] == look_number(look) || z->flags & Zone::AlwaysLeftOut;
}

LevelGrid* level_grid() { return ptr<LevelGrid>(ref<addr>(original::kLevelGrid)); }
void sectors_of(SectorRange* to, const Box* b) {
    const LevelGrid& g = *level_grid();
    const auto one = [&](float Vector::*c, int32_t count) {
        const int32_t from = int32_t(g.inverse.*c * (b->low.*c - g.low.*c)), last = int32_t(((b->high.*c - g.low.*c) - kMargin) * g.inverse.*c);
        return std::pair(from < 0 ? 0 : from, last > count - 1 ? count - 1 : last);
    };
    const auto [x0, x1] = one(&Vector::x, g.count[0]);
    const auto [y0, y1] = one(&Vector::y, g.count[1]);
    const auto [z0, z1] = one(&Vector::z, g.count[2]);
    *to = {{x0, x1}, {y0, y1}, {z0, z1}};
}
Sector* create_sector(LevelGrid* g, int32_t x, int32_t y, int32_t z) {
    auto* const s = static_cast<Sector*>(take(static_cast<Pool*>(g->sector_pool.get())));
    *place_of(g, x, y, z) = ptr_to(s);
    s->low.x = float(x) * g->size.x + g->low.x;
    s->low.y = float(y) * g->size.y + g->low.y;
    s->low.z = float(z) * g->size.z + g->low.z;
    s->high.x = float(x + 1) * g->size.x + g->low.x;
    s->high.y = float(y + 1) * g->size.y + g->low.y;
    s->high.z = float(z + 1) * g->size.z + g->low.z;
    const auto middle = [&](float Vector::*c) { return (s->high.*c - s->low.*c) * 0.5f + s->low.*c; };
    s->middle.x = middle(&Vector::x);
    s->middle.y = middle(&Vector::y);
    s->middle.z = middle(&Vector::z);
    const x87 dx = s->high.x - s->middle.x, dy = s->high.y - s->middle.y, dz = s->high.z - s->middle.z;
    s->middle.w = float(square_root(dz * dz + dx * dx + dy * dy));
    s->objects = s->lights = s->unknown_38 = {};
    s->zone = ptr_to(zone_of(s, nullptr));
    return s;
}
int create_sectors(LevelGrid* g) {
    const uint32_t bytes = uint32_t(g->count[2] * g->count[1] * g->count[0]) * 4;
    g->sectors = {guest::to_guest(bytes ? allocate_zeroed(&engine_heap(), 1, bytes) : nullptr)};
    return 1;
}
int destroy_sector(Sector* s, const LevelGrid* g) {
    const auto number = [&](float Vector::*c) { return int32_t(float((x87(s->low.*c) - x87(g->low.*c)) / x87(g->size.*c) + x87(0.01f))); };
    destroy_sector_at(s, g, number(&Vector::x), number(&Vector::y), number(&Vector::z));
    return 1;
}
void destroy_sector_at(Sector* s, const LevelGrid* g, int32_t x, int32_t y, int32_t z) {
    for (Ptr<PointerArray>* const a : {&s->objects, &s->lights, &s->unknown_38}) {
        if (*a) destroy(a->get());
        *a = {};
    }
    *place_of(g, x, y, z) = {};
    give_back(static_cast<Pool*>(g->sector_pool.get()), s);
}
void find_zones_of_sectors() {
    const LevelGrid* const g = level_grid();
    for (int32_t i = 0; i < g->count[0] * g->count[1] * g->count[2]; ++i) if (Sector* const s = g->sectors.get()[i].get()) s->zone = ptr_to(zone_of(s, nullptr));
}
int visit_sectors(void* context, VisitItem visit) {
    const Pool* const pool = static_cast<Pool*>(level_grid()->sector_pool.get());
    for (Link* l = pool ? pool->used.first.get() : nullptr; l;) {
        void* const s = static_cast<PoolLink*>(l) + 1;
        l = l->next.get();
        if (!visit.at_depth(16, s, context)) return 0;
    }
    return 1;
}
int visit_sectors_in(const SectorRange* r, VisitItem visit, void* context) {
    const LevelGrid* const g = level_grid();
    int go_on = 1;
    each_place(g, *r, [&](int32_t x, int32_t y, int32_t z) {
        Sector* const s = place_of(g, x, y, z)->get();
        if (s && !visit(s, context)) go_on = 0;
        return go_on != 0;
    });
    return go_on;
}
int visit_lights(Sector* s, void* context, VisitItem visit) {
    PointerArray* a = s->lights.get();
    if (!a) return 1;
    if (a->count) {
        a->current = 0;
        do {
            void* const light = a->items.get()[a->current].get();
            if (!light) return 1;
            if (!visit(light, context)) return 0;
            a = s->lights.get();                        // a visit may take the light out
        } while (a->current >= 0 && ++a->current < a->count);
    }
    a->current = -1;
    return 1;
}
void put_into_sectors(Light* l, uint32_t add) {
    const float r = l->radius > kLargestLight ? kLargestLight : l->radius;
    const Vector& p = l->place;
    const Box box = {{p.x - r, p.y - r, p.z - r, 0}, {p.x + r, p.y + r, p.z + r, 0}};
    SectorRange range;
    sectors_of(&range, &box);
    put(level_grid(), range, &Sector::lights, 4, l, add);
}
void put_into_sectors(GraphicObject* o, uint32_t add, const SectorRange* r) {
    if (!(o->flags & kAlwaysVisible)) put(level_grid(), *r, &Sector::objects, 8, o, add);
}
void put_into_sectors(GraphicObject* o, uint32_t add) {
    SectorRange r;
    sectors_of(&r, &o->box);
    const auto count = [](const auto& c) { return std::abs(c.to - c.from) + 1; };
    if (count(r.z) * count(r.y) * count(r.x) > kMostSectors) return;
    if (!(o->draw_flags & KnownMark)) {
        o->draw_flags |= KnownMark;
        const char* const name = reinterpret_cast<const char*>(o) + 0x110;
        if (!std::strncmp(name, "AISpawn", 7) || !std::strncmp(name, "Trigger_", 8)) o->draw_flags |= IsMark;
    }
    if (!(o->draw_flags & IsMark)) put_into_sectors(o, add, &r);
}

// ---- zones ------------------------------------------------------------------------------------------------------------
int is_inside(const Quaternion* planes, const Vector* v) {
    for (int i = 0; i < 6; ++i) if (const Quaternion& p = planes[i]; 0 > p.x * v->x + p.z * v->z + p.y * v->y + p.w) return 0;
    return 1;
}
int is_inside(const Quaternion* planes, const Box* b) {
    for (uint32_t corner = 0; corner < 8; ++corner) {
        const Vector v = {(corner & 1 ? b->low : b->high).x, (corner & 2 ? b->low : b->high).y, (corner & 4 ? b->low : b->high).z, 0};
        if (!is_inside(planes, &v)) return 0;
    }
    return 1;
}
Zone* zone_of(const Box* b, const Zone* usual) {
    if (usual && holds(usual, *b)) return const_cast<Zone*>(usual);
    const Pool* const pool = ptr<Pool>(ref<addr>(original::kZonePool));
    Zone* found[4];
    int count = 0;
    for (Link* l = pool ? pool->used.first.get() : nullptr; l && count < 4; l = l->next.get()) {
        auto* const z = reinterpret_cast<Zone*>(static_cast<PoolLink*>(l) + 1);
        if (!holds(z, *b)) continue;
        if (!usual) return z;
        found[count++] = z;
    }
    if (!count) return nullptr;
    const auto left_out = [](const Zone* z) { return z->left_out[0] == look_number(0); };
    if (count > 1) for (int i = count; i-- > 0;) if (left_out(found[i]) == left_out(usual)) return found[i];
    return found[0];
}
Zone* look_from(Zone* before, const Vector* place, uint32_t look) {
    if (before && holds(before, *place)) return before;
    ++look_number(look);
    Zone* const z = zone_at(place);
    leave_out_from(look, z);
    return z;
}
void set_zone_left_out(Zone* z, uint32_t left_out, const Vector* place) {
    if (!z) return;
    z->flags = uint16_t((z->flags & ~uint32_t(Zone::NeverLeftOut)) | (left_out ? 0u : uint32_t(Zone::NeverLeftOut)));
    for (uint32_t look = 0; look < 2; ++look) {
        ++look_number(look);
        leave_out_from(look, zone_at(place));
    }
}
} // namespace xmn::zge
