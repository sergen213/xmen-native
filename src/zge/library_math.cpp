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
// Of two NaNs the processor hands on the one of the first operand. The compiler may let the operands of a sum or a product change their places,
// so the instructions are written out, each with its operands in the order of the original.
__m128 mul(__m128 a, __m128 b) { asm("mulps %1, %0" : "+x"(a) : "x"(b)); return a; }
__m128 add(__m128 a, __m128 b) { asm("addps %1, %0" : "+x"(a) : "x"(b)); return a; }
float mul(float a, float b) { asm("mulss %1, %0" : "+x"(a) : "x"(b)); return a; }
float add(float a, float b) { asm("addss %1, %0" : "+x"(a) : "x"(b)); return a; }
} // namespace

// The order of the additions differs from row to row, and in the last row the factors have changed their places.
void multiply(Matrix* to, const Matrix& a, const Matrix& b) {
    const __m128 b0 = _mm_loadu_ps(&b.row[0].x), b1 = _mm_loadu_ps(&b.row[1].x), b2 = _mm_loadu_ps(&b.row[2].x), b3 = _mm_loadu_ps(&b.row[3].x);
    Matrix m;
    for (uint32_t i = 0; i < 4; ++i) {
        const Vector& r = a.row[i];
        const auto product = [i](float n, __m128 row) { return i == 3 ? mul(row, all(n)) : mul(all(n), row); };
        const __m128 x = product(r.x, b0), y = product(r.y, b1), z = product(r.z, b2), w = product(r.w, b3);
        const bool in_pairs = i == 0 || i == 3;
        _mm_storeu_ps(&m.row[i].x, in_pairs ? add(add(x, y), add(z, w)) : add(add(add(x, y), z), w));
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
    const __m128 zw = add(mul(row(m, 2), all(p.z)), mul(row(m, 3), all(p.w)));
    const __m128 xy = add(mul(row(m, 0), all(p.x)), mul(row(m, 1), all(p.y)));
    _mm_storeu_ps(&to->x, add(xy, zw));
    return to;
}
Vector* transform_point(Vector* to, const Vector* v, const Matrix* m) {
    const float x = v->x, y = v->y, z = v->z;
    const __m128 far = add(mul(row(m, 2), all(z)), row(m, 3));
    const __m128 p = add(add(mul(row(m, 0), all(x)), mul(row(m, 1), all(y))), far);
    const __m128 rough = _mm_rcp_ps(p), exact = _mm_sub_ps(add(rough, rough), mul(mul(rough, p), rough));
    store_xyz(to, mul(p, _mm_shuffle_ps(exact, exact, _MM_SHUFFLE(3, 3, 3, 3))));
    return to;
}
Vector* transform_direction(Vector* to, const Vector* v, const Matrix* m) {
    const float x = v->x, y = v->y, z = v->z;
    // For a matrix at a multiple of 16 the original takes the factors the other way round.
    const bool aligned = (reinterpret_cast<uintptr_t>(m) & 15) == 0;
    const auto product = [m, aligned](uint32_t i, float n) { return aligned ? mul(all(n), row(m, i)) : mul(row(m, i), all(n)); };
    store_xyz(to, add(add(product(0, x), product(1, y)), product(2, z)));
    return to;
}
Vector* normalize(Vector* to, const Vector* v) {
    const Vector p = *v;
    const float square = add(add(mul(p.x, p.x), mul(p.y, p.y)), add(mul(p.z, p.z), mul(p.w, p.w)));
    const float rough = _mm_cvtss_f32(_mm_rsqrt_ss(_mm_set_ss(square)));
    const float part = mul(mul(3.0f - mul(square, mul(rough, rough)), 0.5f), rough);
    *to = {mul(p.x, part), mul(p.y, part), mul(p.z, part), mul(p.w, part)};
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

    __m128 product = swap_pairs(mul(c3, c2)), other = swap_halves(product);
    __m128 minor0 = _mm_sub_ps(mul(c1, other), mul(c1, product));
    __m128 minor1 = swap_halves(_mm_sub_ps(mul(other, c0), mul(product, c0)));

    product = swap_pairs(mul(c1, c2)), other = swap_halves(product);
    minor0 = _mm_sub_ps(add(mul(c3, product), minor0), mul(c3, other));
    __m128 minor3 = swap_halves(_mm_sub_ps(mul(other, c0), mul(product, c0)));

    product = swap_pairs(mul(swap_halves(c1), c3)), other = swap_halves(product);
    c2 = swap_halves(c2);
    minor0 = _mm_sub_ps(add(mul(c2, product), minor0), mul(c2, other));
    __m128 minor2 = swap_halves(_mm_sub_ps(mul(other, c0), mul(product, c0)));

    product = swap_pairs(mul(c1, c0)), other = swap_halves(product);
    minor2 = _mm_sub_ps(mul(c3, other), add(mul(c3, product), minor2));
    minor3 = _mm_sub_ps(_mm_sub_ps(mul(product, c2), minor3), mul(c2, other));

    product = swap_pairs(mul(c3, c0)), other = swap_halves(product);
    minor1 = add(mul(other, c2), _mm_sub_ps(minor1, mul(product, c2)));
    minor2 = _mm_sub_ps(add(mul(product, c1), minor2), mul(c1, other));

    product = swap_pairs(mul(c0, c2)), other = swap_halves(product);
    minor1 = _mm_sub_ps(add(mul(c3, product), minor1), mul(c3, other));
    minor3 = add(mul(c1, other), _mm_sub_ps(minor3, mul(product, c1)));

    __m128 sum = mul(c0, minor0);
    sum = add(swap_halves(sum), sum);
    const float value = _mm_cvtss_f32(_mm_add_ss(swap_pairs(sum), sum));
    if (!(value < 0 || value > 0)) return nullptr;
    if (determinant) *determinant = value;
    const float rough = _mm_cvtss_f32(_mm_rcp_ss(_mm_set_ss(value)));
    const __m128 part = all((rough + rough) - value * (rough * rough));
    const __m128 minors[] = {minor0, minor1, minor2, minor3};
    for (uint32_t i = 0; i < 4; ++i) _mm_storeu_ps(&to->row[i].x, mul(minors[i], part));
    return to;
}

Matrix* reflect(Matrix* to, const Vector* plane) {
    const __m128 p = _mm_loadu_ps(&plane->x);
    const __m128 xyz = _mm_and_ps(p, _mm_castsi128_ps(_mm_setr_epi32(-1, -1, -1, 0))); // the w of the plane does not count for its length
    const __m128 squares = mul(xyz, xyz), halves = add(squares, _mm_movehl_ps(squares, squares));
    const float square = add(_mm_cvtss_f32(halves), _mm_cvtss_f32(_mm_shuffle_ps(halves, halves, _MM_SHUFFLE(0, 0, 0, 1))));
    const float rough = _mm_cvtss_f32(_mm_rsqrt_ss(_mm_set_ss(square)));
    const float part = mul(mul(0.5f, rough), 3.0f - mul(mul(square, rough), rough));
    const __m128 n = mul(p, all(part)), twice = mul(_mm_setr_ps(-2, -2, -2, 0), n);
    // Each row is one number of the plane times -2 * normal, plus the row of the identity. The second one has its factors the other way round.
    const __m128 x = add(mul(_mm_shuffle_ps(n, n, _MM_SHUFFLE(0, 0, 0, 0)), twice), _mm_setr_ps(1, 0, 0, 0));
    const __m128 y = add(mul(twice, _mm_shuffle_ps(n, n, _MM_SHUFFLE(1, 1, 1, 1))), _mm_setr_ps(0, 1, 0, 0));
    const __m128 z = add(mul(_mm_shuffle_ps(n, n, _MM_SHUFFLE(2, 2, 2, 2)), twice), _mm_setr_ps(0, 0, 1, 0));
    const __m128 w = add(mul(_mm_shuffle_ps(n, n, _MM_SHUFFLE(3, 3, 3, 3)), twice), _mm_setr_ps(0, 0, 0, 1));
    _mm_storeu_ps(&to->row[0].x, x);
    _mm_storeu_ps(&to->row[1].x, y);
    _mm_storeu_ps(&to->row[2].x, z);
    _mm_storeu_ps(&to->row[3].x, w);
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
Matrix* scaling(Matrix* to, float x, float y, float z) {
    *to = {{{x, 0, 0, 0}, {0, y, 0, 0}, {0, 0, z, 0}, {0, 0, 0, 1}}};
    return to;
}
Vector* plane_from_point_normal(Vector* to, const Vector* point, const Vector* normal) {
    // On the x87 as it stands: which of two NaNs comes out also depends on the order in which they are loaded. The first number goes through
    // its registers, which mark a NaN as noticed; the other two are copied. to may be the point or the normal.
    asm("flds %1\n\tfstps %0" : "=m"(to->x) : "m"(normal->x) : "st");
    to->y = normal->y;
    to->z = normal->z;
    asm("flds %1\n\tfmuls %2\n\tflds %3\n\tfmuls %4\n\tfaddp\n\tflds %5\n\tfmuls %6\n\tfaddp\n\tfchs\n\tfstps %0" : "=m"(to->w)
        : "m"(point->y), "m"(normal->y), "m"(point->z), "m"(normal->z), "m"(point->x), "m"(normal->x) : "st", "st(1)");
    return to;
}
} // namespace xmn::zge::library
