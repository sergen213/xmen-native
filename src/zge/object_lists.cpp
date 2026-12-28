// Putting the objects that a picture shows into its lists, with their descendants. An object with bones, or of the sky, is taken whole; one of the
// plain kind is sorted by material later.
#include "zge/camera.h"
#include "zge/device.h"
#include "zge/entity.h"
#include "zge/level_grid.h"
#include "zge/library_math.h"
#include "zge/material.h"
#include "zge/node_looks.h"
#include "zge/original.h"
#include "zge/render_list.h"
#include "zge/scene_objects.h"
#include "zge/scene_view.h"
#include "zge/xbox_material.h"
#include <array>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
using enum RenderList::Number;
constexpr addr kMaskFlags = 0x49c537a;
constexpr uint8_t kNoObjects = 8;                        // of kMaskFlags, and of kPictureNeeds: no shadows
constexpr uint32_t kByDepth = 0x4000;                    // of draw_flags, set: the order does not depend on the distance
constexpr uint32_t kSolid = 0x0ff00000;                  // of look: the bits of "how solid", all set

Camera* camera_of_the_look() { return ref<Ptr<Camera>>(original::kDrawingCamera).get(); }
bool waits_for_last(const GraphicObject* o) { return ptr<const Camera>(ref<addr>(original::kDrawnCamera))->clears_depth[o->section]; }
void add(uint32_t list, GraphicObject* o, uint32_t a, uint32_t b, uint32_t order, addr draw) {
    ref<Ptr<RenderList>>(original::kRenderLists + list * 4)->add(o, a, b, order, DrawItem{draw}, ~0u, ~0u);
}
void add_shadow(GraphicObject* o, uint32_t order) { add(Shadows, o, 0, 0, order, 0x471300 /* draw_shadow_of */); }
bool is_see_through_now(const GraphicObject* o) {
    const uint8_t* const alpha = o->views[look_index()].alpha;
    return (o->look & kSolid) != kSolid || alpha[0] != 0xff || alpha[1] != 0xff || alpha[2] != 0xff;
}
} // namespace

uint32_t is_see_through(const GraphicObject* o) { return is_see_through_now(o); }

void use_matrix_of(GraphicObject* o, Matrix* world) {
    enum : uint32_t { FacesCamera = 0x80, Upright = 0x100 };   // of draw_flags; upright: turns around the y axis only
    if (!(o->draw_flags & FacesCamera)) {
        shader_state()->set_world(world);
        return;
    }
    const Matrix* const turn = matrix(camera_of_the_look(), o->draw_flags & Upright ? Camera::Heading : Camera::TurnBack);
    if (!world) {
        shader_state()->set_world(const_cast<Matrix*>(turn)); // which completes the camera's own matrix
        return;
    }
    // The object keeps its place and takes the camera's turn.
    const port::Temporary<Matrix> faced;
    for (int i = 0; i < 3; ++i) {
        const Vector& r = world->row[i];
        const Vector* const t = turn->row;
        faced->row[i] = {r.x * t[0].x + r.y * t[1].x + r.z * t[2].x, r.x * t[0].y + r.y * t[1].y + r.z * t[2].y, r.x * t[0].z + r.y * t[1].z + r.z * t[2].z, 0};
    }
    faced->row[3] = world->row[3];
    shader_state()->set_world(&*faced);
}

// The mesh asks for a drawable of its own again. The original then writes back the processor's cache (wbinvd), an order of the console's version that
// no program of Windows may give; so it cannot get here without a fault.
void renew_drawable(Mesh* m) {
    constexpr uint16_t kMakeAnew = 0x20, kFillAgain = 0x27;
    if (m->flags & kMakeAnew) {
        if (m->drawable) port::virtual_call<void>(ptr<Drawable>(m->drawable), 0, 1u);
        m->drawable = 0;
    }
    if (!(m->flags & kFillAgain)) return;
    m->flags &= uint16_t(~(kMakeAnew | kFillAgain));
    if (m->drawable) port::virtual_call<void>(ptr<Drawable>(m->drawable), 1, m);
    else m->drawable = guest::to_guest(create_drawable(m));
}

void list_jointed(GraphicObject* o, uint32_t distance) {
    constexpr uint32_t kShadowSetting = 0x8e02d1, kThrowsShadow = 0x10000, kKeepsOrder = 4; // the last: of flags, meaning not known
    const bool last = waits_for_last(o);
    const uint32_t index = look_index();
    if (ref<uint8_t>(kShadowSetting) && !(ref<uint8_t>(original::kPictureNeeds) & kNoObjects) && o->look & kThrowsShadow && o->views[index].mesh) {
        uint32_t order = o->draw_flags & kByDepth ? 0 : distance;
        add_shadow(o, order);
        uint32_t list = Jointed;
        if (is_see_through_now(o) || !(o->flags & kKeepsOrder)) {
            order = 0xffff - distance;
            list = SeeThrough;
        }
        add(last ? uint32_t(Last) : list, o, 0, 1, order, 0x471270 /* draw_iceman */);
        return;
    }
    const uint8_t* const alpha = o->views[index].alpha;
    if ((o->look & kSolid) == kSolid && alpha[0] == 0xff && alpha[1] == 0xff && alpha[2] == 0xff) {
        const uint32_t order = o->draw_flags & kByDepth ? 0 : uint16_t(distance);
        add(last ? Last : Jointed, o, 0, 1, order, 0x470aa0 /* draw_ice */);
    } else add(last ? Last : SeeThrough, o, 0, !(o->draw_flags & kByDepth), distance, 0x470aa0);
}

void list_plain(GraphicObject* o, uint32_t distance) {
    constexpr uint32_t kThrowsShadow = 0x10000, kLayerLater = 3, kLayerSeeThrough = 2;
    const Mesh* const mesh = o->views[look_index()].mesh.get();
    const uint32_t layer = o->draw_flags >> 15 & 7;      // the render layer
    uint32_t list, depth = distance;
    if (is_see_through_now(o)) {
        list = layer == kLayerLater ? MixedLater : SeeThrough;
        depth = 0xffff - distance;
    } else list = layer == kLayerLater ? MixedLater : Plain;
    if (layer == kLayerSeeThrough) list = SeeThrough;
    if (!(ref<uint8_t>(original::kPictureNeeds) & kNoObjects) && o->look & kThrowsShadow) {
        const Mesh* const next = ptr<const Mesh>(mesh->next);
        if (!next || next->flags & Mesh::Shadow) add_shadow(o, o->draw_flags & kByDepth ? 0 : 0xffff - uint16_t(depth));
    }
    constexpr addr kDraws = 0x85d22c;                    // sort_groups, -, draw_object
    const addr draw = ref<addr>(kDraws + (list == SeeThrough ? 8 : 0));
    add(uint16_t(list), o, 0, 0, o->draw_flags & kByDepth ? 0 : uint16_t(depth), draw);
}

// The sky is drawn behind everything: its depth is pushed almost to the far plane.
void draw_sky(Matrix* world, GraphicObject* o, Mesh* mesh, const MaterialSet* materials) {
    constexpr uint32_t kNoSky = 0x4aaf334;               // a switch that nothing sets
    if (ref<uint32_t>(kNoSky)) return;
    Drawable* const d = ptr<Drawable>(mesh->drawable);
    if (!d) return;
    const uint32_t vertices = ((d->form & 0x3f) | 0xc0) << 9; // ShaderKey::vertices
    use_matrix_of(o, world);
    device::use_vertices(d->vertices->buffer, stride_of(d->form));
    if (d->indices) device::use_indices(d->indices->buffer);
    for (uint32_t i = 0; int32_t(i) < int32_t(d->group_count); ++i) {
        DrawGroup* const g = d->groups.get() + i;
        Material* const m = material_of(materials, g);
        if (!g->indices || !(m->look & Material::InMask)) continue;
        const uint32_t passes = m->kinds ? m->kinds->count : 1;
        for (uint32_t pass = 0; pass < passes; ++pass) {
            const port::Temporary<Vector> limits;
            *limits = {16776215.0f, 16777215.0f, 16777215.0f, camera_of_the_look()->far};
            device::set_vertex_constants(0, &*limits, 1);
            if (!use_and_draw(m, pass, 0, vertices, 0xff, 0xff, 0xff, 0xff, 0)) continue;
            enum : uint32_t { NoCulling = 1, Clockwise = 2 };
            device::set_state(device::ZEnable, 0);
            device::set_state(device::ZWrite, 0);
            device::set_state(device::CullMode, o->flags & GraphicObject::Sky ? NoCulling : Clockwise);
            ShaderState& s = *shader_state();
            const Matrix& object = *s.matrix(ShaderState::World);
            const Matrix& view = *s.matrix(ShaderState::View);
            Matrix& projection = *s.matrix(ShaderState::Projection);
            const float kept = projection.row[2].z;
            projection.row[2].z = kept * 0.999f;
            Matrix to_screen;
            library::multiply(&to_screen, object, view);
            library::multiply(&to_screen, to_screen, projection);
            const Matrix sent = library::transposed(to_screen);
            s.set_constants(ShaderState::ToScreen, sent.row, 4);
            device::Viewport viewport = device::viewport();
            viewport.near = 0.997f;
            device::set_viewport(viewport);
            port::virtual_call<void>(d, 23, g);          // draw
            viewport.near = 0;
            device::set_viewport(viewport);
            projection.row[2].z = kept;                  // what the shader has stays squeezed
        }
    }
}

void list_object(GraphicObject* o) {
    constexpr uint32_t kOfTheSky = 0x40000000;           // of flags, besides Sky
    const ObjectView& view = o->views[look_index()];
    Mesh* const mesh = view.mesh.get();
    const MaterialSet* const materials = view.materials.get();
    renew_drawable(mesh);
    const uint32_t distance = uint32_t(node_sort_depth(guest::to_guest(o), view.place.z, ref<float>(original::kDrawnFar)));
    const bool skipped = ref<uint8_t>(kMaskFlags) & kNoObjects;
    if (mesh->bones) {
        if (!skipped) list_jointed(o, distance);
    } else if (o->flags & (GraphicObject::Sky | kOfTheSky)) draw_sky(&o->world, o, mesh, materials);
    else if (!skipped) list_plain(o, distance);
}

void put_into_lists(GraphicObject* root, int32_t level, uint32_t outside) {
    constexpr uint32_t kKeepsLevel = 0x20;               // of flags
    constexpr uint32_t kFrame = 0x07ffffff, kListed = 0x08000000, kLevelShift = 28; // of ObjectView::drawn
    const Camera* const camera = camera_of_the_look();
    const bool only_placed = root->flags & GraphicObject::OnlyInView, keeps_level = root->flags & kKeepsLevel;
    std::array<GraphicObject*, 32> waiting;              // the original has room for 19
    uint32_t count = 0;
    waiting[count++] = root;
    while (count) {
        GraphicObject* const o = waiting[--count];
        if (const GraphicLinks* const l = o->links.get(); l && l->sibling) waiting[count++] = l->sibling.get();
        if (const GraphicLinks* const l = o->links.get(); l && l->child) waiting[count++] = l->child.get();
        const uint32_t index = look_index();
        ObjectView& view = o->views[index];
        if (o != root) {
            view.drawn ^= (ref<Ptr<LevelGrid>>(original::kLevelGrid)->frame ^ view.drawn) & kFrame;
            if (!only_placed) outside = sphere_in_view(camera, &o->middle);
            else {
                const Vector* const v = camera->matrices[Camera::View].row;
                const Vector& at = o->world.row[3];
                for (int k = 0; k < 4; ++k) (&view.place.x)[k] = (at.x * (&v[0].x)[k] + at.y * (&v[1].x)[k]) + (at.z * (&v[2].x)[k] + (&v[3].x)[k]);
            }
            if (!keeps_level) level = detail_for_distance(&view.place, o->detail.get(), view.alpha, o->middle.w, nullptr);
            if (level < 0) continue;
            if (uint8_t(level) != view.drawn >> kLevelShift) set_node_detail(guest::to_guest(o), uint8_t(level));
        }
        if (!o->views[look_index()].mesh || outside & 1) continue;
        if (o->flags & GraphicObject::Shown) list_object(o);
        view.drawn |= kListed;
    }
}
} // namespace xmn::zge
