// The effect "LensFlare": stars and rings along the line from a light through the middle of the picture, dimmer the more of the light is
// hidden. The PC build has no way to ask how much that is: what is hidden follows the address of a count (see probe_flare()).
#include "zge/screen_filters.h"
#include "zge/camera.h"
#include "zge/material.h"
#include "zge/math.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/shapes.h"
#include <array>
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr addr kTestMaterial = 0x49c5364;                // of the quad that was to test how much of the light is seen
constexpr float kByDistance = 0.0078125f;                // of a size, per point of distance
constexpr float kOfAngle = 9.58738019107841e-05f;        // of 65536 parts of a turn, in radians
constexpr uint32_t kNoTest = ~0u;

struct FlareShape {                                      // one quad and its corners, as draw_quads() reads them
    QuadShape quad;
    ShapeCorner corners[4];
};
void set(ShapeCorner& c, float x, float y, float z, float u, float v) {
    c.x = x;
    c.y = y;
    c.z = z;
    c.u = u;
    c.v = v;
}
void paint(ShapeCorner& c, uint32_t colour) { std::memcpy(&c.red, &colour, 4); }
void join(FlareShape& s, addr material, const ShapeCorner* first, const ShapeCorner* second, const ShapeCorner* third, const ShapeCorner* fourth) {
    s.quad.material = {material};
    s.quad.corners[0] = ptr_to(const_cast<ShapeCorner*>(first));
    s.quad.corners[1] = ptr_to(const_cast<ShapeCorner*>(second));
    s.quad.corners[2] = ptr_to(const_cast<ShapeCorner*>(third));
    s.quad.corners[3] = ptr_to(const_cast<ShapeCorner*>(fourth));
}
Ptr<LensFlare>& data_of(RunningEffect* e) { return *reinterpret_cast<Ptr<LensFlare>*>(&e->camera); } // where a bloom has its camera
} // namespace

// The quad of the test, around the light. Its colours are whatever the memory holds: the material is not seen.
void draw_flare_test(const Vector* place, Vector2* size, addr material, const Matrix* world) {
    size->x = size->x * place->z * kByDistance;
    size->y = size->y * place->z * kByDistance;
    const float x0 = (0 - size->x) + place->x, x1 = place->x + size->x, y0 = (0 - size->y) + place->y, y1 = size->y + place->y, z = place->z;
    const port::Temporary<FlareShape> s;
    set(s->corners[0], x0, y1, z, 0, 0);
    set(s->corners[1], x1, y1, z, 0, 0);
    set(s->corners[2], x1, y0, z, 0, 0);
    set(s->corners[3], x0, y0, z, 0, 0);
    join(*s, material, &s->corners[0], &s->corners[1], &s->corners[2], &s->corners[3]);
    draw_quads(world, 8, &s->quad, 1);
}

// 1 the first time. Afterwards the number of points seen is the address of the count of pictures, which grows with each: the question to the
// device is gone from the PC build. So the flare soon counts as fully seen.
uint32_t probe_flare(LensFlare* f, uint32_t, uint32_t* drawn, const Vector* place, const Matrix* world) {
    uint32_t first = 1;
    if (f->test_material != kNoTest) {
        const uint32_t seen = guest::to_guest(drawn);
        first = 0;
        if (seen > f->most_seen) f->most_seen = seen;
        f->seen = seen;
        f->hidden_target = uint8_t(0xff - uint8_t(whole_towards_zero(x87(f->seen) / x87(f->most_seen) * 255.0f)));
    }
    const port::Temporary<Vector2> size;
    size->x = float(x87(f->settings.width) * 0.015625f);
    size->y = float(x87(f->settings.height) * 0.015625f);
    const addr material = ref<addr>(kTestMaterial);
    draw_flare_test(place, &*size, material, world);
    f->test_material = ref<addr>(kTestMaterial);
    ++*drawn;
    return first;
}

void draw_flare_star(const Vector* place, Vector2* size, addr material, uint32_t colour, const Matrix* world, int32_t angle) {
    const float turn = float(x87(int16_t(angle)) * kOfAngle);
    const float s = float(float_sine(turn)), c = float(float_cosine(turn));
    size->x = size->x * place->z * kByDistance;
    size->y = size->y * place->z * kByDistance;
    const float x = size->x, y = size->y, left = 0 - x, up = 0 - y, z = place->z;
    const port::Temporary<FlareShape> q;
    set(q->corners[0], (left * c - up * s) + place->x, (up * c + left * s) + place->y, z, 0, 0);
    set(q->corners[1], (x * c - up * s) + place->x, (up * c + x * s) + place->y, z, 1, 0);
    set(q->corners[2], (x * c - y * s) + place->x, (y * c + x * s) + place->y, z, 1, 1);
    set(q->corners[3], (left * c - y * s) + place->x, (y * c + left * s) + place->y, z, 0, 1);
    for (ShapeCorner& corner : q->corners) paint(corner, colour);
    join(*q, material, &q->corners[3], &q->corners[2], &q->corners[1], &q->corners[0]);
    draw_quads(world, 0, &q->quad, 1);
}

// Four quads around the middle, each with the whole texture, mirrored: a quarter of a ring is enough.
void draw_flare_ring(const Vector* place, Vector2* size, const Matrix* world, addr material, uint32_t colour, int32_t angle) {
    const float turn = float(x87(int16_t(angle)) * kOfAngle);
    const float s = float(float_sine(turn)), c = float(float_cosine(turn));
    size->x = size->x * place->z * kByDistance;
    size->y = size->y * place->z * kByDistance;
    const float x = size->x, y = size->y, left = 0 - x, up = 0 - y, z = place->z, mx = place->x, my = place->y;
    struct Ring {                                         // nine points, row by row, and the quad that is drawn
        ShapeCorner corners[9];
        QuadShape quad;
    };
    const port::Temporary<Ring> r;
    set(r->corners[0], (left * c - up * s) + mx, (up * c + left * s) + my, z, 0, 0);
    set(r->corners[1], mx - up * s, up * c + my, z, 1, 0);
    set(r->corners[2], (x * c - up * s) + mx, (up * c + x * s) + my, z, 0, 0);
    set(r->corners[3], mx + left * c, left * s + my, z, 0, 1);
    set(r->corners[4], mx, my, z, 1, 1);
    set(r->corners[5], mx + x * c, x * s + my, z, 0, 1);
    set(r->corners[6], (left * c - y * s) + mx, (y * c + left * s) + my, z, 0, 0);
    set(r->corners[7], mx - y * s, y * c + my, z, 1, 0);
    set(r->corners[8], (x * c - y * s) + mx, (y * c + x * s) + my, z, 0, 0);
    for (ShapeCorner& corner : r->corners) paint(corner, colour);
    r->quad.material = {material};
    for (const uint32_t first : {0u, 1u, 4u, 3u}) {
        ShapeCorner* const p = r->corners + first;
        r->quad.corners[0] = ptr_to(p + 3);
        r->quad.corners[1] = ptr_to(p + 4);
        r->quad.corners[2] = ptr_to(p + 1);
        r->quad.corners[3] = ptr_to(p);
        draw_quads(world, 0, &r->quad, 1);
    }
}

int create_lens_flare(RunningEffect* e, const LensFlareSettings* s) {
    auto* const f = static_cast<LensFlare*>(engine_heap().allocate(16, sizeof(LensFlare)));
    data_of(e) = ptr_to(f);
    f->test_material = kNoTest;
    f->most_seen = 0;
    f->settings = *s; // the rest of the block is as the heap left it, and the flare reads it
    return 1;
}
void change_lens_flare(RunningEffect* e, const LensFlareSettings* s) { data_of(e)->settings = *s; }
void remove_lens_flare(RunningEffect* e) { engine_heap().release(data_of(e).get()); }

void draw_lens_flare(RunningEffect* e) {
    Camera* const c = ptr<Camera>(ref<addr>(original::kDrawingCamera));
    LensFlare* const f = data_of(e).get();
    const port::Temporary<std::array<Matrix, 2>> matrices;
    Matrix& view = (*matrices)[0];
    Matrix& world = (*matrices)[1];
    view = *matrix(c, Camera::View);
    world = *matrix(c, Camera::InWorld);
    const LensFlareSettings& s = f->settings;
    const port::Temporary<Vector> at;
    *at = transform(view, {s.place[0], s.place[1], s.place[2], 1});

    if (s.occlusion_rate != kNoTest) {
        const bool first = probe_flare(f, f->was_seen & 1, &e->unknown_10[0], &*at, &world); // from the camera back into the world
        if (first) f->was_seen |= 1;
        else f->was_seen &= 0xfe;
        const x87 from = x87(f->hidden), to = x87(f->hidden_target);
        f->hidden = uint8_t(whole_towards_zero((to - from) * x87(first ? 0.5 : 0.35) + from));
        if (first && f->hidden == 0xff) return;
    }
    const float depth = at->z - 0.5f;
    if (0 > depth) return;
    float facing = 1.0f;
    if (s.uses_direction & 1) {
        const Vector& back = view.row[2];
        facing = 0 - ((s.direction[1] * back.y + s.direction[2] * back.z) + back.x * s.direction[0]);
        if (0 > facing) facing = 0;
    }
    const float px = at->x, py = at->y;
    const x87 length = square_root((x87(py) * py + x87(px) * px) + x87(depth) * depth);
    const float stored = float(length);
    float nz;                                             // of the direction to the light: how far in the middle it is
    if (0 < length) nz = 1.0f / stored * depth;
    else {                                                // without a length the direction (1, 1, 1)
        const port::Temporary<std::array<Vector, 2>> n;
        (*n)[1] = {1, 1, 1, 1};
        normalize(&(*n)[0], &(*n)[1]);
        nz = (*n)[0].z;
    }
    const x87 alpha = x87(0xff - f->hidden) * s.brightness * 1.537870048196055e-05f * nz * nz * nz * nz * facing;
    const float opacity = float(alpha);
    if (0.001 > alpha) return;

    // The larger the middle of the picture, the less the sizes: for elements with the first flag more sharply so.
    const float square = nz * nz, outer = (1.0f - square) * 0.1f + 0.025f;
    float sharp = square;
    for (int i = 0; i < 12; ++i) sharp = sharp * nz;
    sharp = sharp * 0.1f + 0.025f;
    for (uint32_t i = 0; i < s.layers; ++i) {
        const LensFlareLayer& layer = s.layer[i];
        const float factor = layer.flags & LensFlareLayer::Sharp ? sharp : outer;
        const port::Temporary<Vector2> size;
        size->x = float(x87(s.width >> 1) * layer.size * factor);
        size->y = float(x87(s.height >> 1) * layer.size * factor);
        const port::Temporary<Vector> place;
        *place = {at->x - px * layer.along, at->y - py * layer.along, at->z, 0};
        if (!(layer.flags & LensFlareLayer::AtDepth)) place->z = 128.0f;
        uint32_t colour = 0;
        for (uint32_t n = 0; n < 3; ++n) colour |= uint32_t((layer.colour[n] * s.colour[n]) >> 8) << (8 * n);
        int32_t angle = 0;
        if (const uint32_t turns = layer.flags >> 3 & 3) {
            angle = int32_t(whole_towards_zero(arc_tangent(px, py) * 10430.3779296875f));
            if (turns == 2) angle = -angle;
        }
        const x87 share = layer.flags & LensFlareLayer::Brightens ? x87(layer.colour[3]) * opacity : x87(layer.colour[3]) * (x87(1.0f) - opacity);
        colour |= uint32_t(uint8_t(whole_towards_zero(share))) << 24;
        if (layer.flags & LensFlareLayer::Ring) draw_flare_ring(&*place, &*size, &world, layer.material, colour, angle);
        else draw_flare_star(&*place, &*size, layer.material, colour, &world, angle);
    }
}
} // namespace xmn::zge
