#include "zge/drawable.h"
#include "zge/device.h"
#include "zge/math.h"
#include "zge/original.h"
#include "zge/memory.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <span>
#include <vector>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr addr kTable = 0x7fae7c, kStrides = 0x8bbe98, kForms = 0x8bb598;
constexpr addr kLockedFrom = 0x4aaf4cc, kLockedBytes = 0x4aaf4d0; // of the last lock_vertices()
constexpr uint32_t kDynamic = 0x200, kIndex16 = 0x65;
constexpr uint32_t kFar = 999999;                        // more than any index
constexpr uint16_t kIndex = 0x3fff;                      // the rest of an index in a strip is something else

struct Face { uint8_t material, corners; uint16_t vertex[3]; };
struct StripHead {
    uint8_t kind_and_set, material;                      // bits 0 to 1: kind; the rest: set of bones
    uint16_t count;
    uint16_t index[1];
    uint32_t kind() const { return kind_and_set & 3; }
    uint32_t set() const { return kind_and_set >> 2; }
    const StripHead* next() const { return reinterpret_cast<const StripHead*>(reinterpret_cast<const uint8_t*>(this) + ((count * 2 + 7) & ~3)); }
};
template <class T> const T* values(const Mesh* m, uint32_t part) { const addr a = part_of(m, part); return a ? ptr<const T>(a + uint32_t(sizeof(MeshData))) : nullptr; }
template <class T> const T* value(const Mesh* m, uint32_t part, uint32_t i) { // of a vertex; with a list of indices or without
    const addr a = part_of(m, part);
    const auto* const d = ptr<const MeshData>(a);
    if (d->indices) i = d->wide & 1 ? ref<uint16_t>(d->indices + i * 2) : ref<uint8_t>(d->indices + i);
    return ptr<const T>(a + uint32_t(sizeof(MeshData))) + i;
}
Drawable* drawable(const Mesh* m) { return ptr<Drawable>(m->drawable); }
Drawable* with_values(const Mesh* m) { Drawable* const d = drawable(m); return d && !(d->flags & Drawable::MeshHasValues) ? d : nullptr; } // the mesh has given them up
void make_unit(Vector* v) {                              // nothing: (1, 1, 1)
    const float length = float(square_root(x87(v->x) * v->x + x87(v->y) * v->y + x87(v->z) * v->z));
    if (length <= 0) {
        static constexpr Vector kOnes{1, 1, 1, 1};
        normalize(v, &kOnes);
        return;
    }
    const float by = 1.0f / length;
    v->x *= by; v->y *= by; v->z *= by;
}
int16_t constant_of_bone(uint8_t bone) { return bone ? int16_t((bone <= 32 ? bone - 1 : bone + 19) * 3) : int16_t(0); } // from 1; the constants between are lights
DrawGroup* create_groups(uint32_t count) {
    auto* const p = static_cast<uint32_t*>(operator_new(count * uint32_t(sizeof(DrawGroup)) + 4));
    if (!p) return nullptr;
    *p = count;
    auto* const g = reinterpret_cast<DrawGroup*>(p + 1);
    for (uint32_t i = 0; i < count; ++i) {
        g[i].parts.first = g[i].parts.last = g[i].parts.end = {};
        g[i].one_part = 0;
        g[i].unknown_a3c = g[i].unknown_a40 = g[i].unknown_a44 = {};
        g[i].index_copy = {};
        g[i].vertex_copy = {};
    }
    return g;
}
void destroy_groups(DrawGroup* g) {
    uint32_t* const p = reinterpret_cast<uint32_t*>(g) - 1;
    for (uint32_t i = *p; i-- > 0;) g[i].parts.clear();
    operator_delete(p);
}
template <uint32_t (*Release)(RenderBuffer*)> void release(Ptr<RenderBuffer>& b) {
    if (!b) return;
    start_render_buffers();
    Release(b.get());
    b = {};
}
void vertices_for(Drawable* d, uint32_t usage) {
    start_render_buffers();
    create_vertices(stride_of(d->form) * d->vertex_count, usage, 0, 0, &d->vertices);
}
void indices_for(Drawable* d) {
    start_render_buffers();
    create_indices(d->index_count * 2, 0, kIndex16, 0, &d->indices);
}
void write_indices(Drawable* d, const uint16_t* from) {
    void* const to = device::lock(d->indices->buffer);
    std::memcpy(to, from, d->index_count * 2);
    device::unlock(d->indices->buffer);
    keep_copy(d->indices.get(), from);
}
// ---- groups of triangles ----
std::vector<uint16_t> groups_of_faces(Drawable* d, const Mesh* m) {  // one for each material
    d->group_count = m->group_count ? m->group_count : 1;
    d->groups = ptr_to(create_groups(d->group_count));
    d->index_count = m->faces * 3u;
    indices_for(d);
    std::vector<uint16_t> indices(d->index_count);
    const Face* const faces = values<Face>(m, Mesh::Faces);
    uint32_t n = 0;
    for (uint32_t i = 0; i < d->group_count; ++i) {
        DrawGroup& g = d->groups.get()[i];
        g.kind = DrawGroup::List;
        g.material = i;
        g.form = d->form;
        g.first_index = n;
        uint32_t low = kFar, high = 0;
        for (uint32_t f = 0; f < m->faces; ++f) {
            if (faces[f].material != i) continue;
            for (const uint16_t v : faces[f].vertex) {
                low = std::min<uint32_t>(low, v);
                high = std::max<uint32_t>(high, v);
                indices[n++] = v;
            }
        }
        g.indices = n - g.first_index;
        g.first_vertex = low;
        g.vertices = high + 1 - low;
    }
    return indices;
}
std::vector<uint16_t> groups_of_strips(Drawable* d, const Mesh* m) { // strips of the same material and bones become one, joined by triangles without area
    const uint32_t strips = m->slots;                    // so many are there
    const StripHead* const first = values<StripHead>(m, Mesh::Strips);
    const StripHead* s = first;
    d->group_count = 0;
    d->index_count = 0;                                  // the original always counts two for a joint, although it may need three: the card then gets too few
    uint32_t needed = 0;
    const StripHead* before = nullptr;
    for (uint32_t i = 0, parity = 0; i < strips; before = s, s = s->next(), ++i) {
        const bool joins = before && before->material == s->material && before->set() == s->set();
        if (!joins) { ++d->group_count; parity = 1; }
        const uint32_t joint = !joins ? 0 : parity & 1 ? 2 : 3;
        parity += joint + s->count;
        d->index_count += (joins ? 2 : 0) + s->count;
        needed += joint + s->count;
    }
    d->groups = ptr_to(create_groups(d->group_count));
    indices_for(d);
    std::vector<uint16_t> indices(std::max(needed, d->index_count));
    s = first;
    uint32_t n = 0, done = 0;
    for (uint32_t i = 0; i < d->group_count; ++i) {
        DrawGroup& g = d->groups.get()[i];
        if (s->kind() == 3) { g.indices = 0; continue; }
        g.kind = s->kind() == 0 ? DrawGroup::Strip : s->kind() == 1 ? DrawGroup::Fan : DrawGroup::List;
        g.material = s->material;
        g.bone_set = s->set();
        g.form = d->form;
        g.first_index = n;
        const uint32_t material = s->material, set = s->set();
        uint32_t parity = ~0u, low = kFar, high = 0;
        uint16_t last = 0;
        for (bool joins = false; done < strips && s->material == material && s->set() == set; joins = true, ++done, s = s->next()) {
            if (joins) {
                const bool odd = parity & 1;
                parity += odd ? 2 : 3;
                if (!odd) indices[n++] = last;
                indices[n++] = last;
                indices[n++] = s->index[0] & kIndex;
            }
            for (uint32_t k = 0; k < s->count; ++k) {
                last = s->index[k] & kIndex;
                low = std::min<uint32_t>(low, last);
                high = std::max<uint32_t>(high, last);
                indices[n++] = last;
                ++parity;
            }
        }
        g.indices = n - g.first_index;
        g.first_vertex = low;
        g.vertices = high + 1 - low;
    }
    return indices;
}
bool groups_share_vertices(const Drawable* d) {
    for (uint32_t i = 0; i < d->group_count; ++i) for (uint32_t k = 0; k < d->group_count; ++k) {
        const DrawGroup& a = d->groups.get()[i], & b = d->groups.get()[k];
        if (i != k && b.first_vertex <= a.first_vertex && a.first_vertex < b.first_vertex + b.vertices) return true;
    }
    return false;
}
// The bones of a vertex are numbered anew for each group, so each needs vertices of its own.
void separate_groups(Drawable* d, uint16_t* indices, uint16_t* room) {
    constexpr uint16_t kNone = 0xffff;
    const uint32_t old_count = d->vertex_count;
    const uint8_t* const old = ptr<const uint8_t>(d->vertices->copy);
    const uint32_t stride = stride_of(Drawable::Skinned);
    auto* const maps = static_cast<Ptr<uint16_t>*>(operator_new(d->group_count * 4));
    uint32_t count = 0;
    for (uint32_t i = 0; i < d->group_count; ++i) {
        DrawGroup& g = d->groups.get()[i];
        auto* const map = static_cast<uint16_t*>(operator_new(old_count * 2));
        maps[i] = ptr_to(map);
        std::fill_n(map, old_count, kNone);
        g.first_vertex = count;
        for (uint16_t& v : std::span(indices + g.first_index, g.indices)) {
            if (map[v] == kNone) map[v] = uint16_t(count++);
            v = map[v];
        }
        g.vertices = count - g.first_vertex;
    }
    Ptr<RenderBuffer> fresh;
    start_render_buffers();
    create_vertices(count * stride, kDynamic, 0, 0, &fresh);
    auto* const to = static_cast<uint8_t*>(device::lock(fresh->buffer));
    for (uint32_t i = 0; i < d->group_count; ++i) for (uint32_t v = 0; v < old_count; ++v)
        if (const uint16_t at = maps[i].get()[v]; at != kNone) std::memcpy(to + at * stride, old + v * stride, stride);
    std::memcpy(room, indices, d->index_count * 2);
    write_indices(d, room);
    keep_copy(fresh.get(), to);
    device::unlock(fresh->buffer);
    start_render_buffers();
    release_vertices(d->vertices.get());
    d->vertices = fresh;
    for (uint32_t i = 0; i < d->group_count; ++i) operator_delete(maps[i].get());
    operator_delete(maps);
    d->vertex_count = count;
}
void begin(Drawable* d) {
    d->table = kTable;
    d->vertex_locks = d->index_locks = 0;
    d->index_memory = 0;
    d->is_shadow = d->is_split = 0;
    d->parts.first = d->parts.last = d->parts.end = {};
    d->group_count = 0;
    d->groups = {};
    d->vertex_count = d->index_count = 0;
    d->vertices = d->more_vertices = d->indices = {};
    d->vertex_memory = 0;
}
} // namespace

uint32_t stride_of(uint32_t form) { return ref<uint32_t>(kStrides + form * 4); }

// ---- std::vector -------------------------------------------------------------------------------------------------------------------------
void SkinParts::add(const SkinPart& p) {
    if (first && count() < uint32_t(end.get() - first.get())) {
        construct_copies(last.get(), 1, &p);
        last = ptr_to(last.get() + 1);
    } else {
        Ptr<SkinPart> at;
        insert(this, &at, last.get(), &p);
    }
    port::garbage(last.get()[-1].unknown_a0, sizeof p.unknown_a0); // never set, and it comes from the stack
}
void SkinParts::construct(SkinPart* to, const SkinPart* from) { if (to) std::memcpy(static_cast<void*>(to), from, sizeof(SkinPart)); }
SkinPart* SkinParts::copy_to_new(const SkinPart* first, const SkinPart* last, SkinPart* to) {
    for (; first != last; ++first, ++to) construct(to, first);
    return to;
}
void SkinParts::construct_copies(SkinPart* first, uint32_t n, const SkinPart* value) { std::fill_n(first, n, *value); }
SkinPart* SkinParts::fill(SkinParts*, SkinPart* first, uint32_t n, const SkinPart* value) {
    construct_copies(first, n, value);
    return first + n;
}
void SkinParts::insert_copies(SkinParts* v, SkinPart* where, uint32_t n, const SkinPart* value) {
    const SkinPart copy = *value;                        // it may be one of the list's own
    const uint32_t size = v->count(), room = v->first ? uint32_t(v->end.get() - v->first.get()) : 0;
    if (!n) return;
    SkinPart* const first = v->first.get();
    SkinPart* const last = v->last.get();
    if (room < size + n) {
        const uint32_t more = std::max(room + room / 2, size + n);
        auto* const to = static_cast<SkinPart*>(c_malloc(more * uint32_t(sizeof(SkinPart))));
        std::copy(where, last, fill(v, std::copy(first, where, to), n, &copy));
        if (first) c_free(first);
        v->end = ptr_to(to + more);
        v->last = ptr_to(to + size + n);
        v->first = ptr_to(to);
    } else if (const uint32_t behind = uint32_t(last - where); behind < n) {
        std::copy(where, last, where + n);
        fill(v, last, n - behind, &copy);
        v->last = ptr_to(last + n);
        std::fill(where, last, copy);
    } else {
        v->last = ptr_to(std::copy(last - n, last, last));
        std::copy_backward(where, last - n, last);
        std::fill_n(where, n, copy);
    }
}
Ptr<SkinPart>* SkinParts::insert(SkinParts* v, Ptr<SkinPart>* result, SkinPart* where, const SkinPart* value) {
    const uint32_t at = v->count() ? uint32_t(where - v->first.get()) : 0;
    insert_copies(v, where, 1, value);
    *result = ptr_to(v->first.get() + at);
    return result;
}
void SkinParts::clear() {
    if (first) c_free(first.get());
    first = last = end = {};
}
SkinParts* SkinParts::assign(const SkinParts* from) {
    if (from == this) return this;
    const uint32_t n = from->count();
    if (!n) { clear(); return this; }
    if (!first || n > uint32_t(end.get() - first.get())) {
        if (first) c_free(first.get());
        first = ptr_to(static_cast<SkinPart*>(c_malloc(n * uint32_t(sizeof(SkinPart)))));
        end = ptr_to(first.get() + n);
    }
    std::memmove(first.get(), from->first.get(), n * sizeof(SkinPart));
    last = ptr_to(first.get() + n);
    return this;
}
void Drawable::lock_vertex_copy(uint32_t first, uint32_t) { vertex_memory = vertices->copy + stride_of(form) * first; }
void Drawable::lock_index_copy(uint32_t first, uint32_t) { locked_indices = indices->copy + first * 2; }
void Drawable::lock_vertices(uint32_t first, uint32_t count) {
    const uint32_t from = stride_of(form) * first, bytes = stride_of(form) * count;
    ref<uint32_t>(kLockedFrom) = from;
    ref<uint32_t>(kLockedBytes) = bytes;
    vertex_memory = guest::to_guest(device::lock(vertices->buffer, from, bytes));
}
void Drawable::unlock_vertices() {
    start_render_buffers();
    keep_copy(vertices.get(), guest::ptr(vertex_memory), ref<uint32_t>(kLockedFrom), ref<int32_t>(kLockedBytes));
    device::unlock(vertices->buffer);
    vertex_memory = 0;
}
void DrawGroup::copy(const DrawGroup* from) {
    std::memcpy(static_cast<void*>(this), from, offsetof(DrawGroup, parts));
    parts.assign(&from->parts);
    index_copy = from->index_copy;
    vertex_copy = from->vertex_copy;
}

// ---- made and gone -----------------------------------------------------------------------------------------------------------------------
void Drawable::set_form(uint32_t n) {
    constexpr uint32_t kEnd = ~0u, kElement = 2;         // the upper three bits
    for (auto& e : elements) e = {2, 0xff};
    uint16_t at = 0;
    for (const uint32_t* t = ptr<const uint32_t>(kForms + n * 64); *t != kEnd; ++t) {
        if (*t >> 29 != kElement) continue;
        const uint32_t element = *t & 31;
        const auto type = uint8_t(*t >> 16);
        uint32_t bytes = 0;
        switch (element) {
        case Place: bytes = type == Float3 ? 12 : type == Float4 ? 16 : 0; break;
        case Weights: bytes = type == Float4 ? 16 : type == Bytes4 ? 4 : 0; break;
        case Normal: case 14: case 15: bytes = type == Packed3 || type == Float3 ? 12 : 0; break;
        case Colour: bytes = type == Colours ? 4 : 0; break;
        case 9: bytes = type == Float1 ? 4 : type == Float2 ? 8 : type == Float3 ? 12 : 0; break;
        case 13: bytes = type == Float4 ? 16 : type == Shorts4 ? 8 : 0; break;
        default: continue;
        }
        // The first four have the same number here and there.
        const uint32_t to = element <= Colour ? element : element == 9 ? uint32_t(Texture) : element - 3;
        elements[to] = {type, uint8_t(at)};
        at = uint16_t(at + bytes);
    }
    stride = at;
}
Drawable* Drawable::create(uint32_t f, const Mesh* m) {  // m is always one that is drawn
    begin(this);
    flags &= ~3u;
    form = f;
    set_form(f);
    std::vector<uint16_t> all = m->slots ? groups_of_strips(this, m) : groups_of_faces(this, m);
    // The original works in this block and writes behind its end when a joint needs three; ours holds only what the card gets.
    auto* const room = static_cast<uint16_t*>(c_malloc(index_count * 2));
    std::memcpy(room, all.data(), index_count * 2);
    write_indices(this, room);
    vertex_count = m->vertices;
    vertices_for(this, kDynamic);
    fill(m);
    if (form == Skinned && groups_share_vertices(this)) separate_groups(this, all.data(), room);
    c_free(room);
    return this;
}
Drawable* Drawable::create_shadow(const Mesh* m) {
    constexpr float kSame = 1e-5f;
    begin(this);
    is_shadow = 1;
    flags = (flags & ~2u) | MeshHasValues;
    form = Edges;
    set_form(Edges);
    group_count = 1;
    groups = ptr_to(create_groups(1));
    vertex_count = m->vertices;
    vertices_for(this, 0);
    auto* const to = static_cast<EdgeVertex*>(device::lock(vertices->buffer));
    Drawable* const from = with_values(m);
    if (from) from->lock();
    edges = guest::to_guest(to);
    const Face* const faces = values<Face>(m, Mesh::Faces);
    const uint8_t (*const bones_of)[8] = m->bones ? values<uint8_t[8]>(m, Mesh::Weights) : nullptr;
    const port::Temporary<Vector> room;
    const auto place_at = [&](uint32_t v) { place_of_vertex(m, v, &*room); return *room; };
    for (const Face& f : std::span(faces, m->faces)) {
        bool flat = false;
        const Vector at[] = {place_at(f.vertex[0]), place_at(f.vertex[1]), place_at(f.vertex[2])};
        for (uint32_t k = 0; k < 3; ++k) {
            const Vector& a = at[k], & b = at[(k + 1) % 3];
            flat |= absolute(a.x - b.x) < kSame && absolute(a.y - b.y) < kSame && absolute(a.z - b.z) < kSame;
        }
        if (flat) continue;
        for (uint32_t k = 0; k < 3; ++k) {
            EdgeVertex& e = to[f.vertex[k]];
            std::memcpy(e.place, &at[k], 12);
            if (bones_of) for (uint32_t i = 0; i < 3; ++i) e.bones[i] = constant_of_bone(bones_of[f.vertex[(k + i) % 3]][0]);
            std::memcpy(e.next, &at[(k + 1) % 3], 12);
            std::memcpy(e.previous, &at[(k + 2) % 3], 12);
        }
    }
    keep_copy(vertices.get(), to);
    device::unlock(vertices->buffer);
    if (from) from->unlock();

    const StripHead* const s = values<StripHead>(m, Mesh::Strips); // there is only one
    index_count = s->count;
    indices_for(this);
    auto* index = static_cast<uint16_t*>(device::lock(indices->buffer));
    index_memory = guest::to_guest(index);
    for (uint32_t i = 0; i < index_count; ++i) index[i] = s->index[i] & kIndex;
    device::unlock(indices->buffer);
    DrawGroup& g = *groups;
    g.indices = index_count;
    g.first_vertex = g.first_index = 0;
    g.vertices = vertex_count;
    g.kind = DrawGroup::Strip;
    g.bone_set = s->set();
    g.material = s->material;
    g.form = form;

    // Then it does without indices.
    const uint32_t bytes = stride_of(form);
    uint32_t count = 0, n = 0;
    for (uint32_t i = 0; i < group_count; ++i) count += groups.get()[i].indices;
    Ptr<RenderBuffer> fresh;
    start_render_buffers();
    create_vertices(count * bytes, 0, 0, 0, &fresh);
    auto* const all = static_cast<uint8_t*>(device::lock(fresh->buffer));
    const auto* const old = static_cast<const uint8_t*>(device::lock(vertices->buffer));
    index = static_cast<uint16_t*>(device::lock(indices->buffer));
    for (uint32_t i = 0; i < group_count; ++i) {
        DrawGroup& part = groups.get()[i];
        part.first_vertex = part.first_index;
        for (uint32_t k = part.first_index; k < part.first_index + part.indices; ++k) {
            std::memcpy(all + n++ * bytes, old + index[k] * bytes, bytes);
            index[k] = uint16_t(k);
        }
        part.vertices = n - part.first_vertex;
    }
    device::unlock(indices->buffer);
    device::unlock(fresh->buffer);
    device::unlock(vertices->buffer);
    vertex_count = count;
    release<release_vertices>(vertices);
    release<release_indices>(indices);
    vertices = fresh;
    flags = (flags & ~1u) | WithoutIndices;
    return this;
}
Drawable* Drawable::create_copy(const Drawable* from, uint32_t own_values) {
    begin(this);
    std::memcpy(static_cast<void*>(this), from, sizeof *this); // its own values are overwritten again
    more_vertices = {};
    vertex_memory = 0;
    groups = ptr_to(create_groups(from->group_count));
    for (uint32_t i = 0; i < from->group_count; ++i) groups.get()[i].copy(&from->groups.get()[i]);
    const auto share = [](RenderBuffer* to, const RenderBuffer* source) {
        if (to->buffer) device::release(to->buffer);
        to->buffer = source->buffer;
        if (!to->buffer) return;
        keep_copy(to, ptr(source->copy));
        device::add_user(to->buffer);
    };
    if (!own_values) {
        vertices_for(this, kDynamic);
        share(vertices.get(), from->vertices.get());
        indices_for(this);
        share(indices.get(), from->indices.get());
        return this;
    }
    vertices_for(this, kDynamic);
    if (const void* const source = ptr(from->vertices->copy)) {
        lock();
        std::memcpy(ptr(vertex_memory), source, stride_of(form) * vertex_count);
        keep_copy(vertices.get(), source);
        unlock();
    }
    if (const void* const source = ptr(from->indices->copy)) {
        indices_for(this);
        if (index_locks++ < 1) locked_indices = guest::to_guest(device::lock(indices->buffer));
        std::memcpy(ptr(locked_indices), source, index_count * 2);
        keep_copy(indices.get(), ptr(from->vertices->copy)); // of the vertices: a mistake of the original, and nobody reads it unless the card is lost
        if (--index_locks < 1) {
            keep_copy(indices.get(), ptr(locked_indices));
            device::unlock(indices->buffer);
            locked_indices = 0;
        }
    }
    return this;
}
void Drawable::clear() {
    table = kTable;
    DrawGroup* const all = groups.get();
    if (all) for (uint32_t i = all ? reinterpret_cast<uint32_t*>(all)[-1] : 0; i-- > 0;) all[i].parts.clear();
    const uint32_t listed = all ? group_count : 0;          // the two are set and cleared together
    for (uint32_t i = 0; i < listed; ++i) release<release_vertices>(all[i].unknown_a3c);
    release<release_indices>(indices);
    release<release_vertices>(vertices);
    release<release_vertices>(more_vertices);
    for (uint32_t i = 0; i < listed; ++i) {
        DrawGroup& g = all[i];
        release<release_indices>(g.unknown_a44);
        release<release_vertices>(g.unknown_a40);
        if (g.index_copy) c_free(g.index_copy.get());
        if (g.vertex_copy) c_free(g.vertex_copy.get());
        g.index_copy = {};
        g.vertex_copy = {};
    }
    if (all) destroy_groups(all);
    parts.clear();
}
void* Drawable::destroy(uint32_t free) {
    clear();
    if (free & 1) operator_delete(this);
    return this;
}
void Drawable::fill(const Mesh* m) {
    if (!group_count || m->kind) return;
    const Vector* const at = ptr<const Vector>(m->positions);
    const bool normals = part_of(m, Mesh::Normals), places = part_of(m, Mesh::Places), colours = part_of(m, Mesh::Part6);
    const Face* const faces = values<Face>(m, Mesh::Faces);
    const float (*const face_normals)[3] = values<float[3]>(m, Mesh::FaceNormals);
    auto* const bones_of = const_cast<uint8_t (*)[8]>(values<uint8_t[8]>(m, Mesh::Weights));
    const port::Temporary<Vector> room;
    Vector& v = *room;
    lock();
    for (uint32_t i = 0; i < vertex_count; ++i) {
        set_place(i, &at[i]);
        if (normals) std::memcpy(&v, value<float[3]>(m, Mesh::Normals, i), 12);
        else if (elements[Normal].offset == 0xff || !face_normals) v = {0, -1, 0, 0};
        else {                                           // the mean of the triangles that meet there
            v = {};
            bool found = false;
            for (uint32_t f = 0; f < m->faces; ++f) for (const uint16_t corner : faces[f].vertex) {
                if (corner != i) continue;
                constexpr float kLess = 1.0f / 32768;
                v.x = face_normals[f][0] * kLess + v.x;
                v.y = face_normals[f][1] * kLess + v.y;
                v.z = face_normals[f][2] * kLess + v.z;
                found = true;
            }
            if (found) make_unit(&v);
        }
        set_normal(i, &v);
        const uint32_t colour = colours ? *value<uint32_t>(m, Mesh::Part6, i) : ~0u;
        std::memcpy(&v, &colour, 4);
        set_colour(i, reinterpret_cast<const uint8_t*>(&v));
        if (places) texture_place(m, i, &v); else v = {};
        set_texture_place(i, &v);
        if (m->bones && bones_of) set_bones(i, bones_of[i]); // bones without weights: the original reads through address 0 here
    }
    unlock();
    if (form == Reflecting || form == ReflectingSkinned) find_tangents(m);
    if (m->flags & Mesh::KeepsValues) { flags |= MeshHasValues; return; }
    for (const uint32_t part : {uint32_t(Mesh::Normals), uint32_t(Mesh::Places), uint32_t(Mesh::Part6)}) {
        auto* const d = ptr<MeshData>(part_of(m, part));
        if (!d || --d->users) continue;
        engine_heap().release(d);
        set_part(const_cast<Mesh*>(m), part, 0);
    }
    flags &= ~uint32_t(MeshHasValues);
}

// ---- vertices ----------------------------------------------------------------------------------------------------------------------------
void Drawable::lock() { if (vertex_locks++ < 1 && !vertex_memory) vertex_memory = guest::to_guest(device::lock(vertices->buffer)); }
void Drawable::unlock() {
    if (--vertex_locks >= 1 || !vertex_memory) return;
    keep_copy(vertices.get(), ptr(vertex_memory));
    device::unlock(vertices->buffer);
    vertex_memory = 0;
}
void Drawable::lock_all(uint8_t more) {
    if (!more) { lock(); return; }
    constexpr uint32_t kDiscard = 0x2000;
    vertex_memory = guest::to_guest(device::lock(vertices->buffer));
    if (!more_vertices) {
        start_render_buffers();
        create_vertices(stride_of(form) * vertex_count, kDynamic, 0, 0, &more_vertices);
    }
    more_memory = guest::to_guest(device::lock(more_vertices->buffer, 0, 0, kDiscard));
}
void Drawable::unlock_all(uint8_t more) {
    if (!more) { unlock(); return; }
    if (vertex_memory) {
        keep_copy(vertices.get(), ptr(vertex_memory));
        device::unlock(vertices->buffer);
        vertex_memory = 0;
    }
    keep_copy(more_vertices.get(), ptr(more_memory));
    device::unlock(more_vertices->buffer);
    more_memory = 0;
}
Vector* Drawable::place(uint32_t i, Vector* to) {
    if (elements[Place].offset == 0xff) { *to = {}; return to; }
    const bool open = vertex_memory;
    if (!open) lock();
    const uint8_t* const v = vertex(i, Place);
    if (elements[Place].type == Float3) { std::memcpy(to, v, 12); to->w = 0; }
    else if (elements[Place].type == Float4) std::memcpy(to, v, 16);
    if (!open) unlock();
    return to;
}
void Drawable::set_place(uint32_t i, const Vector* v) {
    if (elements[Place].offset == 0xff) return;
    lock();
    if (elements[Place].type == Float3) std::memcpy(vertex(i, Place), v, 12);
    else if (elements[Place].type == Float4) std::memcpy(vertex(i, Place), v, 16);
    unlock();
}
void Drawable::set_normal(uint32_t i, const Vector* v) {
    if (elements[Normal].offset == 0xff) return;
    lock();
    std::memcpy(vertex(i, Normal), v, 12);
    unlock();
}
// Elements 2, 11 and 12: three numbers. Where a vertex has none, the original gives (0, -1, 0, 0).
namespace {
Vector* direction_of(Drawable* d, uint32_t element, uint32_t i, Vector* to) {
    if (d->elements[element].offset == 0xff) *to = {0, -1, 0, 0};
    else {
        std::memcpy(to, guest::ptr(d->vertex_memory + uint32_t(d->stride) * i + d->elements[element].offset), 12);
        to->w = 0;
    }
    return to;
}
}
Vector* Drawable::normal(uint32_t i, Vector* to) { return direction_of(this, Normal, i, to); }
Vector* Drawable::tangent(uint32_t i, Vector* to) { return direction_of(this, Tangent, i, to); }
Vector* Drawable::binormal(uint32_t i, Vector* to) { return direction_of(this, Binormal, i, to); }
Vector* Drawable::texture_place_of(uint32_t i, Vector* to) {
    if (elements[Texture].offset == 0xff) { *to = {0, 0, 0, 0}; return to; }
    const uint8_t type = elements[Texture].type;
    const uint8_t* const from = vertex(i, Texture);
    if (const uint32_t bytes = type == Float1 ? 4 : type == Float2 ? 8 : type == Float3 ? 12 : 0) {
        std::memcpy(to, from, bytes);
        std::memset(reinterpret_cast<char*>(to) + bytes, 0, 16 - bytes);
    }
    return to;
}
void Drawable::colour(uint32_t i, uint8_t* rgba) {
    if (elements[Colour].offset == 0xff) { std::memset(rgba, 0xff, 4); return; }
    if (elements[Colour].type != Colours) return;
    const uint8_t* const bgra = vertex(i, Colour);
    rgba[3] = bgra[3];
    rgba[0] = bgra[2];
    rgba[1] = bgra[1];
    rgba[2] = bgra[0];
}
void Drawable::colour_parts(uint32_t i, float* parts) {
    constexpr float kPart = 1.0f / 255;
    uint8_t rgba[4];
    std::memcpy(rgba, &i, 4);                            // what the original has there if the colour is of another type
    colour(i, rgba);
    for (uint32_t k = 0; k < 4; ++k) parts[k] = float(rgba[k]) * kPart;
}
void Drawable::set_colour_parts(uint32_t i, const float* parts) {
    uint8_t rgba[4];
    for (uint32_t k = 0; k < 4; ++k) rgba[k] = uint8_t(int32_t(float(x87(parts[k]) * x87(255.0f))));
    set_colour(i, rgba);
}
void Drawable::set_tangent(uint32_t i, const Vector* v) {
    if (elements[Tangent].offset != 0xff) std::memcpy(vertex(i, Tangent), v, 12);
}
DrawGroup* Drawable::group(uint32_t i) { return groups.get() + i; }
void Drawable::draw_group(uint32_t i) { draw(group(i)); }

void Drawable::find_tangents(const Mesh* m) {
    constexpr float kLeastArea = 0.001f, kNoLength = 9.99999975e-06f;
    const uint32_t bytes = vertex_count * 16;
    // Two sums for each vertex, as the original, in blocks of the engine's heap: along u and along v.
    auto* const along_u = static_cast<Vector*>(bytes ? engine_heap().allocate(16, bytes) : nullptr);
    auto* const along_v = static_cast<Vector*>(bytes ? engine_heap().allocate(16, bytes) : nullptr);
    if (bytes) {
        std::memset(static_cast<void*>(along_u), 0, bytes);
        std::memset(static_cast<void*>(along_v), 0, bytes);
    }
    const Face* const faces = values<Face>(m, Mesh::Faces);
    const port::Temporary<Vector> room_place, room_uv;
    for (uint32_t f = 0; f < m->faces; ++f) {
        const uint16_t* const corner = faces[f].vertex;
        Vector p[3];
        float uv[3][2];
        for (uint32_t k = 0; k < 3; ++k) {
            const uint32_t i = corner[k];                // NOLINT(clang-analyzer-core.NullDereference): a mesh with faces has the list
            place_of_vertex(m, i, &*room_place);
            p[k] = *room_place;
            if (Drawable* const d = with_values(m)) {
                d->texture_place_of(i, &*room_uv);
                uv[k][0] = room_uv->x, uv[k][1] = room_uv->y;
            } else if (part_of(m, Mesh::Places)) std::memcpy(uv[k], value<float[2]>(m, Mesh::Places, i), 8);
            else uv[k][0] = uv[k][1] = 0;
        }
        // The original also finds the normal of the face here, from those of the corners, and does nothing with it.
        const float e1x = p[1].x - p[0].x, e1y = p[1].y - p[0].y, e1z = p[1].z - p[0].z;
        const float e2x = p[2].x - p[0].x, e2y = p[2].y - p[0].y, e2z = p[2].z - p[0].z;
        const float du1 = uv[1][0] - uv[0][0], du2 = uv[2][0] - uv[0][0];
        const float dv1 = uv[1][1] - uv[0][1], dv2 = uv[2][1] - uv[0][1];
        float area = dv2 * du1 - dv1 * du2;
        area = area > kLeastArea ? area : kLeastArea;
        const float by = 1.0f / area;
        const float ux = (dv2 * e1x - dv1 * e2x) * by, uy = (dv2 * e1y - dv1 * e2y) * by, uz = (dv2 * e1z - dv1 * e2z) * by;
        const float vx = (du1 * e2x - du2 * e1x) * by, vy = (du1 * e2y - du2 * e1y) * by, vz = (du1 * e2z - du2 * e1z) * by;
        for (uint32_t k = 0; k < 3; ++k) {
            Vector& u = along_u[corner[k]];
            Vector& v = along_v[corner[k]];
            u.x += ux, u.y += uy, u.z += uz;
            v.x = vx + v.x, v.y += vy, v.z += vz;
        }
    }
    lock();
    const port::Temporary<Vector> room_t, room_b, room_normal, room_other, room_sum;
    Vector& t = *room_t;
    std::vector<uint32_t> same;                          // the vertices at one place (the original has room for 56)
    for (int32_t i = 0; i < int32_t(vertex_count); ++i) {
        Vector& u = along_u[i];
        Vector& v = along_v[i];
        const float length_u = float(square_root(x87(u.x) * u.x + x87(u.z) * u.z + x87(u.y) * u.y));
        const float length_v = float(square_root(x87(v.z) * v.z + x87(v.y) * v.y + x87(v.x) * v.x));
        if (length_u == 0.0f || length_v == 0.0f) {
            u = {1, 0, 0, 0};
            v = {0, 1, 0, 0};
        } else {
            const float su = 1.0f / length_u;
            u.x *= su, u.y *= su, u.z *= su;
            const float sv = 1.0f / length_v;
            v.x *= sv, v.y *= sv, v.z *= sv;
        }
        normal(i, &*room_normal);
        const Vector n = *room_normal;
        // Made square to the normal.
        const float s = 0.0f - (u.z * n.z + n.x * u.x + n.y * u.y);
        const float z = s * n.z + u.z, y = s * n.y + u.y, x = s * n.x + u.x;
        const float length = float(square_root(x87(z) * z + x87(y) * y + x87(x) * x));
        if (0.0f < length) {
            const float scale = 1.0f / length;
            u.x = scale * x, u.y = y * scale, u.z = z * scale;
        } else {
            const Vector ones{1, 1, 1, 1};
            zge::normalize(&u, &ones);
        }
        // Which way the picture runs across the surface.
        const float cx = u.z * n.y - n.z * u.y, cy = n.z * u.x - u.z * n.x, cz = n.x * u.y - n.y * u.x;
        const float handed = 0.0f > cz * v.z + cx * v.x + v.y * cy ? -1.0f : 1.0f;
        texture_place_of(i, &*room_other);
        room_other->z = handed;
        set_texture_place(i, &*room_other);
        u.x = handed * u.x, u.y = handed * u.y, u.z = u.z * handed;
        set_tangent(i, &u);
        // The vertices before this one that lie at the same place get the same tangent.
        place(i, &*room_place);
        same.assign(1, uint32_t(i));
        t = u;
        for (int32_t j = i - 1; j >= 0; --j) {
            place(j, &*room_uv);
            if (room_uv->x != room_place->x || room_uv->y != room_place->y || room_uv->z != room_place->z) continue;
            const Vector* const other = tangent(j, &*room_other);
            t.x = other->x + t.x, t.y = other->y + t.y, t.z = other->z + t.z;
            same.push_back(uint32_t(j));
        }
        if (same.size() < 2) continue;
        if (kNoLength > std::fabs(t.x) && kNoLength > std::fabs(t.y) && kNoLength > std::fabs(t.z)) t = u;
        const float sum = float(square_root(x87(t.z) * t.z + x87(t.y) * t.y + x87(t.x) * t.x));
        if (0.0f < sum) {
            const float scale = 1.0f / sum;
            t.x = scale * t.x, t.y = scale * t.y, t.z = scale * t.z;
        } else {
            const Vector ones{1, 1, 1, 1};
            zge::normalize(&t, &ones);
        }
        for (const uint32_t j : same) set_tangent(j, &t);
    }
    unlock();
    engine_heap().release(along_u);
    engine_heap().release(along_v);
}
void Drawable::set_colour(uint32_t i, const uint8_t* rgba) {
    if (elements[Colour].offset == 0xff || elements[Colour].type != Colours) return;
    const uint8_t bgra[] = {rgba[2], rgba[1], rgba[0], rgba[3]};
    std::memcpy(vertex(i, Colour), bgra, 4);
}
void Drawable::set_texture_place(uint32_t i, const Vector* v) {
    if (elements[Texture].offset == 0xff) return;
    const uint8_t type = elements[Texture].type;
    if (const uint32_t bytes = type == Float1 ? 4 : type == Float2 ? 8 : type == Float3 ? 12 : 0) std::memcpy(vertex(i, Texture), v, bytes);
}
void Drawable::set_bones(uint32_t i, uint8_t* pairs) {
    constexpr float kPart = 1.0f / 255;
    if (elements[Weights].offset == 0xff) return;
    uint32_t count = 0;
    while (count < 4 && pairs[count * 2]) ++count;
    uint8_t* const w = vertex(i, Weights);
    if (elements[Weights].type == Float4) for (uint32_t k = 0; k < 4; ++k) {
        const float part = k < count ? float(pairs[k * 2 + 1]) * kPart : 0;
        std::memcpy(w + k * 4, &part, 4);
    } else if (elements[Weights].type == Bytes4) {
        uint8_t rest = 0xff;
        for (uint32_t k = 0; k < count; ++k) rest = uint8_t(rest - pairs[k * 2 + 1]);
        if (count) pairs[count * 2 - 1] = uint8_t(pairs[count * 2 - 1] + rest);
        for (uint32_t k = 0; k < 4; ++k) w[k] = k < count ? pairs[k * 2 + 1] : 0;
    }
    uint8_t* const b = vertex(i, Bones);
    for (uint32_t k = 0; k < 4; ++k) {
        const uint8_t bone = k < count ? pairs[k * 2] : 0;
        if (elements[Bones].type == Shorts4) {
            const int16_t constant = constant_of_bone(bone);
            std::memcpy(b + k * 2, &constant, 2);
        } else if (elements[Bones].type == Float4) {
            const float constant = !bone ? 0.0f : bone <= 32 ? float(bone - 1) * 3.0f : float(bone - 1) * 3.0f + 60.0f;
            std::memcpy(b + k * 4, &constant, 4);
        }
    }
}

// ---- of a mesh ---------------------------------------------------------------------------------------------------------------------------
void* material_set(const Mesh* m, int32_t i) {
    const auto* const all = ptr<const PointerArray>(part_of(m, Mesh::Materials));
    return all && i < int32_t(all->count) ? all->items.get()[i].get() : nullptr;
}
uint16_t material_set_count(const Mesh* m) { return uint16_t(ptr<const PointerArray>(part_of(m, Mesh::Materials))->count); }
addr mesh_of(const MeshUse* u) { return u->mesh; }
void add_material_set(Mesh* m, void* set) {
    const addr old = part_of(m, Mesh::Materials);
    auto* all = ptr<PointerArray>(old);
    if (!all) all = create_pooled_array(2);
    else if (all->count == all->capacity) {
        PointerArray* const larger = create_array(4);
        for (uint32_t i = 0; i < all->count; ++i) append(larger, all->items.get()[i].get());
        destroy(all);
        all = larger;
    }
    set_part(m, Mesh::Materials, guest::to_guest(all));
    append(all, set);
}
void place_of_vertex(const Mesh* m, uint32_t i, Vector* to) {
    if (Drawable* const d = with_values(m)) d->place(i, to);
    else std::memcpy(to, ptr<const Vector>(m->positions) + i, 12);
}
Vector* normal_of_face(const Mesh* m, uint32_t face, Vector* to) {
    const Face& f = values<Face>(m, Mesh::Faces)[face];
    const port::Temporary<Vector> room;
    Vector at[3];
    for (uint32_t k = 0; k < 3; ++k) { place_of_vertex(m, f.vertex[k], &*room); at[k] = *room; }
    const Vector a{at[1].x - at[0].x, at[1].y - at[0].y, at[1].z - at[0].z, 0}, b{at[2].x - at[1].x, at[2].y - at[1].y, at[2].z - at[1].z, 0};
    *to = {a.y * b.z - b.y * a.z, a.z * b.x - b.z * a.x, a.x * b.y - b.x * a.y, 0};
    port::garbage(&to->w, 4);                            // of the stack
    make_unit(to);
    return to;
}
Vector* texture_place(const Mesh* m, uint32_t i, Vector* to) {
    *to = {0, 0, 1, 1};
    if (part_of(m, Mesh::Places)) std::memcpy(to, value<float[2]>(m, Mesh::Places, i), 8);
    return to;
}
int32_t edge_of(const Mesh* m, int32_t n, Ptr<Edge>* to) {
    constexpr addr kEdge = 0x4a45478;
    const Face& f = values<Face>(m, Mesh::Faces)[n / 3];
    const int32_t corners = f.corners & 15, k = n % 3;
    auto& e = ref<Edge>(kEdge);
    *to = {kEdge};
    e = {f.vertex[k % corners], f.vertex[(k + 1) % corners]};
    return (k + 1) / corners;
}
int32_t edge_number(uint32_t, int32_t face, int32_t edge) { return face * 3 + edge; }
} // namespace xmn::zge
