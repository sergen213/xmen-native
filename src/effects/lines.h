#pragma once
// Geometry of lines, curves, planes and boxes, for effects, cameras and the AI.
#include "zge/camera.h"
#include "zge/math.h"

namespace xmn::effects {
using zge::Matrix, zge::Vector, zge::x87;
struct Plane { float x, y, z, distance; };                 // distance: along the normal, below 0 beyond the origin
x87 height_above(const Plane*, const Vector*);
void construct_plane(Plane*, const Vector* on_it, const Vector* normal);
x87 curve_length(const Vector* four, float precision);     // of a Bezier curve; halves it until each half is nearly straight
float nearest_on_curve(const Vector* four, uint32_t steps, const Vector* to, float* distance); // how far along, 0 to 1; distance may be nullptr
Matrix* look_at(Matrix* to, const Vector* from, const Vector* at, uint32_t);
void closest_on_segment(Vector* to, const Vector* from, const Vector* until, const Vector* place);
void closest_between(const Vector* from, const Vector* until, const Vector* direction, const Vector* place, Vector* found); // the same; direction may be nullptr
void set_path_precision(uint32_t);
void reset_path_precision();
void widen(Vector* box, const Vector* point);              // box: the lowest and the highest corner
void box_around(Vector* box, const Vector* ball);          // ball: its radius is w
uint32_t project(const zge::Camera*, const Vector* seen, Vector* to); // 0: it is behind the eye
uint32_t put_on_screen(zge::Camera*, const Vector* place, Vector* to, int32_t unit); // unit 1: from 0 to 1, 2: pixels
uint32_t read_place_of(void* object, Vector* to);          // 0: it has none
} // namespace xmn::effects
