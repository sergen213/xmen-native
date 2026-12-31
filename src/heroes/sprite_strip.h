#pragma once
// Strips of pictures that always turn their flat side to the eye: beams, bolts and trails. They go along points in the level.
#include "heroes/objects.h"
#include "zge/containers.h"
#include "zge/draw_list.h"
#include "zge/memory.h"

namespace xmn::heroes {
struct StripPoint { Vector place; float width, alpha, unknown_18[2]; }; // alpha: 0 to 255
static_assert(sizeof(StripPoint) == 0x20);
struct SpriteSource { float left, right, top, bottom; uint32_t repeats; }; // the part of the picture
struct VertexPool {                                // shared by strips of one length
    struct Element : zge::Link { Ptr<zge::DrawVertices> vertices; };
    zge::List used, unused;
};
struct SpriteStrip {
    enum Kind : uint32_t { Stretched, Tiled };     // one picture over several points, or one for each step
    enum Flags : uint8_t { Fades = 4, Listens = 8 };
    static constexpr uint32_t kMost = 32;
    struct Start { float u, v; };
    Ptr<VertexPool> pool;
    uint32_t most, count;
    Ptr<StripPoint> points;
    zge::AnyPtr memory;                                // 10
    uint8_t color[4];
    uint32_t texture;
    SpriteSource source;                           // 1c
    uint32_t fades;                                // 30: along the strip
    uint8_t alpha, unknown_35[3];
    float fade_per_step;
    uint32_t uses_alpha_of_points, faces_eye;      // 3c
    uint32_t listener, set_only_48;
    uint32_t vertex_count, steps, passes, turns;   // 4c: how often it is drawn, and in how many directions
    Kind kind;                                     // 5c
    uint32_t set_only_60;
    Ptr<float> lengths, sums;                      // 64: of the steps, and of those under one picture
    uint32_t set_only_6c[2];
    int32_t columns, rows;                         // 74: pictures in the texture
    Ptr<Start> starts;                             // 7c: a random picture for each step
    Ptr<VertexPool::Element> pooled[2];            // 80
    Ptr<zge::DrawVertices> vertices[2], filled;
    Ptr<zge::DrawList> list;                       // 94
    uint32_t which;
    Ptr<zge::ClassPool> memory_pool;
    uint32_t unknown_a0;
    SpriteStrip* create(uint32_t most_, Kind, uint8_t flags, uint32_t passes_, uint32_t turns_, uint32_t columns_, uint32_t rows_, uint32_t uses_alpha, uint32_t texture_, uint32_t faces, VertexPool*);
    void destroy();
    void set_color(const uint32_t*);
    uint32_t set_source(const SpriteSource*, StripPoint*, uint32_t count_, uint32_t, uint32_t); // 0: less than two points
    uint32_t choose_pictures();
    void take_vertices(), return_vertices();
    void build(const Matrix* eye);
    void draw_stretched(uint32_t camera);
    void draw_tiled(uint32_t camera, float, float, const Vector* from, const Vector* to);
private:
    zge::DrawVertices* new_vertices() const;
    void write(zge::DrawVertex*, const Vector&) const;
    void add_passes() const;
    void finish(const Matrix* eye, Vector way, bool mirrors) const;
};
static_assert(offsetof(SpriteStrip, source) == 0x1c && offsetof(SpriteStrip, vertex_count) == 0x4c && offsetof(SpriteStrip, columns) == 0x74 && offsetof(SpriteStrip, vertices) == 0x88 && sizeof(SpriteStrip) == 0xa4);
SpriteStrip* new_sprite_strip();
void free_sprite_strip(SpriteStrip*);
uint32_t draw_strip_stretched(SpriteStrip*), draw_strip_tiled(SpriteStrip*); // the calls of each frame, on the camera that draws
void move_to_eye(uint32_t, StripPoint*, uint32_t count, const Matrix* eye); // method; the object is not used
} // namespace xmn::heroes
