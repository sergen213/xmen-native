// Drawing the graphic objects of a scene, see scene_objects.h.
#include "zge/scene_objects.h"
#include "zge/camera.h"
#include "zge/graphic_object.h"
#include "zge/level_grid.h"
#include "zge/material.h"
#include "zge/object_lights.h"
#include "zge/original.h"
#include "zge/render_list.h"
#include "zge/shadow.h"
#include "zge/xbox_material.h"
#include "zge/containers.h"
#include <cstring>
#include <string_view>
#include <utility>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr addr kMaskFlags = 0x49c537a;
using original::kPictureNeeds;
constexpr addr kSorted = 0x4a73d70, kSortedCount = 0x4aaf528, kSortedKinds = 0x4a568b0, kSortedKindsCount = 0x4aaf52c, kNeverRead = 0x85d220;
enum : uint32_t { StencilEnable = 52, StencilFail, StencilDepthFail, StencilPass, StencilFunction, StencilReference, StencilMask, SlopeBias = 175, DepthBias = 195 };
enum ObjectBits : uint32_t { ShowsSkins = 8, First = 0x4000, WithoutLights = 0x200000 }; // GraphicObject::draw_flags
constexpr uint32_t kOnlyForSkins = 0x2000000, kIgnoresColours = 0x1000000; // ShaderKey::kind
constexpr uint32_t kSlotFades = 3;                       // of a MaterialKind: 1 if the whole object may fade

uint8_t faded(uint8_t alpha, const GraphicObject* o) { return uint8_t(int32_t(float(x87(alpha) * o->fade))); }
uint8_t times(uint8_t alpha, float factor) { return uint8_t(int32_t(float(x87(alpha) * factor))); }
uint8_t alpha_of(const GraphicObject* o) { return uint8_t(o->look >> 20); }
MaterialKind* kind_of(const Material* m, uint32_t i) { return m->kinds ? m->kinds->parts[i].get() : nullptr; }
bool fades(MaterialKind* k) { return port::virtual_call<uint32_t>(k, kSlotFades) == 1; }
uint32_t times_drawn(const Material* m) { return m && m->kinds ? m->kinds->count : 1; }
void use(const Drawable* d) {
    device::use_vertices(d->vertices->buffer, stride_of(d->form));
    if (d->indices) device::use_indices(d->indices->buffer);
}
void begin(GraphicObject* o, const Drawable* d, ShaderKey* key) {
    constexpr uint32_t kNotSkinned = 0x40;
    *key = {0, ((d->form & 0x3f) | kNotSkinned) << 9};
    use_matrix_of(o, &o->world);
    add_lights_to_key(o, key);
}
void mark_section(const GraphicObject* o, const Material* m) { // in the stencil: which section of the picture it belongs to
    constexpr uint32_t kMarked = 0x8000, kMark = 0x20;
    device::set_state(StencilReference, o->section << 1 | (m->look & kMarked ? kMark : 0));
}
bool use_part(GraphicObject* o, const ObjectView& view, Material* m, uint32_t part, ShaderKey* key, uint8_t alpha) {
    key->kind = (key->kind & ~kOnlyForSkins) | (o->draw_flags << 22 & kOnlyForSkins);
    return use_and_draw(m, part, key->kind, key->vertices, alpha, view.alpha[0], view.alpha[1], view.alpha[2], 0);
}
// Groups that belong into the mask and that `wanted` takes. alpha: of a part of a material; 0: that part does not show.
template <class Wanted, class Alpha, class Draw> void draw_groups(GraphicObject* o, Drawable* d, const Wanted& wanted, const Alpha& alpha, const Draw& draw) {
    const ObjectView& view = view_of(o);
    const port::Temporary<ShaderKey> key;
    begin(o, d, &*key);
    use(d);
    for (uint32_t i = 0; i < d->group_count; ++i) {
        const DrawGroup* const g = d->groups.get() + i;
        Material* const m = material_of(view.materials.get(), g);
        if (!g->indices || !(m->look & Material::InMask) || !wanted(m)) continue;
        start_mask();
        add_material_to_key(m, &*key);
        mark_section(o, m);
        for (uint32_t part = 0, count = times_drawn(m); part < count; ++part)
            if (const uint8_t a = alpha(m); a && use_part(o, view, m, part, &*key, a)) draw(g, i);
    }
}
// As begin(), with the buffers in use at once.
ShaderKey* begin_and_use(GraphicObject* o, const Drawable* d, ShaderKey* key) {
    begin(o, d, key);
    use(d);
    return key;
}
uint32_t passes_for_lights(const Material* m, const ShaderKey& key) { // more than two lights take three rounds
    const uint32_t lights = (key.vertices & ShaderKey::LightCount) >> 19;
    return m->shine == 0 || !lights ? 1 : lights < 3 ? 2 : 3;
}
} // namespace

ObjectView& view_of(GraphicObject* o) { return o->views[look_index()]; }
Material* material_of(const MaterialSet* set, const DrawGroup* g) { return ref<Ptr<Material>>(guest::to_guest(set) + sizeof(MaterialSet) + g->material * 4).get(); }

void start_mask() {
    enum : uint32_t { Keep = 1, Replace = 3 };
    ref<uint8_t>(kMaskFlags) |= 4;
    device::set_state(StencilEnable, 1);
    device::set_state(StencilMask, 0xff);
    device::set_state(StencilReference, 0);
    device::set_state(StencilFunction, device::Always);
    device::set_state(StencilFail, Keep);
    device::set_state(StencilDepthFail, Keep);
    device::set_state(StencilPass, Replace);
}
void end_mask() {
    device::set_state(StencilEnable, 0);
    ref<uint8_t>(kMaskFlags) &= uint8_t(~4);
}
void add_lights_to_key(GraphicObject* o, ShaderKey* key) {
    enum : uint16_t { HasColours = 0x400, Lit = 0x1000 };
    const uint16_t flags = view_of(o).mesh->flags;
    if (!(flags & Lit) || o->draw_flags & WithoutLights) return;
    key->kind = (key->kind & ~kIgnoresColours) | (flags & HasColours ? 0 : kIgnoresColours);
    const ObjectLights* const l = lights_of(o);
    const port::Temporary<ShaderKey> with;
    *key = *shader_state()->set_lights(&l->colour, &*with, key->kind, key->vertices, l->lights, int32_t(l->count));
}
void add_material_to_key(const Material* m, ShaderKey* key) {
    constexpr uint32_t kTakesLight = 0x20, kAllLights = 0xff << 22; // which kind of light each of the four is
    if (!(m->look & kTakesLight)) key->vertices &= ~kAllLights;
}

// ---- into the lists ----------------------------------------------------------------------------------------------------------------------
int by_material(const SortedGroup* a, const SortedGroup* b) {
    const uint32_t x = a->material->order, y = b->material->order;
    return x < y ? -1 : x != y;
}
void sort_groups(GraphicObject* o, uint32_t, uint32_t, uint32_t distance) {
    // the original still has those that no mission of the game uses
    constexpr addr kDrawTwice = 0x471380, kDrawBright = 0x471f00, kDrawMixed = 0x471a10, kDrawWaving = 0x471630, kDrawGlass = 0x472300, kDrawPlain = 0x4728a0;
    constexpr addr kDrawWaving1 = 0x4b9990, kDrawWaving2 = 0x4b9cb0;
    using enum RenderList::Number;
    constexpr uint32_t kNone = ~0u;
    const auto add = [&](uint32_t list, uint32_t number, uint32_t order, addr draw) {
        ref<Ptr<RenderList>>(original::kRenderLists + list * 4)->add(o, number, 0, order, DrawItem{draw}, kNone, kNone);
    };
    const uint32_t bits = o->draw_flags;
    const bool first = bits & First, with_transparent = (bits & 0x38000) == 0x18000;
    const bool goes_last = ptr<const Camera>(ref<addr>(original::kDrawnCamera))->clears_depth[o->section];
    const uint32_t near_first = first ? 0 : 0xffff - uint16_t(distance), mixed = goes_last ? Last : Mixed;
    const ObjectView& view = view_of(o);
    const Drawable* const d = ptr<const Drawable>(view.mesh->drawable);
    bool done[33] = {};                                  // by the type of the first kind; 0: plain groups of a section that goes last, 1: also those without a kind
    // An object comes into a list once and is then drawn whole; false: this group has to be drawn by itself.
    const auto add_by_type = [&](const Material* m, uint32_t i, uint32_t type) {
        bool& is_done = done[type];
        const auto once = [&](bool& mark, uint32_t list, addr draw) {
            if (!mark) add(list, 1, near_first, draw);
            return mark = true;
        };
        const bool see_through = m->flags & 8;
        switch (type) {
        case 4:
            if (is_done) return false;
            add(goes_last ? Last : Flat, i, 0x7fff, 0);
            return is_done = true;
        case 5:
            if (is_done) return true;
            ref<uint8_t>(kPictureNeeds) |= 0x10;
            ref<uint8_t>(kMaskFlags) |= 2;
            add(Late, 1, first ? 0 : uint16_t(distance), kDrawGlass);
            return true;
        case 6: case 7: case 8:
            if (!is_done) {
                ref<uint8_t>(kMaskFlags) |= 2;
                ref<uint8_t>(kPictureNeeds) |= 0x10;
            }
            return once(is_done, Late, m->ripple_kind == 1 ? kDrawWaving1 : m->ripple_kind == 2 ? kDrawWaving2 : kDrawWaving);
        case 10: add(Single, i, near_first, 0); return true;
        case 14: case 15: return once(is_done, mixed, kDrawMixed);
        case 20: case 21: return !is_done && once(is_done, mixed, kDrawTwice);
        case 1: case 2: break;
        case 13:
            if (see_through) return once(done[1], mixed, kDrawMixed);
            is_done = true;
            return false;
        case 16:
            if (see_through) return once(is_done, mixed, kDrawMixed);
            is_done = true;
            return false;
        default:
            if (see_through) break;
            is_done = true;
            return false;
        }
        return once(is_done, goes_last ? Last : with_transparent ? MixedLater : Mixed, kDrawMixed);
    };
    for (uint32_t i = 0; int32_t(i) < int32_t(d->group_count); ++i) {
        DrawGroup* const g = d->groups.get() + i;
        Material* const m = material_of(view.materials.get(), g);
        if (m->changes && !m->changes->visible) continue;
        if (!(m->flags & 0x100) || !(m->look & Material::InMask)) continue;
        if (!m->kinds) {
            if (!done[1] && m->flags & 8) {
                add(mixed, 1, near_first, kDrawPlain);
                done[1] = true;
            }
        } else if (MaterialKind* const k = kind_of(m, 0)) if (const uint32_t type = k->type()) {
            constexpr uint32_t kGlow = 9;
            if (m->flags & Material::Bright && !done[kGlow]) if (MaterialKind* const last = kind_of(m, 3); last && last->type() == kGlow) {
                ref<uint8_t>(kPictureNeeds) |= 0xa0;
                if (!done[type]) add(Bright, 1, near_first, kDrawBright);
                done[kGlow] = true;
            }
            if (add_by_type(m, i, type)) continue;
        }
        if (goes_last && !done[0]) {
            add(Last, 1, near_first, kDrawPlain);
            done[0] = true;
            continue;
        }
        ref<SortedGroup>(kSorted + ref<uint32_t>(kSortedCount)++ * uint32_t(sizeof(SortedGroup))) = {ptr_to(o), ptr_to(g), ptr_to(m)};
    }
}

// ---- drawing -----------------------------------------------------------------------------------------------------------------------------
void draw_object(GraphicObject* o) {
    const ObjectView& view = view_of(o);
    Drawable* const d = ptr<Drawable>(view.mesh->drawable);
    start_mask();
    if (d) {
        const port::Temporary<ShaderKey> key;
        begin(o, d, &*key);
        use(d);
        for (uint32_t i = 0; i < d->group_count; ++i) {
            const DrawGroup* const g = d->groups.get() + i;
            Material* const m = material_of(view.materials.get(), g);
            if (!g->indices || !(m->look & Material::InMask)) continue;
            add_material_to_key(m, &*key);
            mark_section(o, m);
            uint32_t count = times_drawn(m);
            if (m->look & Material::HasNormals) count = passes_for_lights(m, *key);
            for (uint32_t part = 0; part < count; ++part) if (use_part(o, view, m, part, &*key, alpha_of(o))) d->draw(g);
        }
    }
    end_mask();
}
void draw_mixed_object(GraphicObject* o) {
    Drawable* const d = ptr<Drawable>(view_of(o).mesh->drawable);
    const auto wanted = [](const Material* m) {
        if (MaterialKind* const k = kind_of(m, 0))
            switch (k->type()) { case 1: case 2: case 6: case 7: case 8: return true; default: break; }
        return (m->flags & 8) != 0;
    };
    const auto alpha = [&](const Material* m) {
        constexpr addr kAlphaOfBlend2 = 0x85d224, kAlphaOfBlend3 = 0x85d228;
        uint8_t a = alpha_of(o);
        if (fades(kind_of(m, 0))) a = faded(a, o);
        return m->blend == 2 ? times(a, ref<float>(kAlphaOfBlend2)) : m->blend == 3 ? times(a, ref<float>(kAlphaOfBlend3)) : a;
    };
    const uint32_t shape = geometry_id(o);
    const bool on_wall = shape == 0x7a3a7f2 || shape == 0x8b9b605; // these two lie on the wall behind them
    const auto draw = [&](const DrawGroup* g, uint32_t i) {
        constexpr addr kBiasKnown = 0x4ab6b74;
        const bool closer = on_wall && i == 1;
        const auto bias = [](float depth) { device::set_state(SlopeBias, 0); device::set_state(DepthBias, std::bit_cast<uint32_t>(depth)); };
        if (closer) {
            if (!std::exchange(ref<uint8_t>(kBiasKnown), 1)) bias(0);
            bias(-1e-5f);
        }
        d->draw(g);
        if (closer) bias(0);
    };
    if (d) draw_groups(o, d, wanted, alpha, draw);
    end_mask();
}
void draw_waving_object(GraphicObject* o) {
    const ObjectView& view = view_of(o);
    const Mesh* const mesh = view.mesh.get();
    Drawable* const d = ptr<Drawable>(mesh->drawable);
    const float distance = view.place.z;
    if (std::string_view(o->text) == "AnimObj_heatHaze") { // it is white, whatever its file says
        d->lock();
        for (uint32_t i = 0; i < mesh->vertices; ++i) std::memset(ptr<uint8_t>(d->vertex_memory) + d->stride * i + 0x18, 0xff, 3);
        d->unlock();
    }
    const auto wanted = [](const Material* m) {
        if (!m->kinds) return (m->flags & 8) != 0;
        MaterialKind* const k = kind_of(m, 0);
        const int32_t type = k ? int32_t(k->type()) : 0;
        return type >= 6 && type < 9;
    };
    const auto alpha = [&](const Material* m) {
        uint8_t a = alpha_of(o);
        if (fades(kind_of(m, 0))) a = faded(a, o);
        if (distance < 3) {                              // less and less up to 1
            const float away = distance - 1;
            a = uint8_t(int32_t(float(x87(away > 0 ? away : 0) * 0.5f * a)));
        }
        return a;
    };
    if (d) draw_groups(o, d, wanted, alpha, [&](const DrawGroup* g, uint32_t) { d->draw(g); });
    end_mask();
}


void draw_normal_mapped_object(GraphicObject* o) {
    constexpr uint32_t kNormalMap = 20;                  // the type of its kind
    const ObjectView& view = view_of(o);
    Drawable* const d = ptr<Drawable>(view.mesh->drawable);
    const port::Temporary<ShaderKey> key;
    begin_and_use(o, d, &*key);
    start_mask();
    for (uint32_t i = 0; int32_t(i) < int32_t(d->group_count); ++i) {
        const DrawGroup* const g = d->groups.get() + i;
        Material* const m = material_of(view.materials.get(), g);
        if (!g->indices || !(m->look & Material::InMask) || !m->kinds) continue;
        if (MaterialKind* const k = kind_of(m, 0); !k || k->type() != kNormalMap) continue;
        add_material_to_key(m, &*key);
        mark_section(o, m);
        for (uint32_t part = 0, count = passes_for_lights(m, *key); part < count; ++part) {
            uint8_t alpha = alpha_of(o);
            if (MaterialKind* const k = kind_of(m, part); k && fades(k)) alpha = faded(alpha, o);
            if (!alpha) continue;
            use_part(o, view, m, part, &*key, alpha);
            d->draw(g);                                  // whether there is a shader or not
        }
    }
    end_mask();
}
void draw_glow_object(GraphicObject* o) {
    constexpr uint32_t kGlowPart = 3;
    const ObjectView& view = view_of(o);
    Drawable* const d = ptr<Drawable>(view.mesh->drawable);
    if (!d) return;
    const port::Temporary<ShaderKey> key;
    begin_and_use(o, d, &*key);
    for (uint32_t i = 0; int32_t(i) < int32_t(d->group_count); ++i) {
        const DrawGroup* const g = d->groups.get() + i;
        Material* const m = material_of(view.materials.get(), g);
        if (!g->indices || !(m->look & Material::InMask)) continue;
        add_material_to_key(m, &*key);
        if (m->flags & Material::Bright && use_part(o, view, m, kGlowPart, &*key, m->glow)) d->draw(g);
    }
}
void draw_plain_object(GraphicObject* o) {                // every group, also those without indices or out of the mask
    const ObjectView& view = view_of(o);
    Drawable* const d = ptr<Drawable>(view.mesh->drawable);
    for (uint32_t i = 0; int32_t(i) < int32_t(d->group_count); ++i) {
        const DrawGroup* const g = d->groups.get() + i;
        Material* const m = material_of(view.materials.get(), g);
        start_mask();
        mark_section(o, m);
        const port::Temporary<ShaderKey> key;
        begin(o, d, &*key);
        add_material_to_key(m, &*key);
        use(d);
        for (uint32_t part = 0, count = times_drawn(m); part < count; ++part)
            if (use_part(o, view, m, part, &*key, alpha_of(o))) d->draw(g);
        end_mask();
    }
}
// Sets the shader of the first group's material and turns culling off while the object is in front of the camera and nearer than 100.
// It draws nothing; the original computes all of the object's place as seen and uses its depth only.
void prepare_ripple_object(GraphicObject* o) {
    const ObjectView& view = view_of(o);
    Drawable* const d = ptr<Drawable>(view.mesh->drawable);
    if (!d) return;
    const port::Temporary<ShaderKey> key;
    begin(o, d, &*key);
    Material* const m = material_of(view.materials.get(), d->groups.get());
    if (!(m->look & Material::InMask)) return;
    add_material_to_key(m, &*key);
    if (MaterialKind* const k = m->kinds ? kind_of(m, 0) : nullptr) k->type();
    for (uint32_t part = 0, count = times_drawn(m); part < count; ++part) {
        if (!use_and_draw(m, part, key->kind, key->vertices, alpha_of(o), view.alpha[0], view.alpha[1], view.alpha[2], 0)) continue;
        Camera* const camera = ref<Ptr<Camera>>(original::kDrawingCamera).get();
        camera->derived |= 1u << Camera::View;
        const Matrix& to_view = camera->matrices[Camera::View];
        const Vector& at = o->world.row[3];
        const float depth = ((at.x * to_view.row[0].z + to_view.row[3].z) + at.y * to_view.row[1].z) + at.z * to_view.row[2].z;
        if (camera->near >= depth) continue;
        const float closeness = 1.0f - depth * 0.01f;
        if (1.0f > closeness && 0.0f >= closeness) continue;
        constexpr uint32_t kNoCulling = 1;
        device::set_state(device::CullMode, kNoCulling);
    }
}

namespace {
template <class Alpha> void draw_sorted(addr list, addr count, const Alpha& alpha) {
    constexpr addr kCompare = 0x472870;
    const uint32_t n = ref<uint32_t>(count);
    if (!n) return;
    ShaderState* const s = shader_state();
    s->forget_shader();
    ref<uint32_t>(kNeverRead) = ~0u;
    sort_elements(ptr(list), n, sizeof(SortedGroup), kCompare);
    for (const SortedGroup* item = ptr<const SortedGroup>(list) + n; item-- != ptr<const SortedGroup>(list);) {
        GraphicObject* const o = item->object.get();
        Material* const m = item->material.get();
        const ObjectView& view = view_of(o);
        Drawable* const d = ptr<Drawable>(view.mesh->drawable);
        const port::Temporary<ShaderKey> key;
        begin(o, d, &*key);
        add_material_to_key(m, &*key);
        if (const addr buffer = d->vertices->buffer; std::exchange(s->used_vertices, buffer) != buffer) device::use_vertices(buffer, stride_of(d->form));
        if (d->indices) if (const addr buffer = d->indices->buffer; std::exchange(s->used_indices, buffer) != buffer) device::use_indices(buffer);
        start_mask();
        mark_section(o, m);
        for (uint32_t part = 0, parts = times_drawn(m); part < parts; ++part) {
            constexpr float kSharp = -6;
            use_part(o, view, m, part, &*key, alpha(o, m, part));
            device::set_sampler(0, device::MipBias, std::bit_cast<uint32_t>(kSharp));
            d->draw(item->group.get());
            device::set_sampler(0, device::MipBias, 0);
        }
    }
    ref<uint32_t>(count) = 0;
    end_mask();
}
} // namespace
void draw_sorted_groups() {
    draw_sorted(kSorted, kSortedCount, [](const GraphicObject* o, const Material*, uint32_t) { return alpha_of(o); });
}
void draw_sorted_kinds() {
    draw_sorted(kSortedKinds, kSortedKindsCount, [](const GraphicObject* o, const Material* m, uint32_t part) {
        MaterialKind* const k = kind_of(m, part);
        return k && fades(k) ? faded(alpha_of(o), o) : alpha_of(o);
    });
}

void draw_shadow_of(GraphicObject* o) {
    constexpr uint32_t kDrawsShadow = 0x10000, kFlatShadow = 0x20000;
    const Mesh* const mesh = view_of(o).mesh.get();
    if (!mesh->drawable) return;
    Mesh* const shadow = ptr<Mesh>(mesh->next);
    if (!shadow) {
        if (o->look & kFlatShadow) draw_flat_shadow(o);
        return;
    }
    if (!(shadow->flags & Mesh::Shadow) || !(o->look & kDrawsShadow)) return;
    const port::Temporary<Vector> direction;
    shadow_direction(&*direction, o);
    if (!has_part(shadow, Mesh::Part9)) create_shadow_sides(shadow);
    draw_shadow_volume(o, &*direction, shadow);
}
} // namespace xmn::zge
