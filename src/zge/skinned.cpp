// Meshes that follow bones, as their shadows are drawn, and how a drawable puts its triangles on the screen.
#include "zge/drawable.h"
#include "zge/material.h"
#include "zge/math.h"
#include "zge/original.h"
#include "zge/shader_state.h"
#include "zge/xbox_material.h"
#include <algorithm>
#include <cstring>
#include <utility>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr addr kNextConstant = 0x8e03e4, kMaskFlags = 0x49c537a, kView = 0x4bdf404;
constexpr uint32_t kConstants = 96, kNone = ~0u;         // so many the shaders for these shadows may use
constexpr int32_t kLightConstants = 60;                  // between those of bones 32 and 33
struct SavedConstants {                                  // the shaders of shadows use other places than the usual ones
    Vector all[kConstants];
    struct Move { uint32_t from, to; };
    SavedConstants(addr moves, uint32_t count) {
        std::memcpy(all, shader_state()->constant(0), sizeof all);
        for (const Move& m : std::span(ptr<const Move>(moves), count)) shader_state()->set_constants(int32_t(m.to), shader_state()->constant(m.from), 1);
    }
    ~SavedConstants() {
        std::memcpy(shader_state()->constant(0), all, sizeof all);
        shader_state()->send_all_constants();
    }
};
int32_t bone_of(int32_t constant) { return (constant > int32_t(kConstants) ? constant - kLightConstants : constant) / 3; }
void set_bone(int32_t constant, const Matrix* m) {       // three rows, as the shader wants them
    Vector v[3];
    v[0] = {m->row[0].x, m->row[1].x, m->row[2].x, m->row[3].x};
    v[1] = {m->row[0].y, m->row[1].y, m->row[2].y, m->row[3].y};
    v[2] = {m->row[0].z, m->row[1].z, m->row[2].z, m->row[3].z};
    shader_state()->set_constants(constant, v, 3);
}
void use(const Drawable* d) { device::use_vertices(d->vertices->buffer, stride_of(d->form)); }
int32_t next_constant() { return std::exchange(ref<int32_t>(kNextConstant), ref<int32_t>(kNextConstant) + 3); }
bool has_room(uint32_t for_bones) { return ref<uint32_t>(kNextConstant) + for_bones * 3 < kConstants; }

// Vertices of a strip without indices, put in between.
void insert_two(Drawable* d, uint32_t at, const EdgeVertex* two) {
    Ptr<RenderBuffer> fresh;
    start_render_buffers();
    create_vertices((d->vertex_count + 2) * uint32_t(sizeof(EdgeVertex)), 0, 0, 0, &fresh);
    auto* const to = static_cast<EdgeVertex*>(device::lock(fresh->buffer));
    const auto* const from = ptr<const EdgeVertex>(d->vertex_memory);
    std::memcpy(to, from, at * sizeof *to);
    std::memcpy(to + at, two, 2 * sizeof *to);
    std::memcpy(to + at + 2, from + at, (d->vertex_count - at) * sizeof *to);
    device::unlock(d->vertices->buffer);
    start_render_buffers();
    release_vertices(d->vertices.get());
    d->vertices = fresh;
    d->vertex_count += 2;
    d->vertex_memory = guest::to_guest(to);
}
void start_mask() {                                      // from now on everything drawn sets the stencil
    using namespace device;
    enum : uint32_t { StencilEnable = 52, StencilFail, StencilDepthFail, StencilPass, StencilFunction, StencilReference, StencilMask, Keep = 1, Replace = 3 };
    ref<uint8_t>(kMaskFlags) |= 4;
    set_state(StencilEnable, 1);
    set_state(StencilMask, 0xff);
    set_state(StencilReference, 0);
    set_state(StencilFunction, Always);
    set_state(StencilFail, Keep);
    set_state(StencilDepthFail, Keep);
    set_state(StencilPass, Replace);
}
struct ObjectView { addr mesh, materials, unknown_08; uint8_t alpha[3], unknown_0f; uint32_t unknown_10[4]; }; // of a graphic object, +140
ObjectView& view_of(GraphicObject* o) { return ref<ObjectView>(guest::to_guest(o) + 0x140 + ref<uint32_t>(kView) * uint32_t(sizeof(ObjectView))); }

// The matrix that takes a vertex of the mesh along with its bone.
void follow(Matrix* to, const PartPose* poses, const Pivot* p, bool other_order) {
    *to = poses[p->bone - 1].matrix;
    const x87 x = p->place[0], y = p->place[1], z = p->place[2];
    const Vector& a = to->row[0], & b = to->row[1], & c = to->row[2];
    const float by_x = float(other_order ? x * a.x + z * c.x + y * b.x : z * c.x + y * b.x + x * a.x), by_y = float(z * c.y + y * b.y + x * a.y);
    const x87 by_z = z * c.z + y * b.z + x * a.z;
    Vector& place = to->row[3];
    place.x = float(x87(place.x) - by_x);
    place.y = float(x87(place.y) - by_y);
    place.z = float(place.z - by_z);
    to->row[0].w = to->row[1].w = to->row[2].w = 0;
    place.w = 1;
}
} // namespace

void Drawable::draw(const DrawGroup* g) {
    using namespace device;
    flags &= ~uint32_t(Unknown4);
    switch (g->kind) {
    case DrawGroup::List: draw_indexed(Triangles, g->first_vertex, g->vertices, g->first_index, g->indices / 3); break;
    case DrawGroup::Fan: draw_indexed(Fan, g->first_vertex, g->vertices, g->first_index, g->indices - 2); break;
    case DrawGroup::Strip:
        if (flags & WithoutIndices) draw_vertices(Strip, g->first_vertex, g->vertices - 2);
        else draw_indexed(Strip, g->first_vertex, g->vertices, g->first_index, g->indices - 2);
        break;
    case DrawGroup::Lines: draw_indexed(Lines, g->first_vertex, g->vertices, g->first_index, g->indices - 2); break;
    }
}
Matrix* Drawable::bone(int32_t i, DrawGroup* g) { return own_bones ? &bones[i] : &g->bones[i]; }
Matrix* Drawable::bone_of_constant(int32_t constant, DrawGroup* g) { return bone(bone_of(constant), g); }
void Drawable::skin(const DrawGroup* g) {
    const auto* v = ptr<const SkinVertex>(vertex_memory) + g->first_vertex;
    auto* to = ptr<SkinVertex>(more_memory) + g->first_vertex;
    const port::Temporary<Vector> part;
    for (uint32_t i = 0; i < g->vertices; ++i, ++v, ++to) {
        for (uint32_t k = 0; k < 4 && (!k || v->weights[k]); ++k) {
            const Matrix* const m = bone_of_constant(v->bones[k], const_cast<DrawGroup*>(g));
            const float weight = float(v->weights[k]) / 255.0f;
            original::transform_place(k ? static_cast<void*>(&*part) : to->place, v->place, m);
            if (!k) {
                for (float& f : to->place) f *= weight;
                original::transform_normal(to->normal, v->normal, m); // the first bone alone turns it
            } else {
                to->place[0] += part->x * weight;
                to->place[1] += part->y * weight;
                to->place[2] += part->z * weight;
            }
        }
        std::memcpy(to->colour, v->colour, 12);          // and the place in the texture
    }
}

// The graphics card has room for some of the bones only. So the triangles are drawn in several parts, and the bones of the vertices are numbered
// anew for each. If all of them fit at once, that stays so.
void Drawable::draw_skinned(DrawGroup* g) {
    constexpr int32_t kFirstConstant = 25;
    if (g->one_part == 1) {
        for (uint32_t i = 0; i < SkinPart::kBones; ++i) set_bone(g->constant[i], bone(int32_t(i), g));
        use(this);
        if (indices) device::use_indices(indices->buffer);
        device::draw_indexed(device::Strip, g->first_vertex, g->vertices, g->first_index, g->indices - 2);
        return;
    }
    const uint32_t bytes = g->vertices * uint32_t(sizeof(SkinVertex));
    if (!g->index_copy) {
        g->index_copy = ptr_to(static_cast<uint16_t*>(original::c_malloc(g->indices * 2)));
        std::memcpy(g->index_copy.get(), ptr(indices->copy + g->first_index * 2), g->indices * 2);
        locked_indices = 0;
    }
    if (!g->vertex_copy) {
        g->vertex_copy = ptr_to(static_cast<SkinVertex*>(original::c_malloc(bytes)));
        std::memcpy(g->vertex_copy.get(), ptr(vertices->copy + stride_of(form) * g->first_vertex), bytes);
        vertex_memory = 0;
    }
    const uint16_t* const index = g->index_copy.get();
    auto* const done = static_cast<uint32_t*>(original::c_malloc(g->vertices * 4));
    uint32_t first = 0, n = 0;
    for (;;) {
        std::memset(done, 0, g->vertices * 4);
        const uint32_t from = stride_of(form) * g->first_vertex, count = stride_of(form) * g->vertices;
        constexpr addr kLockedFrom = 0x4aaf4cc, kLockedBytes = 0x4aaf4d0;
        ref<uint32_t>(kLockedFrom) = from;
        ref<uint32_t>(kLockedBytes) = count;
        auto* const v = static_cast<SkinVertex*>(device::lock(vertices->buffer, from, count));
        std::memcpy(v, g->vertex_copy.get(), bytes);
        std::fill_n(g->constant, SkinPart::kBones, int32_t(kNone));
        ref<int32_t>(kNextConstant) = kFirstConstant;
        const auto renumber = [&](int16_t& constant) {
            int32_t& to = g->constant[bone_of(constant)];
            if (to == int32_t(kNone)) {
                set_bone(ref<int32_t>(kNextConstant), bone_of_constant(constant, g));
                to = next_constant();
            }
            constant = int16_t(to);
        };
        for (; n < g->indices && has_room(1); ++n) {
            const uint32_t i = index[n] - g->first_vertex;
            if (done[i]) continue;
            done[i] = 1;
            SkinVertex& w = v[i];
            uint32_t bones_used = 1;
            while (bones_used < 4 && w.weights[bones_used]) ++bones_used;
            for (uint32_t k = 0; k < bones_used; ++k) renumber(w.bones[k]);
            for (uint32_t k = bones_used + 1; k < 4; ++k) w.weights[k] = 0;
            const uint8_t as_colour[] = {w.weights[2], w.weights[1], w.weights[0], w.weights[3]};
            std::memcpy(w.weights, as_colour, 4);
        }
        keep_copy(vertices.get(), v, from, int32_t(count));
        device::unlock(vertices->buffer);
        vertex_memory = 0;
        use(this);
        if (indices) device::use_indices(indices->buffer);
        device::draw_indexed(device::Strip, g->first_vertex, g->vertices, g->first_index + first, n - first - 2);
        if (n >= g->indices) break;
        n -= 3 + ((n - 1) & 1);                          // the next part begins with the same edge, and with the same side in front
        first = n;
    }
    if (!first) {
        g->one_part = 1;
        original::c_free(g->index_copy.get());
        g->index_copy = {};
        original::c_free(g->vertex_copy.get());
        g->vertex_copy = {};
    }
    original::c_free(done);
}

// ---- shadows -----------------------------------------------------------------------------------------------------------------------------
void Drawable::split_shadow() {
    constexpr int32_t kFirstConstant = 11;
    EdgeVertex last[3];                                  // as they were, before their bones got new numbers
    uint32_t first = 0, i = 0;
    lock();
    for (;;) {
        SkinPart part{};
        std::ranges::fill(part.constant, int32_t(kNone));
        ref<int32_t>(kNextConstant) = kFirstConstant;
        for (; i < vertex_count; ++i) {
            EdgeVertex& v = ptr<EdgeVertex>(vertex_memory)[i];
            last[0] = last[1];
            last[1] = last[2];
            last[2] = v;
            for (int16_t& constant : v.bones) {
                int32_t& to = part.constant[bone_of(constant)];
                if (to == int32_t(kNone)) to = next_constant();
                constant = int16_t(to);
            }
            if (!has_room(3)) break;
        }
        const bool all = i == vertex_count;
        const bool odd = i & 1;
        part.first = first;
        if (all) part.count = i - first;
        else if (odd) {                                  // this one still belongs to the part; the next part begins with the last two, again
            insert_two(this, i + 1, &last[1]);
            part.count = ++i - first;
        } else {
            ptr<EdgeVertex>(vertex_memory)[i] = last[2];
            insert_two(this, i, &last[0]);
            part.count = i - first;
        }
        parts.add(part);
        first = i;
        if (i >= vertex_count) break;
    }
    unlock();
    is_split = 1;
}
void Drawable::draw_part(const SkinPart* p, DrawGroup* g) {
    for (uint32_t i = 0; i < SkinPart::kBones; ++i) if (p->constant[i] != int32_t(kNone)) set_bone(p->constant[i], bone(int32_t(i), g));
    device::draw_vertices(device::Strip, p->first, p->count - 2);
}
void Drawable::draw_shadow() {
    constexpr addr kMoves = 0x8385b8;
    enum : uint32_t { StencilDepthFail = 54, StencilPass, ColourWrite = 168, Keep = 1, IncreaseUpTo = 4, DecreaseDownTo = 5, Clockwise = 2, CounterClockwise = 3 };
    DrawGroup* const g = groups.get();
    if (!g->indices) return;
    {
        const SavedConstants saved(kMoves, 10);
        if (!is_split) split_shadow();
        use(this);
        for (uint32_t pass = 0; pass < 2; ++pass) {
            device::set_state(device::CullMode, pass ? Clockwise : CounterClockwise);
            device::set_state(StencilPass, Keep);
            device::set_state(StencilDepthFail, pass ? DecreaseDownTo : IncreaseUpTo);
            for (const SkinPart* p = parts.first.get(); p != parts.last.get(); ++p) draw_part(p, g);
        }
    }
    device::set_state(ColourWrite, 15);
    device::forget_states();
}

// ---- objects whose picture is a mask, too ------------------------------------------------------------------------------------------------
void draw_mask_of_group(Drawable* d, DrawGroup* g, const MaterialSet* set, uint32_t, GraphicObject* o, ShaderKey* key) {
    constexpr addr kMoves = 0x8391a8;
    constexpr uint32_t kUnknown = 0x2000000;
    Material* const m = ref<Ptr<Material>>(guest::to_guest(set) + sizeof(MaterialSet) + g->material * 4).get();
    if (!g->indices || !(m->look & Material::InMask)) return;
    original::add_material_to_key(m, key);
    key->kind = (key->kind & ~kUnknown) | (o->unknown_04[0] << 22 & kUnknown);
    const ObjectView& view = view_of(o);
    if (!use_and_draw(m, 0, key->kind, key->vertices, uint8_t(o->unknown_1c >> 20), view.alpha[0], view.alpha[1], view.alpha[2], 0)) return;
    const SavedConstants saved(kMoves, 24);
    d->draw_skinned(g);
}
void draw_skinned_mesh(GraphicObject* o) {
    constexpr uint32_t kSkinnedKey = 0x10000, kStencilEnable = 52;
    const ObjectView& view = view_of(o);
    const auto* const mesh = ptr<const Mesh>(view.mesh);
    const auto* const set = ptr<const MaterialSet>(view.materials);
    Drawable* const d = ptr<Drawable>(mesh->drawable);
    start_mask();
    const port::Temporary<ShaderKey> key;
    *key = {0, kSkinnedKey | (d->form & 0x3f) << 9};
    original::use_matrix_of(o, &o->world);
    original::add_lights_to_key(o, &*key);
    auto* const pivots = ptr<PointerArray>(part_of(mesh, Mesh::Pivots));
    const addr sets = part_of(mesh, Mesh::Bones);
    if (!sets) {
        if (!pivots->count) pivots->current = -1;
        else {
            pivots->current = 0;
            while (const auto* const p = static_cast<const Pivot*>(pivots->items.get()[pivots->current].get())) {
                follow(&d->bones[p->bone - 1], o->bones.get(), p, false);
                if (pivots->current < 0 || ++pivots->current >= pivots->count) { pivots->current = -1; break; }
            }
        }
    } else for (uint32_t i = 0; i < d->group_count; ++i) {
        struct BoneSet { uint16_t unknown_00, count; uint8_t bone[36]; };
        DrawGroup& g = d->groups.get()[i];
        const BoneSet& s = ref<BoneSet>(sets + uint32_t(sizeof(MeshData)) + g.bone_set * uint32_t(sizeof(BoneSet)));
        for (uint32_t k = 0; k < s.count; ++k) {
            const uint8_t bone = s.bone[k];
            const auto* const p = bone ? static_cast<const Pivot*>(at(pivots, bone - 1)) : nullptr;
            if (p && p->bone == bone) follow(&g.bones[k], o->bones.get(), p, true);
        }
    }
    d->own_bones = !sets;
    for (uint32_t i = 0; i < d->group_count; ++i) {
        DrawGroup& g = d->groups.get()[i];
        if (g.indices && ref<Ptr<Material>>(guest::to_guest(set) + sizeof(MaterialSet) + g.material * 4)->look & Material::InMask) draw_mask_of_group(d, &g, set, 0, o, &*key);
    }
    device::set_state(kStencilEnable, 0);
    ref<uint8_t>(kMaskFlags) &= uint8_t(~4);
    d->flags &= ~uint32_t(Drawable::Unknown4);
}
} // namespace xmn::zge
