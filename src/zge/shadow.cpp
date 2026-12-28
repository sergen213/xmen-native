// Parts of the drawing of shadow volumes: what they need of a mesh, their vertex shader and the cut of an edge to the view.
#include "zge/shadow.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/shader_state.h"
#include "zge/shader_store.h"

namespace xmn::zge {
namespace {
using guest::ptr;
using guest::ref;
constexpr addr kWithBonesPiece = 0x8b1b88, kPlainPiece = 0x8b178c, kShadowEndPiece = 0x8ad1b0;
} // namespace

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
    const port::Temporary<Vector> from;                  // the w of the original is never set and not read
    const Vector& place = o->world.row[3];
    *from = {offset->x + place.x, offset->y + place.y, offset->z + place.z, 0};
    original::draw_shadow_volume_from(m, o, &*from);
}

void create_shadow_shader(uint32_t kind, uint32_t vertices) {
    constexpr uint32_t kBits = 0x1ff, kWithBones = 0x20;
    start_shader({kind, vertices});
    for (const addr piece : {original::piece::pre_0, (vertices & kBits) == kWithBones ? kWithBonesPiece : kPlainPiece, kShadowEndPiece}) append(ptr<ShaderPiece>(ref<addr>(piece)));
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
} // namespace xmn::zge
