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
inline x87 square_root(x87 v) { asm volatile("fsqrt" : "+t"(v) : : "fpsr"); return v; }
inline x87 arc_tangent(x87 y, x87 x) { asm volatile("fpatan" : "+t"(x) : "u"(y) : "st(1)", "fpsr"); return x; } // of y / x, by quadrant
inline x87 absolute(x87 v) { asm volatile("fabs" : "+t"(v)); return v; }
// fild, fist: to the nearest whole number, halves to the even one
inline int32_t nearest(x87 v) { int32_t n; asm volatile("fistpl %0" : "=m"(n) : "t"(v) : "st"); return n; }

inline float square_root_sse(float v) { return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(v))); }
inline float reciprocal_estimate(float v) { return _mm_cvtss_f32(_mm_rcp_ss(_mm_set_ss(v))); }      // rcpss, 12 bits
inline float inverse_root_estimate(float v) { return _mm_cvtss_f32(_mm_rsqrt_ss(_mm_set_ss(v))); }  // rsqrtss, 12 bits
} // namespace xmn::zge
