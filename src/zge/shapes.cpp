#include "zge/shapes.h"
#include "zge/device.h"
#include "zge/library_math.h"
#include "zge/material.h"
#include "zge/math.h"
#include "zge/original.h"
#include "zge/shader_state.h"
#include "zge/xbox_material.h"

namespace xmn::zge {
using guest::addr;
using guest::ref;
namespace {
constexpr uint32_t kRoomForCorners = 0x553, kRoomForQuadCorners = 0x551; // a batch is drawn once it has this many

void put(const Ptr<ShapeCorner>& from, addr* cursor) {
    const ShapeCorner& c = *from.get();
    DrawVertex& to = *guest::ptr<DrawVertex>(*cursor);
    to = {c.x, c.y, c.z, static_cast<uint32_t>(c.alpha << 24 | c.red << 16 | c.green << 8 | c.blue), c.u, c.v};
    *cursor += sizeof(DrawVertex);
}
uint32_t corners_until(addr cursor) { return (cursor - original::kShapeCorners) / sizeof(DrawVertex); }
const void* buffer() { return guest::ptr<const void>(original::kShapeCorners); }
void draw_buffered(uint32_t primitive, uint32_t count, const void* vertices) { device::draw(primitive, count, vertices, sizeof(DrawVertex)); }

void set_world_of(const Matrix* world, uint32_t flags) {
    if (!(flags & KeepsWorld)) shader_state()->set_world(const_cast<Matrix*>(world));
}
// Pixels of the window from its upper left corner; then the matrices are as before.
void draw_in_pixels(uint32_t primitive, uint32_t count, const void* vertices) {
    struct Matrices { Matrix identity, projection, world, saved_projection, saved_view; };
    const port::Temporary<Matrices> m;
    ShaderState* const state = shader_state();
    m->world = *state->matrix(ShaderState::World);
    m->saved_projection = *state->matrix(ShaderState::Projection);
    m->saved_view = *state->matrix(ShaderState::View);
    device::set_vertex_shader(0);
    device::set_pixel_shader(0);
    library::orthographic(&m->projection, 0, static_cast<float>(ref<int32_t>(original::kBackWidth)), static_cast<float>(ref<int32_t>(original::kBackHeight)), 0, 0, 10000);
    m->identity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    constexpr uint32_t kView = 2, kProjection = 3, kWorld = 256; // D3DTRANSFORMSTATETYPE
    device::set_transform(kWorld, &m->world);
    device::set_transform(kProjection, &m->projection);
    device::set_transform(kView, &m->identity);
    device::set_state(device::FogEnable, 0);
    draw_buffered(primitive, count, vertices);
    device::set_transform(kWorld, &m->world);
    device::set_transform(kProjection, &m->saved_projection);
    device::set_transform(kView, &m->saved_view);
}
// Lines, triangles and quads: shapes of the same material are collected and drawn together. `flush` draws what has been collected.
// The new material is chosen first: what is pending is drawn with it (sic).
template <class Shape, class Flush> addr collect(uint32_t flags, Shape* shapes, uint32_t count, uint32_t room, void (*copy)(const Shape*, addr*), Flush flush) {
    const uint32_t pass[2] = {0, ((flags & WithoutDepth) | 0x880000) >> 8};
    const port::Temporary<addr> cursor;
    *cursor = original::kShapeCorners;
    addr last = ~0u;
    for (uint32_t i = 0; i < count; ++i) {
        Shape& shape = shapes[i];
        if (!shape.material) shape.material = {ref<addr>(original::kNoTexture)};
        if (shape.material.value != last) {
            use_shape_material(pass, shape.material.get(), flags);
            last = shape.material.value;
            if (*cursor != original::kShapeCorners) {
                flush(corners_until(*cursor));
                *cursor = original::kShapeCorners;
            }
        }
        copy(&shape, &*cursor);
        if (corners_until(*cursor) >= room) {
            flush(corners_until(*cursor));
            *cursor = original::kShapeCorners;
        }
    }
    return *cursor;
}
} // namespace

void use_shape_material(const uint32_t* pass, Material* m, uint32_t flags) {
    use_and_draw(m, 0, pass[0], pass[1], 0xff, 0xff, 0xff, 0xff, 0);
    if (flags & WithoutDepth && !(flags & KeepsDepth)) device::set_state(device::ZEnable, 0);
    if (guest::to_guest(m) == ref<addr>(original::kNoTexture) && flags & Blended) {
        device::set_state(device::AlphaBlend, 1);
        device::set_state(device::SourceBlend, device::SourceAlpha);
        device::set_state(device::TargetBlend, device::InverseSourceAlpha);
        device::set_state(device::BlendOperation, 1);      // add
        device::set_state(device::ZWrite, 0);
    }
}

void copy_line(const LineShape* shape, addr* cursor) {
    for (const Ptr<ShapeCorner>& c : shape->corners) put(c, cursor);
}
void copy_triangle(const TriangleShape* shape, addr* cursor) {
    for (const Ptr<ShapeCorner>& c : shape->corners) put(c, cursor);
}
void copy_quad(const QuadShape* shape, addr* cursor) {
    for (const Ptr<ShapeCorner>& c : shape->corners) put(c, cursor);
}
void copy_strip(const StripShape* shape, addr* cursor) {
    for (uint32_t i = 0; i < shape->count; ++i) put(shape->corners.get()[i], cursor);
}

void draw_lines(const Matrix* world, uint32_t flags, LineShape* lines, uint32_t count) {
    set_world_of(world, flags);
    const auto flush = [](uint32_t corners) { draw_buffered(device::Lines, corners / 2, buffer()); };
    if (const addr end = collect(flags, lines, count, kRoomForCorners, &copy_line, flush); end != original::kShapeCorners)
        draw_in_pixels(device::Lines, corners_until(end) / 2, buffer());
}
void draw_triangles(const Matrix* world, uint32_t flags, TriangleShape* triangles, uint32_t count) {
    set_world_of(world, flags);
    const auto flush = [](uint32_t corners) { draw_buffered(device::Triangles, corners / 3, buffer()); };
    if (const addr end = collect(flags, triangles, count, kRoomForCorners, &copy_triangle, flush); end != original::kShapeCorners)
        draw_in_pixels(device::Triangles, corners_until(end) / 3, buffer());
}
void draw_quads(const Matrix* world, uint32_t flags, QuadShape* quads, uint32_t count) {
    set_world_of(world, flags);
    // Sic: what is drawn when the material changes or the buffer is full is a list of no points. Only the last batch is seen.
    const auto flush = [](uint32_t) { draw_buffered(1, 0, buffer()); };
    const addr end = collect(flags, quads, count, kRoomForQuadCorners, &copy_quad, flush);
    if (end == original::kShapeCorners) return;
    const uint32_t filled = corners_until(end) / 4;
    const DrawVertex* from = guest::ptr<const DrawVertex>(original::kShapeCorners);
    DrawVertex* to = guest::ptr<DrawVertex>(original::kShapeTriangles);
    for (uint32_t i = 0; i < filled; ++i, from += 4) for (const int corner : {0, 1, 2, 0, 2, 3}) *to++ = from[corner];
    draw_in_pixels(device::Triangles, filled * 2, guest::ptr<const void>(original::kShapeTriangles));
}
void draw_strips(const Matrix* world, uint32_t count, uint32_t flags, StripShape* strips) {
    set_world_of(world, flags);
    const uint32_t pass[2] = {0, ((flags & WithoutDepth) | 0x880000) >> 8};
    const port::Temporary<addr> cursor;
    *cursor = original::kShapeCorners;
    addr last = ~0u;
    for (uint32_t i = 0; i < count; ++i) {
        StripShape& strip = strips[i];
        if (!strip.material) strip.material = {ref<addr>(original::kNoTexture)};
        if (strip.material.value != last) {
            use_shape_material(pass, strip.material.get(), flags);
            last = strip.material.value;
        }
        copy_strip(&strip, &*cursor);
        draw_buffered(device::Strip, corners_until(*cursor) - 2, buffer());
        *cursor = original::kShapeCorners;
    }
}
} // namespace xmn::zge
