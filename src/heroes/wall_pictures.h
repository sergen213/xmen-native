#pragma once
// Pictures that lie on walls and floors: burns, ice, blood ("PatchOnSurface"). Each one is cut out of the triangles of the shape that it
// hits, with the six sides of its box, and then drawn a little above them. 64 pictures share a ring of 2,000 corners; the oldest ones go.
#include "heroes/effects.h"
#include "heroes/physics_original.h"
#include "zge/containers.h"
#include "zge/draw_list.h"

namespace xmn::heroes {
struct Corner { float x, y, z; uint8_t unknown_0c, count, unknown_0e[2]; float u, v; uint8_t color[4]; uint32_t unknown_1c; }; // count: of its polygon, at the first corner
static_assert(sizeof(Corner) == 0x20);
struct CornerRange {                               // two parts when it goes over the end of the ring
    Ptr<Corner> data;
    uint32_t count;
    Ptr<Corner> rest;
    uint32_t rest_count, parts, first, total;         // first: index in the ring
    Corner* at(uint32_t i) const;                  // beyond the end: the last one
    void add(const CornerRange*);                  // that lies behind it
};
struct CornerRing {
    uint32_t unknown_00, free, next, oldest, size; // next: the first free one
    Ptr<Corner> data;
    bool take(uint32_t count, CornerRange* to);
};
struct Patch : zge::Link {
    enum Flags : uint32_t { Goes = 1 };
    float seconds, fades_in, fades_out, all_fades_in, all_fades_out, size; // 08: what is left, then the whole times
    uint8_t alpha, unknown_21[3];
    uint32_t material;                             // 24
    uint8_t unknown_28[0x18];
    Matrix frame;                                  // 40: of the body it lies on
    Vector place, normal;                          // 80
    uint32_t polygons;                             // a0
    float crowded;                                 // a4: less than 1 when there is no more room for new ones
    CornerRange corners;                           // a8
    Ptr<zge::DrawVertices> vertices[2], filled;    // c4: one is drawn, the other one changes
    Ptr<zge::DrawList> list;
    uint32_t which, vertex_count, ready;           // d4
    uint32_t has_corners[2];                       // e0
    uint8_t color[4];                              // e8: the last one is how far it can be seen now
    uint32_t flags, unknown_f0[4];
    Patch* create();
    Patch* take_over(const Patch* from);           // how long it lasts, where it lies and how it looks
};
static_assert(offsetof(Patch, polygons) == 0xa0 && offsetof(Patch, vertices) == 0xc4 && offsetof(Patch, flags) == 0xec && sizeof(Patch) == 0x100);
struct PatchPool {
    static constexpr uint32_t kPatches = 64;
    zge::List used, unused;                        // the newest one is the first
    Ptr<Patch> patches;
    PatchPool* create(uint32_t count);
    void destroy();
};
struct Side { float distance; uint32_t unknown_04[3]; Vector normal; }; // of the box; the normal looks inside
struct Clipper {                                   // a triangle that loses what lies outside
    struct Polygon { uint32_t count, unknown_04[3]; Vector points[8]; };
    Polygon polygons[2];
    uint32_t which, unknown_124[3];
    Polygon& now() { return polygons[which]; }
    void change(uint32_t kept);                    // goes on with the other polygon, which gets the first ones of this
    void normal(Vector* to) const;
};
static_assert(offsetof(Clipper, which) == 0x120);
void start_wall_pictures(), end_wall_pictures(), update_wall_pictures(float seconds);
uint32_t draw_wall_pictures(uint32_t);
void add_wall_picture(WallPicture*);
bool is_wall_picture_valid(WallPicture*);          // method of it
void forget_patch(Patch*);
bool forget_oldest_patch(const Patch* besides);
void reset_patch(Patch*);
void make_sides(Side* to, const Vector* low, const Vector* high, const Matrix* axes);
void clip(Clipper*, const Side*);
uint32_t cut_out(Patch*, Vector* normals, const Side* sides, const Vector* direction, uint8_t* triangles, const PhysicsArray<uint32_t>* keys); // whether it has an edge
Patch* lay_patch(uint8_t* shape, const Matrix* frame, const WallPicture*, const Vector* low, const Vector* high);
} // namespace xmn::heroes
