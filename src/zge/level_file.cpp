// Reads the file of a level (zIFF, see chunk_file.h): the header with the size of its sectors, the materials, the objects with their places,
// and the geometries in geometry_file.cpp. One GeometryReading goes from handler to handler; a level and a model have the same static one.
#include "zge/chunk_file.h"
#include "zge/drawable.h"
#include "zge/geometry.h"
#include "zge/geometry_file.h"
#include "zge/graphic_object.h"
#include "zge/level.h"
#include "zge/material.h"
#include "zge/memory.h"
#include "zge/model.h"
#include "zge/original.h"
#include <array>
#include <cstddef>
#include <cstring>
#include <utility>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
int read_other_file(ChunkReader*, void*);
int read_packed(ChunkReader*, void*);
MaterialSet* create_material_set(uint32_t count);
namespace {
constexpr addr kReading = 0x49cf0f8, kWaitingObjects = 0x49cf150, kReadersReady = 0x49cf0f0, kObjectPool = 0x49cdd24, kGeometryPool = 0x4a453ec;
constexpr addr kTextureCreated = 0x4a9cea8, kReadsLevel = 0x4a9ce84, kMaterialRead = 0x4a56890, kMadeModel = 0x4a474a0; // the first and the third: who is told
constexpr addr kNoteTexture = 0x446f10, kNoteMaterial = 0x446b70, kReleaseGeometryOf = 0x446690, kMakeModelFor = 0x45b910;
constexpr uint32_t kMostMaterials = 256;
addr exchange(addr place, addr to) { return std::exchange(ref<addr>(place), to); }
GeometryReading* start_reading(void* context) {
    auto* const r = ptr<GeometryReading>(kReading);
    std::memset(static_cast<void*>(r), 0, sizeof *r + 4);
    r->context = guest::to_guest(context);
    return r;
}
int read_children(ChunkReader* r, void* context) {
    if (!enter_chunk(r)) return 0;
    {
        const port::Deeper inner(16);
        read_chunks(r, context);
    }
    leave_chunk(r);
    return 1;
}
void put(MaterialSet* s, uint32_t place, Material* m) {
    auto& at = reinterpret_cast<Ptr<Material>*>(s + 1)[place];
    if (at) {
        release(at.get());
        at->set = {};
    }
    at = ptr_to(m);
    m->set = ptr_to(s);
    ++m->users;
    s->flags |= 8;
}
// The first of a pool whose number, at this place, is the wanted one.
template <class T> T* find_by_id(addr pool, uint32_t place, uint32_t id) {
    const auto* const p = ptr<Pool>(ref<addr>(pool));
    for (Link* l = p ? p->used.first.get() : nullptr; l; l = l->next.get())
        if (auto* const e = static_cast<PoolLink*>(l) + 1; ref<uint32_t>(guest::to_guest(e) + place) == id) return reinterpret_cast<T*>(e);
    return nullptr;
}
} // namespace

// ---- materials --------------------------------------------------------------------------------------------------------------------------------
void make_room_for_materials(GeometryReading* g, uint32_t count) {
    Heap& h = engine_heap();
    const auto table = [&] { return AnyPtr{count ? guest::to_guest(allocate_zeroed(&h, 1, count * 4)) : 0}; };
    g->materials = table();
    g->other_materials = table();
    g->next_material = g->materials.value;
    g->material_count = count;
}
void release_materials_of_level() {
    auto& g = ref<GeometryReading>(kReading);
    if (!g.materials) return;
    for (int32_t i = 0; i < int32_t(g.material_count); ++i)
        for (const AnyPtr table : {g.materials, g.other_materials}) if (Material* const m = static_cast<Ptr<Material>*>(table.get())[i].get()) release(m);
    engine_heap().release(g.materials.get());
    g.materials = {};
    engine_heap().release(g.other_materials.get());
    g.other_materials = {};
}
int note_material(Material* m, GeometryReading* g) {
    ref<Ptr<Material>>(g->next_material) = ptr_to(m);
    g->next_material += 4;
    return 1;
}
int read_material_list(ChunkReader* r, GeometryReading* g) { // SMTL: of the whole level
    const addr before = exchange(kMaterialRead, kNoteMaterial);
    g->next_material = 0;
    read_children(r, g);
    ref<addr>(kMaterialRead) = before;
    return 1;
}
int read_material_count(ChunkReader* r, GeometryReading* g) {
    const port::Temporary<uint32_t> count;
    r->read_all(&*count);
    make_room_for_materials(g, uint16_t(*count));
    return 1;
}
int read_material_numbers(ChunkReader* r, GeometryReading* g) { // TMT2: which ones of the level a mesh has
    const uint32_t bytes = r->level->child_bytes;
    auto* const numbers = static_cast<uint16_t*>(bytes ? engine_heap().allocate_high(16, bytes) : nullptr);
    r->read_all(numbers);
    if (!numbers) return 1;                              // an empty chunk: the original reads in front of address 0
    uint32_t count = bytes / 2;
    if (numbers[count - 1] == 0xffff) --count;           // to fill up four bytes
    MaterialSet* const s = create_material_set(count);
    s->count = uint16_t(count);
    for (uint32_t i = 0; i < count; ++i) put(s, i, static_cast<Ptr<Material>*>(g->materials.get())[numbers[i]].get());
    add_material_set(g->mesh.get(), s);
    engine_heap().release(numbers);
    return 1;
}
int read_materials_of_mesh(ChunkReader* r, GeometryReading* g) { // TMTB: its own ones
    const port::Temporary<std::array<Ptr<Material>, kMostMaterials>> list;
    g->next_material = guest::to_guest(&*list);
    g->materials = {};
    g->material_count = kMostMaterials;
    const addr before = exchange(kMaterialRead, kNoteMaterial);
    read_children(r, g);
    ref<addr>(kMaterialRead) = before;
    const uint32_t count = (g->next_material - guest::to_guest(&*list)) / 4;
    MaterialSet* const s = create_material_set(count);
    s->count = uint16_t(count);
    for (uint32_t i = 0; i < count; ++i) {
        Material* const m = (*list)[i].get();
        put(s, i, m);
        release(m);                                      // the set alone has it now
    }
    add_material_set(g->mesh.get(), s);
    return 1;
}
int note_texture(Texture* t, const uint32_t* created) {
    if (!created[1]) return 1;
    if (LevelGrid* const g = level_grid()) append(g->textures.get(), t);
    if (ref<uint32_t>(original::kNotesObjects)) append(ptr<PointerArray>(ref<addr>(original::kNotedObjects)), ptr(guest::to_guest(t) | 3));
    return 1;
}

// ---- the whole --------------------------------------------------------------------------------------------------------------------------------
int read_level(ChunkReader* r, void* context) {          // TERR
    start_reading(context);
    const addr texture_call = exchange(kTextureCreated, kNoteTexture), reads_level = exchange(kReadsLevel, 1);
    if (!read_children(r, ptr(kReading))) return 0;
    visit_objects(VisitItem{kMakeModelFor}, nullptr);
    ref<addr>(kReadsLevel) = reads_level;
    ref<addr>(kTextureCreated) = texture_call;
    release_materials_of_level();
    return 1;
}
int read_level_header(ChunkReader* r, GeometryReading* g) {
    struct Header { float sector[3], low[3], high[3]; };
    const port::Temporary<Header> h;
    r->read_all(&*h);
    const port::Temporary<Vector> sector;
    const port::Temporary<Box> box;
    *sector = {h->sector[0], h->sector[1], h->sector[2], 1};
    box->low = {h->low[0], h->low[1], h->low[2], 1};
    box->high = {h->high[0], h->high[1], h->high[2], 1};
    LevelGrid* const level = create_level(&*box, &*sector);
    if (!level) return 0;
    g->level = ptr_to(level);
    return 1;
}
int release_geometry_of(GraphicObject* o, void*) {
    release(o->geometry.get());
    return 1;
}
int read_model(ChunkReader* r, addr* model) {            // MODL: a tree of objects that becomes one model
    const addr texture_call = exchange(kTextureCreated, kNoteTexture);
    GeometryReading* const g = start_reading(nullptr);
    if (!read_children(r, g)) return 0;
    GraphicObject* const top = topmost(g->object.get());
    visit_tree(top, VisitGraphic{kReleaseGeometryOf}, nullptr); // the objects are their only users from now on
    make_model(nullptr, top, 0);
    *model = ref<addr>(kMadeModel);
    ref<addr>(kTextureCreated) = texture_call;
    return 1;
}

// ---- objects ----------------------------------------------------------------------------------------------------------------------------------
int read_object(ChunkReader* r, GeometryReading* g) {    // TGIH
    struct Record {
        enum Flag : uint32_t { HasZone = 1 << 11, NoZone = 1 << 16 };
        uint32_t flags;
        uint8_t detail, look;                            // look: six bits of the one of the object, from the fourth on
        uint16_t group;
        float turn[4], place[3];
        float unknown_24[6];
        uint32_t name, geometry, parent, id, zone;       // parent: id of an object that came before, or 0. zone: name
        char text[32];
    };
    static_assert(offsetof(Record, name) == 0x3c);
    constexpr uint32_t kIdentity = 0x80, kMode = 7 << 15, kEverywhereMode = 4 << 15, kZoneByName = 0x10, kNoZone = 0x20, kFlatShadow = 1 << 17;
    constexpr uint32_t kEverywhere = 0x40000000, kNeverListed = 0x80000000, kThrows = 8, kLookBits = 0x3f0, kIdPlace = 0x19e;
    const port::Temporary<Record> record;
    r->read_all(&*record);
    const Record& f = *record;
    Geometry* const geometry = find_by_id<Geometry>(kGeometryPool, offsetof(Geometry, id), f.geometry);
    GraphicObject* const o = create_object(geometry, NoBody);
    if (!o) return 0;
    if (!geometry) {                                     // its geometry comes later, see give_geometries()
        geometry_id(o) = f.geometry;
        append(ptr<PointerArray>(ref<addr>(kWaitingObjects)), o);
    }
    // Bits of the file become bits of the object.
    const auto take = [&](uint32_t& to, uint32_t from_bit, uint32_t to_bit, uint32_t bits = 1) {
        const uint32_t mask = ((1u << bits) - 1) << to_bit;
        to = (to & ~mask) | ((f.flags >> from_bit << to_bit) & mask);
    };
    take(o->flags, 0, 0, 8);
    take(o->draw_flags, 3, 6);
    take(o->flags, 17, 8);
    take(o->draw_flags, 8, 1, 2);
    take(o->draw_flags, 12, 7, 2);
    take(o->draw_flags, 18, 14);
    o->flags = (o->flags & 0xfc0003ff) | uint32_t(f.group) << 10;
    take(o->draw_flags, 23, 10, 4);
    take(o->draw_flags, 20, 15, 3);
    if (!(o->flags & kThrows)) o->look &= ~kFlatShadow;
    ref<uint32_t>(guest::to_guest(o) + kIdPlace) = f.id;
    const size_t length = strnlen(f.text, sizeof f.text - 1);
    std::memset(o->text, 0, sizeof f.text - 1);
    std::memcpy(o->text, f.text, length);
    o->name = f.name;
    if (f.zone) {
        o->zone = f.zone;
        take(o->draw_flags, 11, 5);
        o->draw_flags |= kZoneByName;
    }
    if (f.flags & Record::NoZone) {
        o->draw_flags |= kNoZone;
        o->zone = 0;
    }
    const port::Temporary<Matrix> matrix;
    if (o->draw_flags & kIdentity) *matrix = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    else set_axes(&*matrix, {f.turn[0], f.turn[1], f.turn[2], f.turn[3]});
    for (uint32_t i = 0; i < 3; ++i) (&matrix->row[3].x)[i] = f.place[i];
    o->flags |= kNeverListed;
    set_matrix(o, &*matrix);
    take(o->draw_flags, 10, 3);
    if (o->flags & 0x10 || (o->draw_flags & kMode) == kEverywhereMode) o->flags |= kEverywhere;
    if (!f.parent) {
        hand_down(o);
        find_box(o);
        add_to_level(o);
    } else {
        attach(find_by_id<GraphicObject>(kObjectPool, kIdPlace, f.parent), o);
        hand_down(topmost(o));
        find_box(o);
    }
    set_detail(o, f.detail);
    o->look = (o->look & ~kLookBits) | ((uint32_t(f.look) << 4) & kLookBits);
    g->object = ptr_to(o);
    return 1;
}
int read_object_values(ChunkReader* r, GeometryReading* g) { // TGIT
    Buffer* const b = read_buffer(r);
    if (!b) return 1;
    b->form.form &= ~3u;
    const auto drop = [](Buffer* old) { if (!--old->users) engine_heap().release(old); };
    AnyPtr& values = g->object->values;
    if (values) drop(static_cast<Buffer*>(values.get()));
    values = {guest::to_guest(b)};
    ++b->users;
    drop(b);
    return 1;
}
int read_bone_names_of_mesh(ChunkReader* r, GeometryReading* g) { // TGBP
    struct Name { uint16_t length; char text[38]; };
    constexpr uint32_t kNames = 9;                       // number of the part
    const uint32_t bytes = r->level->child_bytes;
    auto* const file = static_cast<uint8_t*>(bytes ? engine_heap().allocate_high(16, bytes) : nullptr);
    r->read_all(file);
    if (!file) return 1;                                   // an empty chunk: the original reads through address 0
    Mesh* const m = g->mesh.get();
    uint16_t count;
    std::memcpy(&count, file, 2);
    const uint32_t size = uint32_t(sizeof(MeshData)) + 2 + count * uint32_t(sizeof(Name));
    auto* const d = static_cast<MeshData*>(engine_heap().allocate(16, size));
    d->bytes = size;
    d->indices = 0;
    d->users = 1;
    d->kind = 8;
    m->parts_0a[kNames] = guest::to_guest(d);
    auto* const values = reinterpret_cast<uint8_t*>(d + 1);
    std::memcpy(values, &count, 2);
    const uint8_t* from = file + 2;
    for (uint32_t i = 0; i < count; ++i) {
        auto* const n = reinterpret_cast<Name*>(values + 2 + i * sizeof(Name));
        std::memcpy(&n->length, from, 2);
        from += 2;
        std::memcpy(n->text, from, n->length);
        from += n->length;
    }
    engine_heap().release(file);
    return 1;
}

int start_level_files() {
    struct Reader { char id[5]; addr read; };
    static constexpr Reader kReaders[] = {
    {"TERR", 0x446600}, {"TEHD", 0x446750}, {"MODL", 0x4466b0}, {"ZLZO", 0x446f60}, {"ZFTX", 0x446850}, {"ZFGE", 0x446850},
    {"ZFIS", 0x446850}, {"ZFAN", 0x446850}, {"TMTB", 0x446b90}, {"SMTL", 0x446870}, {"SMTH", 0x4468c0}, {"TMT2", 0x446920},
    {"TGIN", 0x4b6ae0}, {"TGIH", 0x447010}, {"TGIT", 0x446f80}, {"TGEO", 0x447670}, {"TGHD", 0x4476c0}, {"TGFR", 0x447780},
    {"TGLO", 0x4478f0}, {"TGTD", 0x447860}, {"TGPT", 0x447a00}, {"TGPH", 0x447a60}, {"TGVP", 0x447de0}, {"TGVN", 0x447f40},
    {"TGVC", 0x447ff0}, {"TGVU", 0x4480b0}, {"TGVI", 0x448170}, {"TGPB", 0x4481f0}, {"TIVC", 0x448070}, {"TIVN", 0x447fa0},
    {"TIVU", 0x448130}, {"TIDA", 0x447c30}, {"TII8", 0x447cc0}, {"TII6", 0x447d50}, {"TGVT", 0x4486f0}, {"TGFP", 0x4482c0},
    {"TGFN", 0x448380}, {"TGFM", 0x448470}, {"TGFE", 0x4486b0}, {"TGFV", 0x4486f0}, {"TGFT", 0x4486d0}, {"TIFN", 0x448420},
    {"TGBP", 0x446ce0},
    };
    ref<uint32_t>(kReadersReady) = 1;
    ref<Ptr<PointerArray>>(kWaitingObjects) = ptr_to(create_array(128));
    for (const Reader& k : kReaders) add_chunk_handler(chunk_id(k.id), k.read);
    return 1;
}
} // namespace xmn::zge
