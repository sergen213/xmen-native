#pragma once
// The arithmetic of D3DX, the library of Direct3D 9, in the versions for processors with SSE2. Some use the processor's approximate square root and
// reciprocal with one step of refinement, so that the last bits depend on the processor, as in the original. Points are rows: v * M.
#include "zge/math.h"

namespace xmn::zge::library {
void multiply(Matrix* to, const Matrix& a, const Matrix& b);                        // may be the same places
Matrix transposed(const Matrix&);
Vector* transform(Vector* to, const Vector* v, const Matrix* m);                 // all four numbers
Vector* transform_point(Vector* to, const Vector* v, const Matrix* m);           // three numbers, w = 1; divides by the w that results
Vector* transform_direction(Vector* to, const Vector* v, const Matrix* m);       // three numbers, w = 0
Vector* normalize(Vector* to, const Vector* v);                                  // all four numbers
Vector* normalize_xyz(Vector* to, const Vector* v);                              // three numbers; what is almost 0 becomes 0
Matrix* invert(Matrix* to, float* determinant, const Matrix* m);                 // determinant may be missing; nullptr, and nothing written, without an inverse
Matrix* look_at(Matrix* to, const Vector* eye, const Vector* at, const Vector* up); // right-handed: the eye looks along -z
Matrix* orthographic(Matrix* to, float left, float right, float bottom, float top, float near, float far); // left-handed, depth 0 to 1
Matrix* scaling(Matrix* to, float x, float y, float z);
Matrix* reflect(Matrix* to, const Vector* plane);                                 // the mirror of a plane, all four numbers of it normalised
Vector* plane_from_point_normal(Vector* to, const Vector* point, const Vector* normal); // normal and distance; to may be the point
} // namespace xmn::zge::library
