#include "zge/geometry.h"
#include "zge/drawable.h"
#include "zge/graphic_object.h"
#include "zge/level.h"
#include "zge/level_grid.h"
#include "zge/material.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/renderer.h"
#include <algorithm>
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr addr kDetails = 0x4a453e0, kGeometries = 0x4a453e8, kMeshes = 0x4a47480, kUses = 0x4a568a4; // flag "ready", then the pool
constexpr addr kNoticed = 0x49cf0c8, kPictures = 0x4a453f8, kPictureCount = 0x4aaf4c4, kUnknownBlocks = 0x4aaf4c8, kStripBytes = 0x4a47488, kValueBytes = 0x85cf20;
constexpr uint32_t kMostPictures = 32, kDrawableBytes = 0x9fc, kUsers = 0xfff;
constexpr uint8_t kPlaces[Mesh::Parts] = {0x0a, 0x0e, 0x12, 0x16, 0x1a, 0x1e, 0x22, 0x26, 0x2e, 0x3a, 0x2a, 0x32, 0x5f, 0x63, 0x67, 0x36};

Pool* pool(addr at) { return ptr<Pool>(ref<addr>(at + 4)); }
int start(addr at, uint32_t bytes, addr destroy) {
    ref<uint32_t>(at) = 1;
    ref<addr>(at + 4) = guest::to_guest(create_pool(bytes, 0x300, 0, 0, destroy));
    return 1;
}
int end(addr at) {
    if (!ref<uint32_t>(at)) return 1;
    destroy(pool(at));
    ref<addr>(at + 4) = 0;
    ref<uint32_t>(at) = 0;
    return 1;
}
template <class T> T* data(addr a) { return ptr<T>(a); }
addr& place_of(const Mesh* m, uint32_t part) { return ref<addr>(guest::to_guest(m) + kPlaces[part]); }
bool is_array(uint32_t part) { return part == Mesh::Pivots || part == Mesh::Materials; }
bool is_buffer(uint32_t part) { return part >= Mesh::Buffer12 && part <= Mesh::Buffer14; }
Ptr<Material>* materials(MaterialSet* s) { return ptr<Ptr<Material>>(guest::to_guest(s) + sizeof(MaterialSet)); }
const Ptr<Material>* materials(const MaterialSet* s) { return ptr<const Ptr<Material>>(guest::to_guest(s) + sizeof(MaterialSet)); }
// An array counts its users in its flags.
uint32_t change_users(PointerArray* a, int by) {
    a->flags = uint16_t((a->flags & ~kUsers) | ((a->flags + by) & kUsers));
    return a->flags & kUsers;
}
template <class F> void walk(PointerArray* a, F visit) { // the current element is part of the array
    if (!a->count) { a->current = -1; return; }
    a->current = 0;
    while (void* const item = a->items.get()[a->current].get()) {
        visit(item);
        if (a->current < 0) { a->current = -1; return; }
        if (++a->current >= a->count) { a->current = -1; return; }
    }
}
MeshData* new_data(uint32_t bytes) {
    auto* const d = static_cast<MeshData*>(engine_heap().allocate(16, bytes));
    d->bytes = bytes;
    d->indices = 0;
    d->users = 1;
    d->kind = 8;
    return d;
}
MeshData* copy_data(const MeshData* from) {
    auto* const d = static_cast<MeshData*>(engine_heap().allocate(16, from->bytes)); // never 0: the header counts
    std::memcpy(static_cast<void*>(d), from, from->bytes);
    d->users = 1;
    d->kind = 8;
    return d;
}
uint32_t buffer_bytes(const BufferForm& f, uint32_t* before_rows) { // and where the rows begin
    const uint32_t values = (ref<uint32_t>(kValueBytes + (f.form >> 2 & 15) * 4) * f.values + 15) & ~15u;
    if (before_rows) *before_rows = values;
    return values + (f.form >> 6 & 0x3ff) * (f.form >> 16);
}
void throw_away_if_unused(Material* m) { if (!--m->users) throw_away(m, Thrown::Material); }
void prepare(Detail* d) {
    const uint32_t count = d->count();
    d->levels = uint8_t((d->levels & 0xf0) | std::min<uint32_t>(d->levels & 15, count));
    for (uint32_t i = count; i-- > 0;)
        for (Mesh* m = ptr<Mesh>(d->uses[i]->mesh); m; m = ptr<Mesh>(m->next))
            if (!m->kind && !m->drawable) m->drawable = guest::to_guest(create_drawable(m));
}
MeshUse* copy_use(const MeshUse* from, uint32_t flags) {
    auto* const u = static_cast<MeshUse*>(take(mesh_uses())); // without memory the original fails, too
    std::memset(static_cast<void*>(u), 0, sizeof(MeshUse));
    u->users = 1;
    u->distance = from->distance;
    Mesh* const shared = ptr<Mesh>(from->mesh);
    Mesh* const m = flags & OwnMeshes ? copy(shared, flags) : shared;
    u->mesh = guest::to_guest(m);
    ++m->users;
    if (flags & OwnMeshes) release(m);                   // the use has it now
    return u;
}
void share_shadow(const Detail* from, Detail* to) {      // the shadow is one of the meshes, or another one
    if (from->has_shadow & 1 && from->shadow) {
        to->shadow = {};
        for (uint32_t i = from->count(); i-- > 0;) {
            if (from->uses[i]->mesh != from->shadow.value) continue;
            to->shadow.value = to->uses[i]->mesh;
            to->has_shadow = 1;
            ++to->shadow->users;
            break;
        }
        if (!(to->has_shadow & 1) || !to->shadow) {
            to->has_shadow = from->has_shadow;
            to->shadow = from->shadow;
            ++to->shadow->users;
        }
    }
    to->collision = from->collision;
    if (to->collision) ++ref<uint32_t>(to->collision + 0x1c);
}
} // namespace

// ---- buffers -----------------------------------------------------------------------------------------------------------------------------
void start_buffer(Buffer* b, const BufferForm* form) {
    *b = {};
    b->type = 7;
    b->users = 1;
    b->form = *form;
    uint32_t values;
    buffer_bytes(*form, &values);
    b->rows = form->form & 0xffc0 && form->form >> 16 ? guest::to_guest(b) + uint32_t(sizeof(Buffer)) + values : 0;
}
Buffer* create_buffer(const BufferForm* form) {
    auto* const b = static_cast<Buffer*>(engine_heap().allocate(16, buffer_bytes(*form, nullptr) + uint32_t(sizeof(Buffer))));
    start_buffer(b, form);
    return b;
}
Buffer* copy(const Buffer* from) {
    Buffer* const b = create_buffer(&from->form);
    std::memcpy(b + 1, from + 1, buffer_bytes(from->form, nullptr));
    return b;
}
Buffer* release(Buffer* b) {
    if (--b->users) return b;
    engine_heap().release(b);
    return nullptr;
}

// ---- the pools ---------------------------------------------------------------------------------------------------------------------------
int start_details() { return start(kDetails, sizeof(Detail), 0x44f880); } // release()
int end_details() { return end(kDetails); }
int start_geometries() { return start(kGeometries, sizeof(Geometry), 0x44fdd0); }
int end_geometries() { return end(kGeometries); }
int start_meshes() { return start(kMeshes, sizeof(Mesh), 0x450a00); }
int end_meshes() { return end(kMeshes); }
int start_mesh_uses() { return start(kUses, sizeof(MeshUse), 0x46cca0); }
int end_mesh_uses() { return end(kUses); }
Pool* mesh_uses() { return pool(kUses); }
Pool* meshes() { return pool(kMeshes); }
Pool* details() { return pool(kDetails); }

// ---- small pictures ----------------------------------------------------------------------------------------------------------------------
void start_pictures() {
    std::memset(ptr(kPictures), 0, kMostPictures * 4);
    ref<uint32_t>(kPictureCount) = 0;
    ref<addr>(kUnknownBlocks) = guest::to_guest(create_array(0x40));
}
void end_pictures() {
    if (auto* const blocks = ptr<PointerArray>(ref<addr>(kUnknownBlocks))) {
        walk(blocks, [](void* b) { engine_heap().release(b); });
        destroy(blocks);
        ref<addr>(kUnknownBlocks) = 0;
    }
    uint32_t& count = ref<uint32_t>(kPictureCount);
    for (uint32_t i = 0; i < count; ++i) {
        auto& b = ref<Ptr<Buffer>>(kPictures + i * 4);
        release(b.get());
        b = {};
    }
    count = 0;
}

// ---- parts of a mesh ---------------------------------------------------------------------------------------------------------------------
uint32_t part_of(const Mesh* m, uint32_t part) { return part < Mesh::Parts ? place_of(m, part) : 0; }
void set_part(Mesh* m, uint32_t part, addr v) {
    if (part >= Mesh::Parts) return;
    place_of(m, part) = v;
    const addr values = v ? v + uint32_t(sizeof(MeshData)) : 0;
    if (part == Mesh::Positions) m->positions = values;
    // A mesh that a skeleton moves has the normals twice; these are the ones that get turned.
    if (part == Mesh::FaceNormals) m->face_normals = v && m->flags & Mesh::Shadow && m->bones ? values + m->faces * 12u : values;
}
uint32_t has_part(const Mesh* m, uint32_t part) {
    if (m->drawable) {                                   // it knows by its own offsets
        uint32_t at = 0;
        switch (part) {
        case Mesh::Positions: at = 0x35; break;
        case Mesh::Normals: at = 0x39; break;
        case Mesh::Places: at = 0x3b; break;
        case Mesh::Part6: at = 0x3f; break;
        case Mesh::Pivots: at = 0x49; break;
        case Mesh::Weights: at = 0x37; break;
        }
        if (at) return ref<uint8_t>(m->drawable + at) != 0xff;
    }
    return part_of(m, part) != 0;
}
void release_part(Mesh* m, uint32_t part) {
    const addr v = part_of(m, part);
    if (!v) return;
    if (is_buffer(part)) {
        if (release(data<Buffer>(v))) return;
    } else if (is_array(part)) {
        auto* const all = data<PointerArray>(v);
        if (change_users(all, -1)) return;
        walk(all, [part](void* item) { part == Mesh::Pivots ? engine_heap().release(item) : void(release(static_cast<MaterialSet*>(item))); });
        if (part == Mesh::Pivots) {
            if (const addr bones = place_of(m, Mesh::Bones)) engine_heap().release(ptr(bones));
            place_of(m, Mesh::Bones) = 0;
        }
        destroy(all);
    } else {
        if (--data<MeshData>(v)->users) return;
        engine_heap().release(ptr(v));
    }
    set_part(m, part, 0);
}
namespace {
void copy_part(const Mesh* from, Mesh* to, uint32_t part, uint32_t flags) {
    if (!has_part(from, part)) return;
    const addr v = part_of(from, part);
    if (!v) return;
    addr made;
    if (is_buffer(part)) made = guest::to_guest(copy(data<Buffer>(v)));
    else if (part == Mesh::Pivots) {
        auto* const all = data<PointerArray>(v);
        PointerArray* const a = create_array(all->capacity);
        walk(all, [a](void* item) {
            const uint32_t bytes = ref<uint32_t>(guest::to_guest(item) + 0x10);
            void* const pivot = bytes ? engine_heap().allocate(16, bytes) : nullptr;
            if (bytes) std::memcpy(pivot, item, bytes);
            append(a, pivot);
        });
        made = guest::to_guest(a);
    } else if (part == Mesh::Materials) {
        auto* const all = data<PointerArray>(v);
        PointerArray* const a = create_pooled_array(all->capacity);
        walk(all, [a, flags](void* item) { append(a, copy(static_cast<const MaterialSet*>(item), flags)); });
        made = guest::to_guest(a);
    } else {
        if (part == Mesh::Strips) ref<uint32_t>(kStripBytes) += data<MeshData>(v)->bytes;
        made = guest::to_guest(copy_data(data<MeshData>(v)));
    }
    set_part(to, part, made);
}
void share_part(const Mesh* from, Mesh* to, uint32_t part) {
    const addr v = place_of(from, part);
    set_part(to, part, v);
    if (!v) return;
    if (is_array(part)) change_users(data<PointerArray>(v), 1);
    else ++data<MeshData>(v)->users;                     // a buffer has its users at the same place
}
} // namespace
void copy_part_of(const Mesh* from, Mesh* to, uint32_t part, uint32_t flags) { copy_part(from, to, part, flags); }
void* create_part(uint32_t bytes, Mesh* m, uint32_t part, uint32_t keep) {
    if (keep) return copy_data(data<MeshData>(part_of(m, part)));
    if (part == Mesh::Pivots) {
        addr& all = place_of(m, Mesh::Pivots);
        if (!all) all = guest::to_guest(create_array(m->bones));
        void* const pivot = bytes ? engine_heap().allocate(16, bytes) : nullptr;
        append(data<PointerArray>(all), pivot);
        return pivot;
    }
    const bool twice = (part == Mesh::Positions || part == Mesh::FaceNormals) && m->flags & Mesh::Shadow && m->bones;
    const uint32_t size = bytes * (twice ? 2 : 1) + uint32_t(sizeof(MeshData));
    if (part == Mesh::Strips) ref<uint32_t>(kStripBytes) += size;
    MeshData* const d = new_data(size);
    set_part(m, part, guest::to_guest(d));
    return d + 1;
}

// ---- materials ---------------------------------------------------------------------------------------------------------------------------
MaterialSet* create_material_set(uint32_t count) {
    const uint32_t bytes = count * 4 + uint32_t(sizeof(MaterialSet));
    auto* const s = static_cast<MaterialSet*>(uint16_t(bytes) ? engine_heap().allocate(16, uint16_t(bytes)) : nullptr);
    if (!s) return nullptr;
    std::memset(static_cast<void*>(s), 0, uint16_t(bytes));
    s->users = 1;
    s->count = uint16_t(count);
    s->bytes = uint16_t(bytes);
    return s;
}
int release(MaterialSet* s) {
    if (--s->users) return 1;
    for (uint32_t i = s->count; i-- > 0;) if (Material* const m = materials(s)[i].get(); !--m->users) delete_material(m);
    engine_heap().release(s);
    return 1;
}
MaterialSet* copy(const MaterialSet* from, uint32_t flags) {
    constexpr uint16_t kChanges = 0x400;
    constexpr uint16_t kLookAgain = 8;
    MaterialSet* const s = create_material_set(from->count);
    for (uint32_t i = from->count; i-- > 0;) {
        Material* m = materials(from)[i].get();
        const bool own = flags & MaterialsThemselves || m->flags & kChanges;
        if (own) m = copy(m);
        materials(s)[i] = ptr_to(m);
        m->set = ptr_to(s);
        ++m->users;
        s->flags |= kLookAgain;
        if (own) throw_away_if_unused(m);
    }
    return s;
}
void find_kinds(MaterialSet* s) {                        // what kinds of materials there are: 1, 2, 4
    if (!(s->flags & 8)) return;
    s->flags &= uint16_t(~8u);
    uint32_t kinds = 0;
    for (uint32_t i = s->count; i-- > 0;) {
        const uint32_t v = ref<uint16_t>(guest::to_guest(materials(s)[i].get()) + 8);
        if (v & 0x400) kinds |= 4;
        if (v & 0x100) kinds |= (v & 4 ? 1 : 0) | (v & 8 ? 2 : 0);
    }
    s->flags = uint16_t((s->flags & ~7u) | kinds);
}
bool has_changing_material(const Geometry* g) {
    auto* const all = data<PointerArray>(g->details);
    for (int32_t k = all->count; k-- > 0;) {
        const auto* const d = static_cast<const Detail*>(at(all, k));
        for (uint32_t i = d->count(); i-- > 0;) {
            auto* const sets = data<PointerArray>(place_of(ptr<Mesh>(d->uses[i]->mesh), Mesh::Materials));
            for (int32_t n = sets->count; n-- > 0;) {
                auto* const s = static_cast<MaterialSet*>(at(sets, n));
                find_kinds(s);
                if (s->flags & 4) return true;
            }
        }
    }
    return false;
}
uint32_t geometry_has_changing_material(const Geometry* g) { return has_changing_material(g); }

// ---- meshes ------------------------------------------------------------------------------------------------------------------------------
void* create_drawable(Mesh* m) {
    enum Kind : uint32_t { Simple = 4, WithNormals = 6, Skinned = 9, Reflecting = 16 };
    bool reflects = false;
    const auto* const sets = data<PointerArray>(place_of(m, Mesh::Materials));
    for (int32_t k = 0; sets && k < sets->count; ++k) {
        const auto* const s = static_cast<const MaterialSet*>(at(sets, k));
        for (uint32_t i = 0; i < m->slots; ++i) {
            const Material* const material = materials(s)[i].get();
            const addr look = material ? ref<addr>(guest::to_guest(material) + 0x50) : 0;
            if (look && ref<addr>(look) && port::virtual_call<int>(ptr(ref<addr>(look)), 1) == 0x14) reflects = true;
        }
    }
    uint32_t kind = Simple;
    if (reflects) kind = Reflecting + (m->bones ? 1 : 0);
    else if (m->bones) kind = Skinned;
    else if (place_of(m, Mesh::Normals) || m->flags & Mesh::Transparent) kind = WithNormals;
    void* const memory = engine_heap().allocate(16, kDrawableBytes);
    return memory ? static_cast<Drawable*>(memory)->create(kind, m) : nullptr;
}
void* copy_drawable(const Mesh* m, uint32_t flags) {
    if (!m->drawable) return nullptr;
    void* const memory = engine_heap().allocate(16, kDrawableBytes);
    return memory ? static_cast<Drawable*>(memory)->create_copy(ptr<const Drawable>(m->drawable), flags) : nullptr;
}
Mesh* create_mesh() {
    auto* const m = static_cast<Mesh*>(take(meshes()));
    if (!m) return nullptr;
    std::memset(static_cast<void*>(m), 0, sizeof(Mesh));
    m->users = 1;
    m->flags = 0x40;
    m->unknown_4b = 4;
    return m;
}
int release(Mesh* m) {
    if (--m->users > 0) return 1;
    if (!m->kind) {
        if (m->drawable) port::virtual_call<void>(ptr(m->drawable), 0, 1u);
        if (m->shadow_volume) port::virtual_call<void>(ptr(m->shadow_volume), 0, 1u);
        m->shadow_volume = m->drawable = 0;
    }
    for (uint32_t part = 0; part < Mesh::Parts; ++part)  // the weights before part 9: the heap keeps its free blocks in the order in which they came
        release_part(m, part == Mesh::Part9 ? uint32_t(Mesh::Weights) : part == Mesh::Weights ? uint32_t(Mesh::Part9) : part);
    if (m->next) release(ptr<Mesh>(m->next));
    give_back(meshes(), m);
    return 1;
}
Mesh* copy(Mesh* from, uint32_t flags) {
    if (from->bones) flags |= 0x4000;                    // the materials of a character are its own
    Mesh* const m = create_mesh();
    m->flags |= from->flags & 0x3f00;
    m->kind = from->kind;
    m->vertices = from->vertices;
    m->faces = from->faces;
    m->slots = from->slots;
    m->unknown_48 = from->unknown_48;
    m->unknown_49 = from->unknown_49;
    m->bones = from->bones;
    m->group_count = from->group_count;
    m->name = from->name;
    const auto take_over = [=](uint32_t part, uint32_t own) { flags & own ? copy_part(from, m, part, flags) : share_part(from, m, part); };
    take_over(Mesh::Positions, OwnPositions);
    if (flags & OwnFaces) {
        if (const addr faces = place_of(from, Mesh::Faces)) place_of(m, Mesh::Faces) = guest::to_guest(copy_data(data<MeshData>(faces)));
    } else share_part(from, m, Mesh::Faces);
    take_over(Mesh::FaceNormals, OwnFaceNormals);
    take_over(Mesh::Normals, OwnNormals);
    take_over(Mesh::Colours, OwnColours);
    take_over(Mesh::Places, OwnPlaces);
    take_over(Mesh::Part6, OwnPart6);
    take_over(Mesh::Pivots, OwnBones);
    take_over(Mesh::Bones, OwnBones);
    take_over(Mesh::Weights, OwnBones);
    take_over(Mesh::Part9, OwnPart9);
    take_over(Mesh::Strips, OwnStrips);
    take_over(Mesh::Buffer12, OwnBuffer12);
    take_over(Mesh::Buffer13, OwnBuffer13);
    take_over(Mesh::Buffer14, OwnBuffer14);
    take_over(Mesh::Materials, OwnMaterials);
    if (!m->kind) m->drawable = guest::to_guest(copy_drawable(from, 1));
    if (from->next) m->next = guest::to_guest(copy(ptr<Mesh>(from->next), flags));
    return m;
}
int release_use(MeshUse* u) {
    if (--u->users) return 1;
    release(ptr<Mesh>(u->mesh));
    give_back(mesh_uses(), u);
    return 1;
}
MeshUse* copy_mesh_use(const MeshUse* u, uint32_t flags) { return copy_use(u, flags); }

// ---- levels of detail --------------------------------------------------------------------------------------------------------------------
int release(Detail* d) {
    if (--d->users) return 1;
    for (uint32_t i = d->count(); i-- > 0;) release_use(d->uses[i].get());
    if (d->collision && !--ref<uint32_t>(d->collision + 0x1c)) {
        port::Original<void(addr)>{"xmen", 0x460890, port::Convention::Stdcall}(d->collision);
        operator_delete(ptr(d->collision));
    }
    d->collision = 0;
    if (d->has_shadow & 1 && d->shadow) release(d->shadow.get());
    give_back(details(), d);
    return 1;
}
Detail* copy(const Detail* from, uint32_t flags) {
    auto* const d = static_cast<Detail*>(take(details()));  // without memory the original fails, too
    std::memset(static_cast<void*>(d), 0, sizeof(Detail));
    d->users = 1;
    d->kind_and_count = from->kind_and_count & 15;
    d->levels = from->levels;
    for (uint32_t i = 0; i < from->count(); ++i) {
        MeshUse* const u = from->uses[i].get();
        d->uses[d->count()] = ptr_to(flags & OwnUses ? copy_use(u, flags) : u);
        d->kind_and_count = uint8_t(d->kind_and_count + 0x10);
    }
    if (Buffer* values = from->values.get()) {
        if (flags & OwnDetailValues) values = copy(values);
        d->values = ptr_to(values);
        ++values->users;
    }
    share_shadow(from, d);
    return d;
}
void share_shadow_of(const Detail* from, Detail* to) { share_shadow(from, to); }
void prepare_detail(Detail* d) { prepare(d); }
uint32_t count_uses(const Detail* d) { return d->count(); }
MeshUse* use_of(const Detail* d, uint32_t i) { return d->uses[i].get(); }
Mesh* shadow_of(const Detail* d) { return d->has_shadow & 1 ? d->shadow.get() : nullptr; }

// ---- geometries --------------------------------------------------------------------------------------------------------------------------
Geometry* create_geometry() {
    auto* const g = static_cast<Geometry*>(take(pool(kGeometries)));
    if (g) { std::memset(static_cast<void*>(g), 0, sizeof(Geometry)); g->users = 1; }
    append(level_grid()->geometries.get(), g);
    if (ref<uint32_t>(kNoticed)) append(ptr<PointerArray>(ref<addr>(kNoticed + 4)), ptr(guest::to_guest(g) | 2));
    return g;
}
int release(Geometry* g) {
    if (--g->users) return 1;
    auto* const all = data<PointerArray>(g->details);
    for (int32_t i = all->count; i-- > 0;) release(static_cast<Detail*>(at(all, i)));
    if (g->values) release(data<Buffer>(g->values));
    if (g->details) destroy(all);
    if (level_grid()) remove_geometry(g);
    give_back(pool(kGeometries), g);
    return 1;
}
Geometry* copy(Geometry* from, uint32_t flags) {
    Geometry* const g = create_geometry();
    g->flags |= 0x10;
    std::memcpy(g->box, from->box, sizeof g->box);
    std::strcpy(g->name, from->name);
    g->id_54 = from->id_54;
    g->part_name = from->part_name;
    const int32_t count = data<PointerArray>(from->details)->count;
    for (int32_t i = 0; i < count; ++i) {
        Detail* const d = detail_of(from, i);
        add_detail(g, flags & OwnDetails ? copy(d, flags) : d);
    }
    if (from->values) {
        Buffer* values = data<Buffer>(from->values);
        if (flags & OwnValues) values = copy(values);
        else ++values->users;
        g->values = guest::to_guest(values);
    }
    prepare(g);
    return g;
}
void add_detail(Geometry* g, Detail* d) {
    if (!g->details) g->details = guest::to_guest(create_pooled_array(4));
    auto* const all = data<PointerArray>(g->details);
    append(all, d);
    g->flags = uint8_t((g->flags & 0xf0) | (all->count & 15));
}
void prepare(const Geometry* g) {
    const auto* const all = data<PointerArray>(g->details);
    for (int32_t i = all->count; i-- > 0;) prepare(static_cast<Detail*>(at(all, i)));
}
void prepare_geometry(const Geometry* g) { prepare(g); }
Detail* detail_of(const Geometry* g, int32_t i) { return static_cast<Detail*>(at(data<PointerArray>(g->details), i)); }
uint32_t count_details(const Geometry* g) { return data<PointerArray>(g->details)->count; }
Mesh* mesh_of(const Geometry* g, int32_t detail, int32_t use) { return ptr<Mesh>(detail_of(g, detail)->uses[use]->mesh); }
} // namespace xmn::zge
