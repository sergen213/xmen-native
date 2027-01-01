// Shadow volumes. The mesh of an object is kept once more as a strip of its triangles' edges, which the vertex shader pulls away from the
// light. Both sides of what comes out are drawn into the stencil only, one counting up and one down: where the count is not zero, it is shadow.
#include "zge/shadow.h"
#include "zge/bloom.h"
#include "zge/camera.h"
#include "zge/containers.h"
#include "zge/device.h"
#include "zge/drawable.h"
#include "zge/entity.h"
#include "zge/graphic_object.h"
#include "zge/math.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/render_list.h"
#include "zge/shader_state.h"
#include "zge/shader_store.h"
#include "zge/shader_exe.h"
#include "zge/xbox_material.h"
#include <array>
#include <cmath>
#include <cstring>

namespace xmn::zge {
namespace {
using guest::ptr;
using guest::ref;
// The lower bits of ShaderKey::vertices: a mesh that bones move, and one that moves as one piece.
constexpr uint32_t kSkinnedShadow = 0x1f, kRigidShadow = 0x20;
constexpr addr kShadowColour = 0x4a91294;                // red, green, blue, alpha
enum : uint32_t { Keep = 1, IncreaseUpTo = 4, DecreaseDownTo = 5, Clockwise = 2, CounterClockwise = 3 };

// The edges of the mesh's triangles, made at the first shadow. 0 without memory.
Drawable* shadow_volume_of(Mesh* m) {
    if (!m->shadow_volume) {
        auto* d = static_cast<Drawable*>(engine_heap().allocate(16, sizeof(Drawable)));
        if (d) d = d->create_shadow(m);
        m->shadow_volume = guest::to_guest(d);
    }
    return ptr<Drawable>(m->shadow_volume);
}

// Nothing is painted: the volume is only counted in the stencil.
void set_counting_states() {
    device::set_state(device::ZWrite, 0);
    device::set_state(device::ZEnable, 1);
    device::set_state(device::StencilEnable, 1);
    device::set_state(device::ColourWrite, 0);
    device::set_state(device::SourceBlend, device::SourceAlpha);
    device::set_state(device::TargetBlend, device::InverseSourceAlpha);
    device::set_state(device::AlphaBlend, 1);
    device::set_state(device::AlphaTest, 1);
    device::set_state(device::StencilZFail, Keep);
    device::set_state(device::StencilFail, Keep);
    device::set_state(device::StencilFunction, device::NotEqual);
    device::set_state(device::StencilMask, 0xff);
    device::set_state(device::StencilWriteMask, 0xff);
    device::set_state(device::StencilReference, 0xff);
    for (uint32_t n = 0; n < 4; ++n)
        if (device::texture(n) || ref<uint8_t>(original::kAlwaysSet)) device::set_texture(n, 0);
}

// Constant 0: where the light stands, seen from the object. Constant 1: numbers with which the shader pulls the volume away from it.
void set_light(const GraphicObject* o, const Vector& from) {
    const Matrix into_object = *world_to_object(o);
    ShaderState* const state = shader_state();
    state->set_constant(0, transform(into_object, {from.x, from.y, from.z, 1}));
    state->set_constant(1, {0.01f, 30, 0, -0.01f});
    const port::Temporary<Matrix> world;
    *world = o->world;
    state->set_world(&*world);                           // which gives it the fourth column of a movement
    state->set_diffuse(ptr<const uint8_t>(kShadowColour));
}

// The matrix that takes the edges of a part along with its bone. It is follow() of the skinned meshes in float throughout, with other
// sums; with sets of bones the original adds in yet another order and leaves the fourth column upside down, which no shader reads.
void follow_bone(Matrix* to, const PartPose* poses, const Pivot* p, bool of_a_set) {
    *to = poses[p->bone - 1].matrix;
    const float x = p->place[0], y = p->place[1], z = p->place[2];
    const Vector a = to->row[0], b = to->row[1], c = to->row[2];
    const float by_x = (x * a.x + z * c.x) + y * b.x;
    const float by_y = of_a_set ? (z * c.y + y * b.y) + x * a.y : (z * c.y + x * a.y) + y * b.y;
    const float by_z = of_a_set ? (z * c.z + y * b.z) + x * a.z : (z * c.z + x * a.z) + y * b.z;
    Vector& place = to->row[3];
    place.x -= by_x;
    place.y -= by_y;
    place.z -= by_z;
    to->row[0].w = to->row[1].w = to->row[2].w = of_a_set ? 1.0f : 0.0f;
    place.w = of_a_set ? 0.0f : 1.0f;
}

// All bones into the drawable: for a mesh that does not divide them into sets.
void pose_all_bones(Drawable* shadow, const Mesh* m, const GraphicObject* o) {
    auto* const pivots = ptr<PointerArray>(part_of(m, Mesh::Pivots));
    for (auto* p = static_cast<const Pivot*>(first_of(pivots)); p; p = static_cast<const Pivot*>(next_of(pivots)))
        follow_bone(&shadow->bones[p->bone - 1], o->bones.get(), p, false);
}

// The bones of one group, as its set names them.
void pose_bone_set(DrawGroup* g, const Mesh* m, const GraphicObject* o) {
    struct BoneSet { uint16_t unknown_00, count; uint8_t bone[36]; };
    const auto* const pivots = ptr<const PointerArray>(part_of(m, Mesh::Pivots));
    const BoneSet& s = ref<BoneSet>(part_of(m, Mesh::Bones) + uint32_t(sizeof(MeshData)) + g->bone_set * uint32_t(sizeof(BoneSet)));
    for (uint32_t k = 0; k < s.count; ++k) {
        uint8_t bone = s.bone[k];
        if (bone > 0x60) bone += 0x3c;                   // as the original counts the high numbers
        const auto* const p = bone ? static_cast<const Pivot*>(at(pivots, bone - 1)) : nullptr;
        if (p && p->bone == bone) follow_bone(&g->bones[k], o->bones.get(), p, true);
    }
}

void use_shadow_shader(uint32_t vertices) {
    if (shader_state()->use_shader(0, vertices, 1)) return;
    create_shadow_shader(0, vertices);
    shader_state()->use_shader(0, vertices, 1);
}

// A mesh without bones: its groups are drawn as they are, first counting up and then down.
void draw_rigid_volume(Drawable* shadow) {
    enum : uint32_t { DrawSlot = 23 };                   // Drawable::draw in its table
    device::use_vertices(shadow->vertices->buffer, stride_of(shadow->form));
    if (shadow->indices) device::use_indices(shadow->indices->buffer);
    for (uint32_t pass = 0; pass < 2; ++pass) {
        device::set_state(device::CullMode, pass ? Clockwise : CounterClockwise);
        device::set_state(device::StencilPass, Keep);
        device::set_state(device::StencilZFail, pass ? DecreaseDownTo : IncreaseUpTo);
        for (uint32_t i = 0; i < shadow->group_count; ++i) {
            DrawGroup& g = shadow->groups.get()[i];
            if (g.indices) port::virtual_call<void>(shadow, DrawSlot, &g);
        }
    }
    device::set_state(device::ColourWrite, 15);
    device::forget_states();
}

// ---- the shadows of a whole picture -------------------------------------------------------------------------------------------------------
struct Corner { float x, y, z, w; uint32_t colour; float u, v; };
using Quad = std::array<Corner, 4>;

// Over the whole screen, with the corners in picture points.
void draw_quad(const Corner* corners) {
    ref<Ptr<MaterialKind>>(ref<addr>(original::kinds::Alpha))->draw(nullptr, 0, 0);
    device::draw(device::Strip, 2, corners, sizeof(Corner));
}

Quad screen_quad(uint32_t colour, float u, float v) { // u, v: of the far corner; the texture's part that lies on the screen
    const float w = float(ref<int32_t>(original::kBackWidth)), h = float(ref<int32_t>(original::kBackHeight));
    return {{{0, h, 0.1f, 1, colour, 0, v}, {0, 0, 0.1f, 1, colour, 0, 0}, {w, h, 0.1f, 1, colour, u, v}, {w, 0, 0.1f, 1, colour, u, 0}}};
}

void set_stencil_test(uint32_t reference, uint32_t function, uint32_t pass, uint32_t fail) {
    device::set_state(device::StencilEnable, 1);
    device::set_state(device::StencilMask, 0xff);
    device::set_state(device::StencilReference, reference);
    device::set_state(device::StencilFunction, function);
    device::set_state(device::StencilPass, pass);
    device::set_state(device::StencilFail, fail);
    device::set_state(device::StencilZFail, fail);
}

// What both ways onto the screen need: no depth, blending, both sides of a triangle.
void set_overlay_states() {
    device::set_state(device::ZEnable, 0);
    device::set_state(device::ZWrite, 0);
    device::set_state(device::AlphaBlend, 1);
    device::set_state(device::AlphaFunction, device::Always);
    device::set_state(device::CullMode, 1 /* none */);
}

// Paints where the volumes have left a count in the stencil, and empties it. Without anti-aliasing this goes into the scene picture, as
// a mask; with it straight over the screen, darkening it.
void paint_counted(bool over_screen) {
    constexpr uint32_t kStencilZero = 2;
    if (over_screen) ref<uint32_t>(original::kShadowPaint) = 0xa0000000;
    set_overlay_states();
    if (device::texture(0) || ref<uint8_t>(original::kAlwaysSet)) device::set_texture(0, 0);
    const port::Temporary<Quad> quad;
    *quad = screen_quad(ref<uint32_t>(original::kShadowPaint), 0, 0);
    // The original sets no u and v (nothing writes [esp+0xa8] to [esp+0xac] and the like before 0x4ad6c4); no texture is set, so
    // nothing reads them.
    for (Corner& corner : *quad) corner.u = corner.v = port::undefined_number();
    device::set_state(device::SourceBlend, device::One);
    device::set_state(device::TargetBlend, device::Zero);
    if (over_screen) {
        device::set_state(device::SourceBlend, device::SourceAlpha);
        device::set_state(device::TargetBlend, device::InverseSourceAlpha);
    }
    // A count of 255, one down from nothing, is no shadow.
    set_stencil_test(0xff, device::Equal, kStencilZero, Keep);
    device::set_state(device::ColourWrite, 0);
    draw_quad(quad->data());
    set_stencil_test(0, device::NotEqual, kStencilZero, kStencilZero);
    device::set_state(device::ColourWrite, 15);
    draw_quad(quad->data());
}

// The blurred mask, taken away from what is on the screen.
void subtract_mask(const Camera* c) {
    constexpr uint32_t kModulate = 4, kTexture = 2, kDiffuse = 0, kReverseSubtract = 3;
    const addr mask = c->composed_picture->picture;
    if (device::texture(0) != mask || ref<uint8_t>(original::kAlwaysSet)) device::set_texture(0, mask);
    const port::Temporary<Quad> quad;
    *quad = screen_quad(0xf0606060, 0.5f, 0.5f);         // the blur has made it half as large
    device::set_state(device::AlphaBlend, 1);
    device::set_state(device::AlphaTest, 1);
    device::set_state(device::AlphaReference, 1);
    device::set_state(device::AlphaFunction, device::GreaterOrEqual);
    device::set_state(device::BlendOperation, kReverseSubtract);
    device::set_state(device::SourceBlend, device::SourceAlpha);
    device::set_state(device::TargetBlend, device::InverseSourceAlpha);
    device::set_state(device::StencilEnable, 0);
    device::set_stage(0, device::ColourOperation, kModulate);
    device::set_stage(0, device::ColourArgument1, kTexture);
    device::set_stage(0, device::ColourArgument2, kDiffuse);
    device::set_stage(0, device::AlphaOperation, kModulate);
    device::set_stage(0, device::AlphaArgument1, kTexture);
    device::set_stage(0, device::AlphaArgument2, kDiffuse);
    draw_quad(quad->data());
}
} // namespace

void draw_shadows(Camera* c) {
    constexpr uint8_t kDrawn = 0x40;                     // of kPictureNeeds
    constexpr uint32_t kBlurPoints = 4;
    RenderList* const volumes = ref<Ptr<RenderList>>(original::kRenderLists + RenderList::Shadows * 4).get();
    if (!volumes->count) return;
    create_screen_pictures(c);
    const addr screen = device::target(), depth = device::depth_target();
    const addr mask = device::surface_of(c->scene_picture->picture);
    // With anti-aliasing the screen's stencil does not fit a picture: then everything goes straight to the screen.
    const bool anti_aliased = ref<uint32_t>(original::kAntiAliasing);
    if (!anti_aliased && c->shadow_depth) device::set_target(mask);
    shader_state()->send_viewport();
    device::clear(anti_aliased ? device::Stencil : ref<uint8_t>(original::kEarlyRadeon) ? device::Colour : device::Colour | device::Stencil, 0);
    ref<uint8_t>(original::kPictureNeeds) |= kDrawn;
    volumes->draw();
    paint_counted(anti_aliased);
    device::set_target(screen);
    device::set_depth_target(depth);
    device::release(screen);
    device::release(depth);
    device::release(mask);
    shader_state()->send_viewport();
    // (The original can also write both pictures into files, behind a switch that nothing sets.)
    blur(c->composed_picture->picture, false, c->scene_picture->picture, kBlurPoints, ptr<const BlurPoint>(original::kShadowBlurPoints), 2, 2, nullptr, nullptr, 1);
    if (!(ref<uint8_t>(original::kPictureNeeds) & kDrawn)) return;
    set_overlay_states();
    if (!anti_aliased) subtract_mask(c);
    device::set_state(device::ZEnable, 1);
    device::set_state(device::ZWrite, 1);
    device::set_state(device::StencilEnable, 0);
    device::forget_states();
}

void create_shadow_sides(Mesh* m) {
    if (m->kind) return;
    constexpr uint8_t kShadowEdges = 8;                  // Buffer::type
    const uint32_t bytes = m->faces * 3 * 8 + 4 + 0x20;
    auto* const b = static_cast<Buffer*>(engine_heap().allocate(16, bytes));
    b->name = bytes;
    b->form.form = 0;
    b->users = 1;
    b->type = kShadowEdges;
    m->parts_0a[Mesh::Buffer12] = guest::to_guest(b);
    ref<uint32_t>(guest::to_guest(b) + 0x20) = 0;
}

void draw_shadow_volume(GraphicObject* o, const Vector* offset, Mesh* m) {
    const Vector& place = o->world.row[3];
    const Vector from{offset->x + place.x, offset->y + place.y, offset->z + place.z, 0};
    draw_shadow_volume_from(m, o, &from);
}

void draw_shadow_volume_from(Mesh* m, GraphicObject* o, const Vector* from) {
    Drawable* const shadow = shadow_volume_of(m);
    use_material(0, ptr<Material>(ref<addr>(original::kNoTexture)), 0, 0, 0xff);
    // The original goes on to cut the line through the object to what the camera sees and to project it, and uses none of that. What
    // remains is that the camera's place counts as up to date.
    matrix(ptr<Camera>(ref<addr>(original::kDrawingCamera)), Camera::InWorld);
    set_counting_states();
    set_light(o, *from);

    const bool has_sets = part_of(m, Mesh::Bones);
    if (m->bones && !has_sets) pose_all_bones(shadow, m, o);
    shadow->own_bones = !has_sets;
    use_shadow_shader((shadow->form & 0x3f) << 9 | (m->bones ? kSkinnedShadow : kRigidShadow));
    for (uint32_t i = 0; i < shadow->group_count; ++i) {
        DrawGroup& g = shadow->groups.get()[i];
        if (g.indices && has_sets) pose_bone_set(&g, m, o);
    }
    // The original can also move the vertices of a skinned shadow itself (0x4564b0); no shader key leads there.
    if (m->bones) shadow->draw_shadow();
    else draw_rigid_volume(shadow);
}

void create_shadow_shader(uint32_t kind, uint32_t vertices) {
    constexpr uint32_t kBits = 0x1ff;
    start_shader({kind, vertices});
    // The whole shader of this mode is ours (shadow_shader_code); the original writes a text that the renderer then puts aside.
    if (!own_shaders())
        for (const uint32_t piece : {exe::piece(Step::Declarations).object, (vertices & kBits) == kRigidShadow ? exe::kRigidShadow : exe::kSkinnedShadow, exe::piece(Step::Finish).object})
            append_piece(ptr<ShaderPiece>(piece));
    ref<uint32_t>(original::kShaderMode) = 2;
    store_shader(shader_state(), 0x40, 0x18);
    ref<uint32_t>(original::kShaderMode) = 0;
}

int clip_to_volume(Vector* a, Vector* b, const ViewVolume* v) {
    for (uint32_t i = 0; i < v->plane_count; ++i) {
        const Vector& n = v->planes[i];
        const float of_b = (b->y * n.y + n.z * b->z) + b->x * n.x, of_a = (n.z * a->z + a->y * n.y) + a->x * n.x;
        const bool b_inside = of_b >= n.w, a_inside = of_a >= n.w;
        if (b_inside != a_inside) {
            if (b_inside) {
                const float t = (n.w - of_b) / (of_a - of_b);
                for (float Vector::*c : {&Vector::x, &Vector::y, &Vector::z}) a->*c = (a->*c - b->*c) * t + b->*c;
            } else {
                const float t = (n.w - of_a) / (of_b - of_a);
                for (float Vector::*c : {&Vector::x, &Vector::y, &Vector::z}) b->*c = (b->*c - a->*c) * t + a->*c;
            }
        }
        if (!b_inside && !a_inside) return 0;
    }
    return 1;
}

// ---- the shadow of an object without a shadow of its own shape ----------------------------------------------------------------------------------
namespace {
// An upright cone without its tip, 16 sides, along z and around the origin, wide at the near end. Its points are those of D3DXCreateCylinder bit by
// bit: an end of a shadow can lie in the ground, and then the last digit decides about a strip of the picture. Lids and side have rings of their
// own, as there, though two of them lie at the same places.
struct Cone { addr vertices, indices; };
Cone* g_cone;                                            // in guest memory, which a comparison puts back
constexpr uint32_t kConeForm = 0x8c00, kSides = 16, kRings = 4, kConeVertices = 2 + kRings * kSides, kConeTriangles = 4 * kSides;
struct ConeVertex { float x, y, z, normal[3]; uint32_t colour; float u, v; }; // kConeForm; only the place matters
Cone make_cone(float length) {
    struct Triangle { uint16_t corner[3]; };
    constexpr float kNear = 1.5f, kFar = 0.3f, kPi = 3.14159265f;
    constexpr uint32_t kIndex16 = 101, kManaged = 1;
    static volatile const float kSideNear = kNear;       // the side ends a little inside of its lid: 1.5 + (0.3 - 1.5) in floats
    const float radius[kRings] = {kNear, kNear, kSideNear + (kFar - kSideNear), kFar}; // near lid, side at the near and at the far end, far lid
    const float half = length / 2;
    ConeVertex vertices[kConeVertices]{};
    constexpr uint16_t kNearMiddle = 0, kFarMiddle = kConeVertices - 1; // the middles of the lids; between them the rings
    vertices[kNearMiddle].z = -half;
    vertices[kFarMiddle].z = half;
    const auto point = [](uint32_t ring, uint32_t side) { return uint16_t(1 + ring * kSides + side % kSides); };
    for (uint32_t i = 0; i < kSides; ++i) {
        const float angle = float(i) * (2 * kPi / kSides), sine = float(std::sin(double(angle))), cosine = float(std::cos(double(angle)));
        for (uint32_t ring = 0; ring < kRings; ++ring) {
            ConeVertex& v = vertices[point(ring, i)];
            v.x = sine * radius[ring];
            v.y = cosine * radius[ring];
            v.z = ring < 2 ? -half : half;
        }
    }
    Triangle triangles[kConeTriangles];
    for (uint32_t i = 0; i < kSides; ++i) {
        Triangle* const t = triangles + 4 * i;
        t[0] = {{kNearMiddle, point(0, i), point(0, i + 1)}};
        t[1] = {{point(3, i), kFarMiddle, point(3, i + 1)}};
        t[2] = {{point(1, i), point(2, i), point(1, i + 1)}};
        t[3] = {{point(1, i + 1), point(2, i), point(2, i + 1)}};
    }
    const port::Temporary<Cone> made;
    *made = {};
    if (device::create_vertices(sizeof vertices, 0, 0, kManaged, &made->vertices) < 0) return {};
    if (device::create_indices(sizeof triangles, 0, kIndex16, kManaged, &made->indices) < 0) return {};
    std::memcpy(device::lock(made->vertices), vertices, sizeof vertices);
    device::unlock(made->vertices);
    std::memcpy(device::lock(made->indices), triangles, sizeof triangles);
    device::unlock(made->indices);
    return *made;
}
} // namespace

void prepare_flat_shadow() { if (!g_cone) g_cone = guest::ptr<Cone>(guest::alloc(sizeof(Cone))); }
void draw_flat_shadow(GraphicObject* o) {
    using namespace device;
    static const float kHalf = 0.5f, kAbove = 10;
    constexpr uint32_t kAllColours = 15, kAddition = 1, kNoCull = 1, kSelectFirst = 2, kDisable = 1, kDiffuse = 0, kAll = 0xff;
    const float z = (o->box.low.z - o->box.high.z) * kHalf, x = (o->box.low.x - o->box.high.x) * kHalf, y = (o->box.low.y - o->box.high.y) * kHalf;
    Cone& cone = *g_cone;                                // as long as the first object asks for; it stays
    if (!cone.indices) cone = make_cone(float(square_root(x87(z * z + x * x)) * kAbove * 2));
    if (!cone.indices) return;

    set_state(ColourWrite, kAllColours);
    set_state(ZEnable, 0);
    set_state(ZWrite, 0);
    set_state(AlphaBlend, 1);
    set_state(BlendOperation, kAddition);
    set_state(SourceBlend, SourceAlpha);
    set_state(TargetBlend, InverseSourceAlpha);
    set_state(CullMode, kNoCull);
    set_state(StencilEnable, 0);
    for (uint32_t n = 0; n < 4; ++n) bind_texture(nullptr, n, nullptr);
    set_stage(0, ColourOperation, kSelectFirst);
    set_stage(0, ColourArgument1, kDiffuse);
    set_stage(0, AlphaOperation, kSelectFirst);
    set_stage(0, AlphaArgument1, kDiffuse);
    set_stage(1, ColourOperation, kDisable);
    set_state(AlphaTest, 0);
    set_state(AlphaFunction, Always);
    // Only counted, like the volumes.
    set_state(SourceBlend, Zero);
    set_state(TargetBlend, One);
    set_state(AlphaBlend, 0);
    set_state(ZWrite, 0);
    set_state(ZEnable, 1);
    set_state(ZFunction, device::Less);
    set_state(StencilEnable, 1);
    set_state(ColourWrite, 0);
    set_state(StencilZFail, Keep);
    set_state(StencilFail, Keep);
    set_state(StencilFunction, NotEqual);
    set_state(StencilMask, kAll);
    set_state(StencilWriteMask, kAll);
    set_state(StencilReference, kAll);
    for (uint32_t n = 0; n < 4; ++n)
        if (texture(n) || ref<uint8_t>(original::kAlwaysSet)) set_texture(n, 0);

    const port::Temporary<Matrix> place;
    const Vector& at = o->world.row[3];
    *place = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {at.x + 0.0f, at.y + y + kAbove, at.z + 0.0f, 1}}};
    turn_axes_x(&*place, &*place, 0x4000);               // upright
    shader_state()->set_world(&*place);
    ref<Ptr<MaterialKind>>(ref<addr>(original::kStandardKinds))->draw(nullptr, 0, kConeForm);

    use_vertices(cone.vertices, sizeof(ConeVertex));
    use_indices(cone.indices);
    for (const bool inside : {true, false}) {
        set_state(CullMode, inside ? CounterClockwise : Clockwise);
        set_state(StencilPass, Keep);
        set_state(StencilZFail, inside ? IncreaseUpTo : DecreaseDownTo);
        draw_indexed(Triangles, 0, kConeVertices, 0, kConeTriangles);
    }
    set_state(ColourWrite, kAllColours);
    forget_states();
    forget_material();
}
} // namespace xmn::zge
