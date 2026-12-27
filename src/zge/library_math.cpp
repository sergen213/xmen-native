#include "zge/library_math.h"
#include <emmintrin.h>

namespace xmn::zge::library {
namespace {
__m128 row(const Matrix* m, uint32_t i) { return _mm_loadu_ps(&m->row[i].x); }
__m128 all(float v) { return _mm_set1_ps(v); }
void store_xyz(Vector* to, __m128 v) {
    _mm_storel_pi(reinterpret_cast<__m64*>(&to->x), v);
    _mm_store_ss(&to->z, _mm_movehl_ps(v, v));
}
constexpr int kPairs = _MM_SHUFFLE(2, 3, 0, 1), kHalves = _MM_SHUFFLE(1, 0, 3, 2); // which numbers change their places
__m128 swap_pairs(__m128 v) { return _mm_shuffle_ps(v, v, kPairs); }
__m128 swap_halves(__m128 v) { return _mm_shuffle_ps(v, v, kHalves); }
} // namespace

// The order of the additions differs from row to row.
void multiply(Matrix* to, const Matrix& a, const Matrix& b) {
    const __m128 b0 = _mm_loadu_ps(&b.row[0].x), b1 = _mm_loadu_ps(&b.row[1].x), b2 = _mm_loadu_ps(&b.row[2].x), b3 = _mm_loadu_ps(&b.row[3].x);
    Matrix m;
    for (uint32_t i = 0; i < 4; ++i) {
        const Vector& r = a.row[i];
        const __m128 x = _mm_mul_ps(_mm_set1_ps(r.x), b0), y = _mm_mul_ps(_mm_set1_ps(r.y), b1), z = _mm_mul_ps(_mm_set1_ps(r.z), b2), w = _mm_mul_ps(_mm_set1_ps(r.w), b3);
        const bool in_pairs = i == 0 || i == 3;
        _mm_storeu_ps(&m.row[i].x, in_pairs ? _mm_add_ps(_mm_add_ps(x, y), _mm_add_ps(z, w)) : _mm_add_ps(_mm_add_ps(_mm_add_ps(x, y), z), w));
    }
    *to = m;
}
Matrix transposed(const Matrix& m) {
    __m128 r[] = {_mm_loadu_ps(&m.row[0].x), _mm_loadu_ps(&m.row[1].x), _mm_loadu_ps(&m.row[2].x), _mm_loadu_ps(&m.row[3].x)};
    _MM_TRANSPOSE4_PS(r[0], r[1], r[2], r[3]);
    Matrix t;
    // The original moves these through the x87 registers, which mark a NaN as noticed. The fourth column of some matrices is garbage.
    const __m128 noticed = _mm_castsi128_ps(_mm_set1_epi32(0x400000));
    const __m128i through[] = {_mm_setr_epi32(0, -1, 0, 0), _mm_setr_epi32(-1, 0, 0, 0), _mm_setr_epi32(-1, -1, 0, 0), _mm_setr_epi32(-1, -1, -1, 0)};
    for (uint32_t i = 0; i < 4; ++i) {
        const __m128 nan = _mm_and_ps(_mm_cmpunord_ps(r[i], r[i]), _mm_castsi128_ps(through[i]));
        _mm_storeu_ps(&t.row[i].x, _mm_or_ps(r[i], _mm_and_ps(nan, noticed)));
    }
    return t;
}
Vector* transform(Vector* to, const Vector* v, const Matrix* m) {
    const Vector p = *v;
    const __m128 zw = _mm_add_ps(_mm_mul_ps(row(m, 2), all(p.z)), _mm_mul_ps(row(m, 3), all(p.w)));
    const __m128 xy = _mm_add_ps(_mm_mul_ps(row(m, 0), all(p.x)), _mm_mul_ps(row(m, 1), all(p.y)));
    _mm_storeu_ps(&to->x, _mm_add_ps(xy, zw));
    return to;
}
Vector* transform_point(Vector* to, const Vector* v, const Matrix* m) {
    const float x = v->x, y = v->y, z = v->z;
    const __m128 far = _mm_add_ps(_mm_mul_ps(row(m, 2), all(z)), row(m, 3));
    const __m128 p = _mm_add_ps(_mm_add_ps(_mm_mul_ps(row(m, 0), all(x)), _mm_mul_ps(row(m, 1), all(y))), far);
    const __m128 rough = _mm_rcp_ps(p), exact = _mm_sub_ps(_mm_add_ps(rough, rough), _mm_mul_ps(_mm_mul_ps(rough, p), rough));
    store_xyz(to, _mm_mul_ps(p, _mm_shuffle_ps(exact, exact, _MM_SHUFFLE(3, 3, 3, 3))));
    return to;
}
Vector* transform_direction(Vector* to, const Vector* v, const Matrix* m) {
    const float x = v->x, y = v->y, z = v->z;
    store_xyz(to, _mm_add_ps(_mm_add_ps(_mm_mul_ps(row(m, 0), all(x)), _mm_mul_ps(row(m, 1), all(y))), _mm_mul_ps(row(m, 2), all(z))));
    return to;
}
Vector* normalize(Vector* to, const Vector* v) {
    const Vector p = *v;
    const float square = (p.x * p.x + p.y * p.y) + (p.z * p.z + p.w * p.w);
    const float rough = _mm_cvtss_f32(_mm_rsqrt_ss(_mm_set_ss(square)));
    const float part = (3.0f - square * (rough * rough)) * 0.5f * rough;
    *to = {p.x * part, p.y * part, p.z * part, p.w * part};
    return to;
}
Vector* normalize_xyz(Vector* to, const Vector* v) {
    static const float kLeast = 1.42108547e-14f;
    const float x = v->x, y = v->y, z = v->z, square = (x * x + y * y) + z * z;
    float part = 0;
    if (square >= kLeast) {
        const float rough = _mm_cvtss_f32(_mm_rsqrt_ss(_mm_set_ss(square)));
        part = (3.0f - rough * square * rough) * (rough * 0.5f);
        to->x = x * part, to->y = y * part, to->z = z * part;
    } else to->x = to->y = to->z = 0;
    return to;
}
// Cramer's rule, as Intel has published it for SSE: products of two rows, each used for several cofactors.
Matrix* invert(Matrix* to, float* determinant, const Matrix* m) {
    const auto half = [](const Vector& low, const Vector& high, bool second) {
        const auto* const a = reinterpret_cast<const __m64*>(&low) + second;
        const auto* const b = reinterpret_cast<const __m64*>(&high) + second;
        return _mm_loadh_pi(_mm_loadl_pi(_mm_setzero_ps(), a), b);
    };
    const __m128 left_top = half(m->row[0], m->row[1], false), left_low = half(m->row[2], m->row[3], false);
    const __m128 right_top = half(m->row[0], m->row[1], true), right_low = half(m->row[2], m->row[3], true);
    // Columns of the matrix; of the second and the fourth one the halves have changed places.
    constexpr int kEven = _MM_SHUFFLE(2, 0, 2, 0), kOdd = _MM_SHUFFLE(3, 1, 3, 1);
    const __m128 c0 = _mm_shuffle_ps(left_top, left_low, kEven), c1 = _mm_shuffle_ps(left_low, left_top, kOdd);
    __m128 c2 = _mm_shuffle_ps(right_top, right_low, kEven);
    const __m128 c3 = _mm_shuffle_ps(right_low, right_top, kOdd);

    __m128 product = swap_pairs(_mm_mul_ps(c3, c2)), other = swap_halves(product);
    __m128 minor0 = _mm_sub_ps(_mm_mul_ps(c1, other), _mm_mul_ps(c1, product));
    __m128 minor1 = swap_halves(_mm_sub_ps(_mm_mul_ps(other, c0), _mm_mul_ps(product, c0)));

    product = swap_pairs(_mm_mul_ps(c1, c2)), other = swap_halves(product);
    minor0 = _mm_sub_ps(_mm_add_ps(_mm_mul_ps(c3, product), minor0), _mm_mul_ps(c3, other));
    __m128 minor3 = swap_halves(_mm_sub_ps(_mm_mul_ps(other, c0), _mm_mul_ps(product, c0)));

    product = swap_pairs(_mm_mul_ps(swap_halves(c1), c3)), other = swap_halves(product);
    c2 = swap_halves(c2);
    minor0 = _mm_sub_ps(_mm_add_ps(_mm_mul_ps(c2, product), minor0), _mm_mul_ps(c2, other));
    __m128 minor2 = swap_halves(_mm_sub_ps(_mm_mul_ps(other, c0), _mm_mul_ps(product, c0)));

    product = swap_pairs(_mm_mul_ps(c1, c0)), other = swap_halves(product);
    minor2 = _mm_sub_ps(_mm_mul_ps(c3, other), _mm_add_ps(_mm_mul_ps(c3, product), minor2));
    minor3 = _mm_sub_ps(_mm_sub_ps(_mm_mul_ps(product, c2), minor3), _mm_mul_ps(c2, other));

    product = swap_pairs(_mm_mul_ps(c3, c0)), other = swap_halves(product);
    minor1 = _mm_add_ps(_mm_mul_ps(other, c2), _mm_sub_ps(minor1, _mm_mul_ps(product, c2)));
    minor2 = _mm_sub_ps(_mm_add_ps(_mm_mul_ps(product, c1), minor2), _mm_mul_ps(c1, other));

    product = swap_pairs(_mm_mul_ps(c0, c2)), other = swap_halves(product);
    minor1 = _mm_sub_ps(_mm_add_ps(_mm_mul_ps(c3, product), minor1), _mm_mul_ps(c3, other));
    minor3 = _mm_add_ps(_mm_mul_ps(c1, other), _mm_sub_ps(minor3, _mm_mul_ps(product, c1)));

    __m128 sum = _mm_mul_ps(c0, minor0);
    sum = _mm_add_ps(swap_halves(sum), sum);
    const float value = _mm_cvtss_f32(_mm_add_ss(swap_pairs(sum), sum));
    if (!(value < 0 || value > 0)) return nullptr;
    if (determinant) *determinant = value;
    const float rough = _mm_cvtss_f32(_mm_rcp_ss(_mm_set_ss(value)));
    const __m128 part = all((rough + rough) - value * (rough * rough));
    const __m128 minors[] = {minor0, minor1, minor2, minor3};
    for (uint32_t i = 0; i < 4; ++i) _mm_storeu_ps(&to->row[i].x, _mm_mul_ps(minors[i], part));
    return to;
}

// ---- without SSE: the original counts on the x87 -----------------------------------------------------------------------------------------------
Matrix* look_at(Matrix* to, const Vector* eye, const Vector* at, const Vector* up) {
    const auto cross = [](const Vector& a, const Vector& b) {
        return Vector{float(x87(a.y) * b.z - x87(a.z) * b.y), float(x87(a.z) * b.x - x87(a.x) * b.z), float(x87(a.x) * b.y - x87(a.y) * b.x), 0};
    };
    const auto depth = [eye](const Vector& axis) { return float(-(x87(axis.x) * eye->x + x87(axis.y) * eye->y + x87(axis.z) * eye->z)); };
    Vector back{float(x87(eye->x) - at->x), float(x87(eye->y) - at->y), float(x87(eye->z) - at->z), 0};
    normalize_xyz(&back, &back);
    Vector right = cross(*up, back);
    normalize_xyz(&right, &right);
    const Vector top = cross(back, right);
    const Matrix made{{{right.x, top.x, back.x, 0}, {right.y, top.y, back.y, 0}, {right.z, top.z, back.z, 0}, {depth(right), depth(top), depth(back), 1}}};
    *to = made;
    return to;
}
Matrix* orthographic(Matrix* to, float left, float right, float bottom, float top, float near, float far) {
    const x87 one = 1, across = one / (x87(right) - left);
    const float upwards = float(one / (x87(top) - bottom)), away = float(one / (x87(far) - near));
    *to = {{{float(across * 2), 0, 0, 0}, {0, float(x87(upwards) * 2), 0, 0}, {0, 0, away, 0},
            {float(-((x87(left) + right) * across)), float(-((x87(bottom) + top) * upwards)), float(-(x87(away) * near)), 1}}};
    return to;
}
} // namespace xmn::zge::library
