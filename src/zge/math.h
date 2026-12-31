#pragma once
// Numbers as the original computes them. SSE code is ordinary `float`. x87 code is written with the type x87: the compiler then uses that
// unit, and the control word of the calling thread rounds every step as in the original (24 bits on the main thread once the graphics
// device exists, else 53). Convert to float or double exactly where the original stores one.
//
// Constants must come from variables of type float or double (`static const float`, not constexpr), or the compiler folds them at 64 bits.
#include <cstdint>
#include <xmmintrin.h>

namespace xmn::zge {
using x87 = long double;

// The instructions themselves. The functions of the C library give other last digits.
inline x87 sine(x87 v) { asm volatile("fsin" : "+t"(v) : : "fpsr"); return v; }
inline x87 cosine(x87 v) { asm volatile("fcos" : "+t"(v) : : "fpsr"); return v; }
inline x87 tangent(x87 v) { asm volatile("fptan; fstp %%st(0)" : "+t"(v) : : "fpsr", "st(1)"); return v; } // fptan, then the 1 it pushes is dropped
inline x87 square_root(x87 v) { asm volatile("fsqrt" : "+t"(v) : : "fpsr"); return v; }
inline x87 arc_tangent(x87 y, x87 x) { asm volatile("fpatan" : "+t"(x) : "u"(y) : "st(1)", "fpsr"); return x; } // of y / x, by quadrant
inline x87 absolute(x87 v) { asm volatile("fabs" : "+t"(v)); return v; }
// The C library's intrinsic logarithms and e^x.
inline x87 natural_logarithm(x87 v) { // fyl2x with ln 2
    asm("fyl2x" : "+t"(v) : "u"(0.693147180559945309417232121458176568L) : "st(1)");
    return v;
}
inline x87 decimal_logarithm(x87 v) { // fyl2x with log10 2
    asm("fyl2x" : "+t"(v) : "u"(0.301029995663981195213738894724493027L) : "st(1)");
    return v;
}
inline x87 exponential(x87 v) {
    const x87 power = v * 1.442695040888963407359924681001892137L, whole = __builtin_nearbyintl(power); // log2 e
    x87 part = power - whole;
    asm("f2xm1" : "+t"(part));
    return __builtin_scalbnl(part + 1, int(whole));
}
// How the original makes a number of 32 bits without a sign: a large one is rounded once more on the way.
inline x87 unsigned_number(uint32_t v) {
    static const float kTwoTo32 = 4294967296.0f;
    const x87 n = int32_t(v);
    return int32_t(v) < 0 ? n + kTwoTo32 : n;
}
// fild, fist: to the nearest whole number, halves to the even one
inline int32_t nearest(x87 v) { int32_t n; asm volatile("fistpl %0" : "=m"(n) : "t"(v) : "st"); return n; }

// Small functions of the original that take their number from a caller's float.
int64_t whole_towards_zero(x87 v);                      // of v as a float; too large or no number: -2^31
x87 float_absolute(float v);
x87 float_sine(float v);
x87 float_cosine(float v);

inline float square_root_sse(float v) { return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(v))); }
inline float reciprocal_estimate(float v) { return _mm_cvtss_f32(_mm_rcp_ss(_mm_set_ss(v))); }      // rcpss, 12 bits
inline float inverse_root_estimate(float v) { return _mm_cvtss_f32(_mm_rsqrt_ss(_mm_set_ss(v))); }  // rsqrtss, 12 bits

// ---- vectors and matrices -----------------------------------------------------------------------------------
// The fourth number is padding unless a function says otherwise. Rows are the axes, row 3 the place: point * matrix.
struct Vector { float x, y, z, w; };
// pow of the C library, on doubles as msvcr71's _CIpow takes them. Its last bit is not msvcr71's in about 1 of 1,000 inputs; the game
// rounds every result to float or cuts it to a whole number, and the courses of the missions are the same.
x87 power(x87 base, x87 exponent);
x87 power_of(float base, float exponent);
struct Quaternion { float x, y, z, w; };
struct Matrix { Vector row[4]; };
struct Box { Vector low, high; };
void start_box(Box*, const Vector*);                    // around this place alone; widen it by others
struct Angles { int16_t x, y, z; };                     // a full turn is 65536
static_assert(sizeof(Matrix) == 64);

inline const float kRadiansPerUnit = 9.58738019107841e-05f; // of one unit of an angle; a full turn has 65536
struct Turn { float sine, cosine; };
Turn turn(int16_t angle);
float normalize(Vector* to, const Vector* from);        // returns the length; a zero vector becomes the direction (1, 1, 1)
void absolute(Vector* to, const Vector* from);
void add_scaled(Vector* to, const Vector* from, const Vector* step, float factor);
void rotate_x(Vector* to, const Vector* from, int16_t angle);
void rotate_y(Vector* to, const Vector* from, int16_t angle);
void rotate_z(Vector* to, const Vector* from, int16_t angle);
// Turn the three axes, or all four rows. `to` gets a copy of `from` first.
void turn_axes_x(Matrix* to, const Matrix* from, int16_t angle);
void turn_axes_y(Matrix* to, const Matrix* from, int16_t angle);
void turn_axes_z(Matrix* to, const Matrix* from, int16_t angle);
void turn_x(Matrix* to, const Matrix* from, int16_t angle);
void turn_y(Matrix* to, const Matrix* from, int16_t angle);
void turn_z(Matrix* to, const Matrix* from, int16_t angle);
bool is_right_handed(const Matrix*);                      // false for one that mirrors
void make_orthogonal(Matrix* to, const Matrix* from);    // keeps the direction of the x axis, then of the x-y plane; `to` may be the same
void mirror_x_axis(Matrix* to, const Matrix* from);      // `to` may be the same
Matrix* invert_rigid(Matrix* to, const Matrix* from);    // of a rotation and a place
void multiply(Matrix* to, const Matrix&, const Matrix& by); // without the fourth columns; `to` may be the first one
// The place v by the matrix, all four numbers, in the order of the original's sums.
inline Vector transform(const Matrix& m, const Vector& v) {
    const auto one = [&](float Vector::*c) { return (m.row[0].*c * v.x + m.row[1].*c * v.y) + (m.row[2].*c * v.z + m.row[3].*c); };
    return {one(&Vector::x), one(&Vector::y), one(&Vector::z), one(&Vector::w)};
}
void box_around(Box* to, const Matrix*, const Box*);    // axis-parallel box around the transformed one
void random_vector(Vector* to);                         // each number between -1 and 1
Quaternion quaternion_of(const Matrix&);
Quaternion quaternion_of(const Angles&);
// Turns around x, then y, then z that give the rows of the matrix. Where the first row points along z, the turn around z is 0.
Angles angles_of(const Matrix&);
Quaternion quaternion_around(const Vector& axis, int16_t angle);
Quaternion multiply(const Quaternion& a, const Quaternion& b);
void rotate(Vector* to, const Quaternion&, const Vector& from); // from may be `to`
bool is_identity(const Quaternion&);                    // nearly
Quaternion* invert(Quaternion* to, const Quaternion*);   // with the length 1; `to` may be the same
void turn_part(Quaternion* to, const Quaternion* a, const Quaternion* b, float part); // on the way from a (0) to b (1)
Quaternion* turn_between(Quaternion* to, const Vector* from, const Vector* towards); // of two directions with the length 1
Quaternion* turn_towards(Quaternion* to, const Vector* direction, const Vector* up); // the second half of a turn: after the z axis has reached the direction, y to up
int32_t angle_of_cosine(float);                         // what lies outside of -1 to 1 counts as these
void set_axes(Matrix* to, const Quaternion&);           // rows 0 to 2 without their padding
void set_axes_towards(Matrix* to, const Vector& direction); // row 2 is the direction
} // namespace xmn::zge
