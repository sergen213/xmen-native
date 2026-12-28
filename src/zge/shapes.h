#pragma once
// Shapes drawn from memory, 0x44afb0-0x44c0ef: lines, triangles and quads in pixels of the window, strips of triangles in the world.
#include "zge/callback.h"
#include "zge/draw_list.h"

namespace xmn::zge {
struct Material;
struct Matrix;
struct ShapeCorner { float x, y, z; uint32_t unknown_0c; float u, v; uint8_t red, green, blue, alpha; };
// A material of 0 stands for the plain one; it is put into the shape when it is drawn.
struct LineShape { Ptr<Material> material; Ptr<ShapeCorner> corners[2]; };
struct TriangleShape { Ptr<Material> material; Ptr<ShapeCorner> corners[3]; };
struct QuadShape { Ptr<Material> material; Ptr<ShapeCorner> corners[4]; }; // around: drawn as the triangles 0 1 2 and 0 2 3
struct StripShape { Ptr<Material> material; Ptr<Ptr<ShapeCorner>> corners; uint32_t count; };
static_assert(sizeof(LineShape) == 0xc && sizeof(TriangleShape) == 0x10 && sizeof(QuadShape) == 0x14 && sizeof(StripShape) == 0xc);
// Flags of a drawing.
enum ShapeFlag : uint32_t { Blended = 2, KeepsDepth = 4, WithoutDepth = 0x2000000, KeepsWorld = 0x4000000 };

// The material for what is drawn from memory. `pass`: the two words for use_and_draw, kind and vertices.
void use_shape_material(const uint32_t* pass, Material*, uint32_t flags);
// `world` becomes the world matrix unless KeepsWorld; 0: no movement. Its fourth column is set.
void draw_lines(const Matrix* world, uint32_t flags, LineShape*, uint32_t count);
void draw_triangles(const Matrix* world, uint32_t flags, TriangleShape*, uint32_t count);
void draw_quads(const Matrix* world, uint32_t flags, QuadShape*, uint32_t count);
void draw_strips(const Matrix* world, uint32_t count, uint32_t flags, StripShape*);
// The corners of one shape go to `*cursor`, which moves behind them (a strip: its record as it is).
void copy_line(const LineShape*, guest::addr* cursor);
void copy_triangle(const TriangleShape*, guest::addr* cursor);
void copy_quad(const QuadShape*, guest::addr* cursor);
void copy_strip(const StripShape*, guest::addr* cursor);
} // namespace xmn::zge
