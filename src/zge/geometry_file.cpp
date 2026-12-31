// The chunks of a geometry in .geo files and scenes; docs/formats.md describes them.
#include "zge/chunk_file.h"
#include "zge/geometry.h"
#include "zge/geometry_file.h"
#include "zge/graphic_object.h"
#include "zge/memory.h"
#include "zge/original.h"
#include <cstring>
#include <utility>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr addr kGeometryRead = 0x49cf14c, kPictures = 0x4a453f8, kPictureCount = 0x4aaf4c4, kWaiting = 0x49cf150, kGeometryPool = 0x4a453ec;
constexpr uint32_t kMostPictures = 32;
Mesh* mesh(const GeometryReading* r) { return r->mesh.get(); }
void* temporary(uint32_t bytes) { return bytes ? engine_heap().allocate_high(16, bytes) : nullptr; }
void drop(AnyPtr* p) { engine_heap().release(p->get()); *p = {}; }
// The rest of the chunk becomes a part of the mesh as it is.
template <class T = uint8_t> T* read_part(ChunkReader* r, Mesh* m, uint32_t part, uint32_t bytes) {
    auto* const values = static_cast<T*>(create_part(bytes, m, part, 0));
    r->read_all(values);
    return values;
}
template <class T = uint8_t> T* read_part(ChunkReader* r, Mesh* m, uint32_t part) { return read_part<T>(r, m, part, r->level->child_bytes); }
// Table and indices of a part.
int read_indexed(ChunkReader* r, GeometryReading* g, uint32_t part) {
    if (!enter_chunk(r)) return 0;
    {
        const port::Deeper inner(16);
        read_chunks(r, g);
    }
    leave_chunk(r);
    return finish_table(part, g);
}
int read_table(ChunkReader* r, uint32_t* bytes, AnyPtr* to) {
    *bytes = r->level->child_bytes;
    to->value = guest::to_guest(temporary(*bytes));
    r->read_all(to->get());
    return 1;
}
} // namespace

addr exchange_geometry_call(addr f) { return std::exchange(ref<addr>(kGeometryRead), f); }
int read_geometry(ChunkReader* r, GeometryReading* g) {
    int result;
    {
        const port::Deeper inner(16);
        result = read_inner(r, g);
    }
    if (result) {
        if (const Callback<void(Geometry*, uint32_t)> read{ref<addr>(kGeometryRead)}) read.at_depth(20, g->geometry.get(), 0u);
        prepare(g->geometry.get());
    }
    g->geometry = {};
    return result;
}
int read_geometry_header(ChunkReader* r, GeometryReading* reading) {
    struct Header { float low[3], high[3]; uint32_t id; char name[32]; uint32_t id_54, part_name; };
    Geometry* const g = create_geometry();
    if (!g) return 0;
    const port::Temporary<Header> h;
    r->read_all(&*h);
    auto* const box = ptr<Box>(guest::to_guest(g) + 0x10);
    box->low = {h->low[0], h->low[1], h->low[2], 1.0f};
    box->high = {h->high[0], h->high[1], h->high[2], 1.0f};
    thicken(box);
    g->id = h->id;
    g->id_54 = h->id_54;
    std::strncpy(g->name, h->name, sizeof g->name);
    g->part_name = h->part_name;
    reading->geometry = ptr_to(g);
    return 1;
}
int read_detail(ChunkReader* r, GeometryReading* reading) {
    auto* const d = static_cast<Detail*>(take(details()));
    if (!d) return 0;
    std::memset(static_cast<void*>(d), 0, sizeof(Detail));
    d->users = 1;
    struct Numbers { uint8_t kind, unknown_01, last, first; };
    const port::Temporary<Numbers> n;
    r->read_all(&*n);
    d->kind_and_count = n->kind & 15;
    d->levels = uint8_t((n->last & 15) | n->first << 4);
    add_detail(reading->geometry.get(), d);
    reading->detail = ptr_to(d);
    return 1;
}
// ---- values that belong to a geometry or a mesh ------------------------------------------------------------------------------------------
Buffer* read_buffer(ChunkReader* r) {
    const uint32_t bytes = r->level->child_bytes - 4;
    const port::Temporary<BufferForm> form;
    form->form = (bytes & 0x3ff) << 6 | 0x1000c;
    Buffer* const b = create_buffer(&*form);
    if (!b) return nullptr;
    r->read(&b->name);
    if (bytes) r->read(b + 1, bytes);
    return b;
}
int read_geometry_values(ChunkReader* r, GeometryReading* reading) {
    Buffer* const b = read_buffer(r);
    if (!b) return 1;
    b->form.form &= ~3u;
    Geometry* const g = reading->geometry.get();
    if (g->values) release(ptr<Buffer>(g->values));
    g->values = guest::to_guest(b);
    return 1;
}
int read_mesh_values(ChunkReader* r, GeometryReading* reading, uint32_t part) {
    uint32_t bytes = r->level->child_bytes - 4;
    const port::Temporary<uint32_t> name;
    r->read(&*name);
    const port::Temporary<BufferForm> form;
    r->read(&*form);
    bytes -= 8;
    uint32_t& kind = form->form;
    kind &= ~3u;
    if (part == Mesh::Buffer12) kind |= 1;
    else if (part == Mesh::Buffer14) kind |= 2;
    else if (part == Mesh::Buffer13) kind |= 3;
    Buffer* const b = create_buffer(&*form);
    if (!b) return 0;
    b->name = *name;
    r->read(b + 1, bytes);
    set_part(mesh(reading), part, guest::to_guest(b));
    reading->value_bytes[part == Mesh::Buffer14 ? 0 : part == Mesh::Buffer12 ? 1 : 2] += bytes;
    return 1;
}
int read_buffer_14(ChunkReader* r, GeometryReading* reading) { return read_mesh_values(r, reading, Mesh::Buffer14); }
int read_buffer_12(ChunkReader* r, GeometryReading* reading) { return read_mesh_values(r, reading, Mesh::Buffer12); }
int read_picture(ChunkReader* r, void*) {
    uint32_t& count = ref<uint32_t>(kPictureCount);
    if (count >= kMostPictures) return 0;
    const port::Temporary<uint32_t> rows, width;
    r->read(&*rows);
    r->read(&*width);
    const port::Temporary<BufferForm> form;
    form->form = *rows << 16 | (*width & 0x3ff) << 6 | 0xc;
    Buffer* const b = create_buffer(&*form);
    ref<Ptr<Buffer>>(kPictures + count * 4) = ptr_to(b);
    r->read(ptr(b->rows), *width * *rows);
    ++count;
    return 1;
}

// ---- meshes ------------------------------------------------------------------------------------------------------------------------------
void join(Mesh* before, Mesh* m) {
    if (m->flags & Mesh::Shadow) {
        m->next = before->next;
        before->next = guest::to_guest(m);
        return;
    }
    while (before->next) before = ptr<Mesh>(before->next);
    before->next = guest::to_guest(m);
    m->next = 0;
}
void share_pivots(Mesh* from, Mesh* to) {
    release_part(to, Mesh::Pivots);
    auto* const pivots = ptr<PointerArray>(part_of(from, Mesh::Pivots));
    if (!pivots) return;
    pivots->flags = uint16_t((pivots->flags & 0xf000) | ((pivots->flags + 1) & 0xfff));
    set_part(to, Mesh::Pivots, guest::to_guest(pivots));
}
int read_mesh(ChunkReader* r, GeometryReading* reading) {
    Mesh* const before = mesh(reading);
    if (!enter_chunk(r)) return 0;
    int result;
    {
        const port::Deeper inner(24);
        result = read_chunks(r, reading);
    }
    leave_chunk(r);
    Mesh* const m = mesh(reading);
    if (m->flags & Mesh::Shadow) {
        join(before, m);
        share_pivots(before, m);
        reading->mesh = ptr_to(before);
    }
    return result;
}
int read_mesh_header(ChunkReader* r, GeometryReading* reading) {
    struct Header { uint16_t flags; uint8_t unknown_02, unknown_03; uint16_t vertices, faces, slots; uint8_t unknown_0a, unknown_0b, bones, unknown_0d, group_count, unknown_0f; uint32_t checksum; };
    Mesh* const m = create_mesh();
    if (!m) return 0;
    const port::Temporary<Header> h;
    r->read_all(&*h);
    m->flags |= h->flags & 0xbe00;
    m->vertices = h->vertices;
    m->faces = h->faces;
    m->unknown_48 = h->unknown_0a;
    m->bones = h->bones;
    m->slots = h->slots;
    m->group_count = h->group_count;
    m->checksum = h->checksum;
    m->name = guest::to_guest(reading->geometry->name);
    m->unknown_4b = h->unknown_02 ? h->unknown_02 : 4;
    if (!(m->flags & Mesh::Shadow)) --m->users;          // a level of detail will use it
    reading->mesh = ptr_to(m);
    return 1;
}
int read_mesh_use(ChunkReader* r, GeometryReading* reading) {
    struct Record { float distance, zero; uint32_t checksum; };
    const port::Temporary<Record> record;
    r->read_all(&*record);
    Link* l = meshes() ? meshes()->used.first.get() : nullptr;
    const auto element = [](Link* link) { return reinterpret_cast<Mesh*>(static_cast<PoolLink*>(link) + 1); };
    while (l && element(l)->checksum != record->checksum) l = l->next.get();
    if (!l) return 0;
    Mesh* const m = element(l);
    Detail* const d = reading->detail.get();
    // A level for a skeleton takes only meshes for one.
    if (d->count() && ptr<Mesh>(d->uses[0]->mesh)->bones && (!m->bones || !part_of(m, Mesh::Weights))) return 1;
    auto* const u = static_cast<MeshUse*>(take(mesh_uses()));
    if (!u) return 0;
    std::memset(static_cast<void*>(u), 0, sizeof(MeshUse));
    u->users = 1;
    u->distance = record->distance;
    u->mesh = guest::to_guest(m);
    ++m->users;
    d->uses[d->count()] = ptr_to(u);
    d->kind_and_count = uint8_t(d->kind_and_count + 0x10);
    reading->use = ptr_to(u);
    return 1;
}
int read_positions(ChunkReader* r, GeometryReading* reading) {
    Mesh* const m = mesh(reading);
    const uint32_t count = m->vertices;
    auto* const to = static_cast<Vector*>(create_part(count * uint32_t(sizeof(Vector)), m, Mesh::Positions, 0));
    void* const file = temporary(r->level->child_bytes);
    r->read_all(file);
    const float* const from = static_cast<const float*>(file);
    for (uint32_t i = count; i-- > 0;) to[i] = {from[i * 3], from[i * 3 + 1], from[i * 3 + 2], 1.0f};
    engine_heap().release(file);
    return 1;
}
int read_normals(ChunkReader* r, GeometryReading* reading) { read_part(r, mesh(reading), Mesh::Normals); return 1; }
int read_part_6(ChunkReader* r, GeometryReading* reading) { read_part(r, mesh(reading), Mesh::Part6); return 1; }
int read_places(ChunkReader* r, GeometryReading* reading) { read_part(r, mesh(reading), Mesh::Places, mesh(reading)->vertices * 8u); return 1; }
int read_weights(ChunkReader* r, GeometryReading* reading) { read_part(r, mesh(reading), Mesh::Weights); return 1; }
int read_faces(ChunkReader* r, GeometryReading* reading) {
    uint8_t* const faces = read_part(r, mesh(reading), Mesh::Faces);
    for (uint32_t i = 0; i < mesh(reading)->faces; ++i) {
        uint8_t& edges = faces[i * 8 + 1];               // the highest flag stands twice
        edges = uint8_t((edges & 0xbf) | (edges >> 1 & 0x40));
    }
    return 1;
}
int read_face_normals(ChunkReader* r, GeometryReading* reading) {
    if (mesh(reading)->flags & Mesh::Shadow) read_part(r, mesh(reading), Mesh::FaceNormals);
    return 1;
}
int read_strips(ChunkReader* r, GeometryReading* reading) { read_part(r, mesh(reading), Mesh::Strips); return 1; }
int read_pivot(ChunkReader* r, GeometryReading* reading) {
    struct Record { uint32_t number; float x, y, z; };
    struct Pivot { Vector place; uint32_t bytes; uint16_t number; uint8_t unknown_16[10]; };
    const port::Temporary<Record> record;
    r->read(&*record);
    auto* const p = static_cast<Pivot*>(create_part(sizeof(Pivot), mesh(reading), Mesh::Pivots, 0));
    p->bytes = sizeof(Pivot);
    p->number = uint16_t(record->number);
    p->place = {record->x, record->y, record->z, 1.0f};
    return 1;
}
// ---- parts with a table ------------------------------------------------------------------------------------------------------------------
int read_values(ChunkReader* r, GeometryReading* reading) { return read_table(r, &reading->table_bytes, &reading->table); }
int read_indices_8(ChunkReader* r, GeometryReading* reading) { return read_table(r, &reading->index_bytes, &reading->indices_8); }
int read_indices_16(ChunkReader* r, GeometryReading* reading) { return read_table(r, &reading->index_bytes, &reading->indices_16); }
int finish_table(uint32_t part, GeometryReading* reading) {
    auto* const values = static_cast<uint8_t*>(create_part(reading->table_bytes + reading->index_bytes, mesh(reading), part, 0));
    MeshData* const d = reinterpret_cast<MeshData*>(values) - 1;
    std::memcpy(values, reading->table.get(), reading->table_bytes);
    uint8_t* const indices = values + reading->table_bytes;
    d->indices = guest::to_guest(indices);
    d->wide = !reading->indices_8;
    AnyPtr* const from = d->wide ? &reading->indices_16 : &reading->indices_8;
    std::memcpy(indices, from->get(), reading->index_bytes);
    drop(from);
    drop(&reading->table);
    return 1;
}
int read_indexed_normals(ChunkReader* r, GeometryReading* reading) { return read_indexed(r, reading, Mesh::Normals); }
int read_indexed_part_6(ChunkReader* r, GeometryReading* reading) { return read_indexed(r, reading, Mesh::Part6); }
int read_indexed_places(ChunkReader* r, GeometryReading* reading) { return read_indexed(r, reading, Mesh::Places); }
int read_indexed_face_normals(ChunkReader* r, GeometryReading* reading) { return mesh(reading)->flags & Mesh::Shadow ? read_indexed(r, reading, Mesh::FaceNormals) : 1; }

void give_geometries() {                                 // to the objects that were read before them
    for (;;) {
        PointerArray* const all = ref<Ptr<PointerArray>>(kWaiting).get();
        if (!all->count) { all->current = -1; return; }
        all->current = 0;
        auto* const o = static_cast<GraphicObject*>(all->items.get()[0].get());
        if (!o) return;
        remove_current(all);
        const uint32_t wanted = ref<uint32_t>(guest::to_guest(o) + 0x19a);
        const auto* const geometries = ptr<Pool>(ref<addr>(kGeometryPool));
        Geometry* found = nullptr;
        for (Link* l = geometries ? geometries->used.first.get() : nullptr; l && !found; l = l->next.get()) {
            auto* const g = reinterpret_cast<Geometry*>(static_cast<PoolLink*>(l) + 1);
            if (g->id == wanted) found = g;
        }
        set_geometry(o, found, NoBody);
    }
}
} // namespace xmn::zge
