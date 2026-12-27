#include "zge/shader_state.h"
#include "zge/device.h"
#include "zge/math.h"
#include "zge/memory.h"
#include "zge/scene.h"
#include <cstring>
#include <emmintrin.h>

namespace xmn::zge {
using guest::ref;
namespace {
// Functions of the Direct3D library that is part of the program. The choice between its versions depends on the processor; since SSE2 it is always the same.
constexpr port::Convention kStdcall = port::Convention::Stdcall;
void invert(Matrix* to, const Matrix* m) { port::Original<void(Matrix*, float*, const Matrix*)>{"xmen", 0x66ab84, kStdcall}(to, nullptr, m); }
void normalize_library(Vector* to, const Vector* v) { port::Original<void(Vector*, const Vector*)>{"xmen", 0x66a0f5, kStdcall}(to, v); }
void turn_library(Vector* to, const Vector* v, const Matrix* m) { port::Original<void(Vector*, const Vector*, const Matrix*)>{"xmen", 0x669e90, kStdcall}(to, v, m); }
void transform_library(Vector* to, const Vector* v, const Matrix* m) { port::Original<void(Vector*, const Vector*, const Matrix*)>{"xmen", 0x669d7d, kStdcall}(to, v, m); }

// Like the library: the order of the additions differs from row to row.
void multiply_all(Matrix* to, const Matrix& a, const Matrix& b) {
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
Matrix columns(const Matrix& m) {
    __m128 r[] = {_mm_loadu_ps(&m.row[0].x), _mm_loadu_ps(&m.row[1].x), _mm_loadu_ps(&m.row[2].x), _mm_loadu_ps(&m.row[3].x)};
    _MM_TRANSPOSE4_PS(r[0], r[1], r[2], r[3]);
    Matrix t;
    // The library moved these through the x87 registers, which mark a NaN as noticed. The fourth column of some matrices is garbage.
    const __m128 noticed = _mm_castsi128_ps(_mm_set1_epi32(0x400000));
    const __m128i through[] = {_mm_setr_epi32(0, -1, 0, 0), _mm_setr_epi32(-1, 0, 0, 0), _mm_setr_epi32(-1, -1, 0, 0), _mm_setr_epi32(-1, -1, -1, 0)};
    for (uint32_t i = 0; i < 4; ++i) {
        const __m128 nan = _mm_and_ps(_mm_cmpunord_ps(r[i], r[i]), _mm_castsi128_ps(through[i]));
        _mm_storeu_ps(&t.row[i].x, _mm_or_ps(r[i], _mm_and_ps(nan, noticed)));
    }
    return t;
}
constexpr Matrix kNoMovement{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
void make_movement(Matrix* m) {
    m->row[0].w = m->row[1].w = m->row[2].w = 0;
    m->row[3].w = 1;
}
// Turns back and then moves by the opposite of the place, although that has not been turned.
void invert_turn(Matrix* to, const Matrix& from) {
    const TemporaryMatrix turn;
    *turn = from;
    (*turn).row[3].x = (*turn).row[3].y = (*turn).row[3].z = 0;
    invert(to, &*turn);
    to->row[3].x = 0.0f - from.row[3].x;
    to->row[3].y = 0.0f - from.row[3].y;
    to->row[3].z = 0.0f - from.row[3].z;
}
constexpr uint32_t bit(uint32_t matrix) { return 1u << matrix; }
template <class... M> constexpr uint32_t bits(M... matrices) { return (bit(matrices) | ...); }
float inner_part(float number) { static const float kDegree = 0.0174532924f, kHalf = 0.5f; return float(cosine(x87(number) * kHalf * kDegree)); } // cosine of half an angle
} // namespace

ShaderState* shader_state() { return guest::ptr<ShaderState>(ref<addr>(original::kDrawState)); }

ShaderState* ShaderState::create() {
    shaders.create();
    pixel_shaders.create();
    ambient = {0.3f, 0.3f, 0.3f, 1};
    round = constants_used = 0;
    pixel_shader = 0xfafafafa;                           // so that the first one is set
    std::memset(unknown_1c90, 0, sizeof unknown_1c90);
    unknown_1c9c[0] = 0;
    std::memset(unknown_484, 0, sizeof unknown_484);
    std::memset(constants, 0, sizeof constants);
    std::memset(unknown_1084, 0, sizeof unknown_1084);
    viewport_size = viewport_scale = {};
    texture_scale[0] = texture_scale[1] = {};
    std::memset(simple_shaders, 0, sizeof simple_shaders);
    ref<ShaderKey>(original::kNoShader) = {~0u, ~0u};
    unknown_1cac = 0;
    identities = 0;
    stale = unsent = ~0u;
    for (Matrix& m : matrices) m = kNoMovement;
    stored = 0;
    forget_shader();
    send_first_constants();
    auto& pool = ref<ClassPool>(original::kStoredShaders);
    pool.kind = 1;                                       // its elements outlive a level
    if (!pool.unused) pool.grow();
    return this;
}
void ShaderState::send_first_constants() {
    set_constant(Halves, {0, 0.5f, 1, 2});
    set_constant(Numbers5, {-0.05f, 0.53125f, 0.1f, 0.01f});
    set_constant(Numbers7, {0, 0.15f, 0.4f, 0.75f});
    set_constant(Ambient, {0.4f, 0.4f, 0.4f, 1});
    static constexpr Vector kDirections[] = {{1, 0, 0.3f, 0}, {0, 1, 0.3f, 0}, {0, 0, 1, 0}};
    const port::Temporary<Vector> from, direction;
    for (uint32_t i = 0; i < 3; ++i) {
        *from = kDirections[i];
        normalize_library(&*direction, &*from);
        constexpr Vector kColour{0.3f, 0.3f, 0.3f, 1};
        set_far_light(i, &*direction, &kColour);
    }
    set_constant(Quarters, {0.25f, 0.5f, 0.75f, 1});
    set_constant(SineA, {-24.9808044f, 60.1458092f, -85.4537888f, 64.9393539f});
    set_constant(SineB, {-19.7392082f, 1, -1, 0.159154937f});
}

// ---- matrices -------------------------------------------------------------------------------------------------------
Matrix* ShaderState::matrix(uint32_t which) {
    if (stale & bit(which)) {
        stale &= ~bit(which);
        switch (which) {
        case InverseWorld: invert_turn(&matrices[InverseWorld], matrices[World]); break;
        case InverseWorldColumns: matrices[InverseWorldColumns] = columns(*matrix(InverseWorld)); break;
        case WorldToScreen: multiply_all(&matrices[WorldToScreen], *matrix(WorldView), matrices[Projection]); break;
        case WorldView: multiply_all(&matrices[WorldView], matrices[World], matrices[View]); break;
        case ViewToScreen: multiply_all(&matrices[ViewToScreen], matrices[View], matrices[Projection]); break;
        case InverseWorldView: invert_turn(&matrices[InverseWorldView], *matrix(WorldView)); break;
        case Sphere: matrices[Sphere] = {{{-0.5f, 0, 0, 0}, {0, -0.5f, 0, 0}, {0, 0, 1, 0}, {0.499f, 0.499f, 0, 1}}}; break;
        default: break;
        }
    }
    return &matrices[which];
}
void ShaderState::set_matrix(const Matrix* m, uint32_t which) {
    if (m) {
        identities &= ~bit(which);
        matrices[which] = *m;
    } else {
        if (identities & bit(which)) return;
        identities |= bit(which);
        matrices[which] = kNoMovement;
    }
    switch (which) {
    case World:
        stale |= bits(InverseWorld, InverseWorldColumns, WorldToScreen, WorldView, InverseWorldView);
        unsent |= bits(World, InverseWorld, InverseWorldColumns, WorldToScreen, WorldView, InverseWorldView);
        break;
    case View:
        stale |= bits(WorldToScreen, WorldView, ViewToScreen, InverseWorldView);
        unsent |= bits(View, WorldToScreen, WorldView, ViewToScreen, InverseWorldView);
        break;
    case Projection:
        stale |= bits(WorldToScreen, ViewToScreen);
        unsent |= bits(Projection, WorldToScreen, ViewToScreen);
        break;
    case InverseWorld: case Texture1: unsent |= bits(InverseWorld, Texture1); break; // they share their constants
    case Sphere: case Texture0: unsent |= bits(Sphere, Texture0); break;
    default: if (which < kMatrices) unsent |= bit(which);
    }
}
void ShaderState::set_transform(Matrix* m, uint32_t type) {
    enum : uint32_t { D3dView = 2, D3dProjection = 3, D3dWorld = 256 };
    device::set_transform(type, m);
    if (type == D3dProjection) { set_matrix(m, Projection); return; }
    if (type != D3dView && type != D3dWorld) return;
    if (m) make_movement(m);
    set_matrix(m, type == D3dView ? View : World);
}
void ShaderState::set_world(Matrix* m) {
    if (m) make_movement(m);
    else m = &ref<Matrix>(original::kNoMovement);
    stale |= bits(InverseWorld, InverseWorldColumns, WorldView, InverseWorldView);
    unsent |= bits(World, InverseWorld, InverseWorldColumns, WorldView, InverseWorldView);
    multiply_all(&matrices[WorldToScreen], *m, *matrix(ViewToScreen));
    matrices[World] = *m;
    device::set_transform(256, m);
    const Matrix sent = columns(matrices[WorldToScreen]);
    set_constants(ToScreen, sent.row, 4);
}
void ShaderState::send_matrices(uint32_t needed) {
    needed &= unsent;
    if (!needed) return;
    const auto send = [this](uint32_t which, uint32_t first) {
        const Matrix sent = columns(*matrix(which));
        set_constants(int32_t(first), sent.row, 4);
    };
    for (uint32_t which = 0; which < kMatrices; ++which) {
        if (!(needed & bit(which))) continue;
        unsent &= ~bit(which);
        switch (which) {
        case World: case WorldView: send(which, ToWorld); break;
        case Camera: {
            const Vector& place = matrix(Camera)->row[3];
            set_constant(CameraPlace, {place.x, place.y, place.z, 0});
            break;
        }
        case Projection: case ViewToScreen: send(which, ViewProjection); break;
        case InverseWorld: case Texture1: send(which, Inverse); break;
        case WorldToScreen: send(which, ToScreen); break;
        case Sphere: case Texture0: send(which, TextureMatrix); break;
        default: break;                                  // nobody reads the others
        }
    }
}

// ---- lights -----------------------------------------------------------------------------------------------------------
void ShaderState::set_far_light(uint32_t n, const Vector* direction, const Vector* colour) {
    const port::Temporary<Vector> turned, from;
    turned->w = port::undefined_number();
    *from = *direction;
    turn_library(&*turned, &*from, matrix(InverseWorld));
    set_constant(Lights + n * 4, *turned);
    set_constant(Lights + n * 4 + 1, *colour);
    light_colours[n] = *colour;
}
namespace {
struct Colour { float r, g, b; };
Colour tinted(const Light* l, const Vector* tint) { return tint ? Colour{l->colour[0] * tint->x, l->colour[1] * tint->y, l->colour[2] * tint->z} : Colour{l->colour[0], l->colour[1], l->colour[2]}; }
Vector shining(const Light* l, const Vector* tint) {
    const Colour c = tinted(l, tint);
    return {l->strength * c.r, l->strength * c.g, l->strength * c.b, l->colour[3]};
}
Vector raw_colour(const Light* l) { return {l->colour[0], l->colour[1], l->colour[2], l->colour[3]}; }
// The place of a light, seen from the object that is drawn. w is what the library leaves of it.
Vector seen_from_object(ShaderState* s, const Light* l, float w) {
    const TemporaryMatrix turn;
    const port::Temporary<Vector> from, to;
    *turn = *s->matrix(ShaderState::InverseWorld);
    const Vector& back = (*turn).row[3];
    *from = {back.x + l->place.x, back.y + l->place.y, back.z + l->place.z, back.w + w};
    *to = {l->place.x, l->place.y, l->place.z, w};
    (*turn).row[3] = {0, 0, 0, 1};
    transform_library(&*to, &*from, &*turn);
    return *to;
}
} // namespace
void ShaderState::set_point_light(const Light* l, const Vector* tint, uint32_t n) {
    float full = (1.0f - l->falloff()) * l->radius;        // so far it shines with its whole strength
    if (full < 0.001f) full = 0.001f;
    Vector colour = shining(l, tint);
    if (l->flags & Light::Negative) colour = {0.0f - colour.x, 0.0f - colour.y, 0.0f - colour.z, colour.w};
    const Vector numbers{0.01f, 5.0f / full, 5.0f / (full * full), l->radius - full};
    set_constant(Lights + n * 4 + 1, colour);
    const Vector place = seen_from_object(this, l, 0);
    set_constant(Lights + n * 4 + 2, place);
    set_constant(Lights + n * 4 + 3, numbers);
    light_colours[n] = raw_colour(l);
}
void ShaderState::set_spot_light(const Vector* tint, uint32_t n, const Light* l) {
    const Vector colour = shining(l, tint);
    const Vector numbers{0.05f, 9.99999975e-06f / l->radius, 1.49999996e-05f / (l->radius * l->radius), inner_part(l->inner_angle())};
    const port::Temporary<Vector> direction, turned;
    *direction = l->direction;
    turn_library(&*turned, &*direction, matrix(InverseWorld));
    turned->w = inner_part(l->outer_angle());
    set_constant(Lights + n * 4, *turned);
    set_constant(Lights + n * 4 + 1, colour);
    set_constant(Lights + n * 4 + 2, seen_from_object(this, l, 1));
    set_constant(Lights + n * 4 + 3, numbers);
    light_colours[n] = raw_colour(l);
}
void ShaderState::set_ambient(const Light* l, const Vector* tint, float alpha) {
    if (l) {
        const Colour c = tinted(l, tint);
        ambient = {c.r * l->strength, c.g * l->strength, c.b * l->strength, alpha};
    } else ambient.w = alpha;
    set_constant(Ambient, ambient);
}
ShaderKey* ShaderState::set_lights(const Vector* tint, ShaderKey* to, uint32_t kind, uint32_t vertices, const Ptr<Light>* lights, int32_t count) {
    enum Type : uint32_t { Far = 1, Point = 2, Spot = 3 };
    uint32_t n = 0;
    bool has_ambient = false;
    const auto note = [&](Type type) {
        if (n < 4) vertices = (vertices & ~(ShaderKey::FirstLight << n * 2)) | (type * (ShaderKey::FirstLight / 3) << n * 2);
    };
    for (int32_t i = 0; i < count && lights[i]; ++i) {
        const Light* const l = lights[i].get();
        if (n > 3 && l->kind != Light::Everywhere1) continue;
        switch (l->kind) {
        case Light::Everywhere: {
            note(Far);
            const Vector direction{l->direction.x, l->direction.y, l->direction.z, 0}, colour = shining(l, tint);
            set_far_light(n++, &direction, &colour);
            break;
        }
        case Light::Everywhere1:
            set_ambient(l, tint, 1);
            has_ambient = true;
            break;
        case Light::Limited:
            note(Point);
            set_point_light(l, tint, n++);
            break;
        case Light::Spot: case Light::Spot4:
            note(Spot);
            set_spot_light(tint, n++, l);
            break;
        default: break;
        }
    }
    if (!has_ambient) {
        const Vector& black = ref<Vector>(original::kBlack);
        set_constant(Ambient, black);
        ambient = black;
    }
    to->vertices = vertices ^ ((n << 19 ^ vertices) & ShaderKey::LightCount);
    to->kind = kind;
    return to;
}

// ---- other constants --------------------------------------------------------------------------------------------------
void ShaderState::set_constants(int32_t first, const Vector* v, uint32_t count) {
    if (first >= 0) device::set_vertex_constants(uint32_t(first), v, count);
    std::memmove(constants + first, v, count * sizeof(Vector));
}
void ShaderState::send_all_constants() { device::set_vertex_constants(0, constants, std::size(constants)); }
void ShaderState::use_texture_scale(uint8_t texture, uint32_t is_one) {
    if (texture == 0xff) {
        for (uint32_t& one : scale_is_one) one = 1;
        return;
    }
    if (is_one || scale_is_one[texture]) {
        Vector& scale = texture_scale[texture / 2];
        if (texture % 2) scale.z = scale.w = 1;
        else scale.x = scale.y = 1;
        set_constants(TextureScale + texture / 2, &scale, 1);
    }
    scale_is_one[texture] = is_one;
}
void ShaderState::set_depth_range(float near, float far) { set_constant(DepthRange, {near, far, 1.0f / near, 1.0f / far}); }
void ShaderState::set_fog(float v) {
    const float unset = port::undefined_number();
    set_constant(Fog, {v, unset, unset, unset});
}
void ShaderState::set_diffuse(const uint8_t* rgba) {
    static const float kPart = 0.00392156886f;
    const auto part = [&](uint32_t i) { return float(rgba[i]) * kPart; };
    set_constant(Diffuse, rgba[3] ? Vector{part(0), part(1), part(2), part(3)} : Vector{1, 1, 1, 1});
}
void ShaderState::set_screen_size(float z, float w) {
    const auto& size = ref<uint32_t[2]>(original::kScreenSize);
    set_constant(Screen, {float(1.0f / unsigned_number(size[0])), float(1.0f / unsigned_number(size[1])), z, w});
}
void ShaderState::set_soft_range(float near, float far) { set_constant(Screen, {near, 1.0f / (far - near), 0, 1}); }
void ShaderState::set_numbers_77(float x, float y) { set_constant(Numbers77, {x, y, 1, 1}); }
void ShaderState::send_viewport() {
    const device::Viewport view = device::viewport();
    static const float kHalf = 0.5f, kMiddle = 0.53125f, kMinusHalf = -0.5f;
    const x87 width = unsigned_number(view.width), height = unsigned_number(view.height);
    const auto send = [this](Vector* kept, uint32_t n, const Vector& v) {
        if (kept->x == v.x && kept->y == v.y && kept->z == v.z && kept->w == v.w) return;
        *kept = v;
        set_constant(n, v);
    };
    const float middle = float(width * kHalf + kMiddle);
    send(&viewport_size, ViewportSize, {middle, float(kHalf * height + kMiddle), 0, 0});
    send(&viewport_scale, ViewportScale, {middle, float(height * kMinusHalf), 200, 0});
}
namespace { const float kFullTurn = 6.28318548f; }
void ShaderState::set_wave(float phase, float length, float height, float steepness, float a, float b, float c) {
    set_constant(Wave, {phase, length, height, steepness});
    set_constant(WaveOffsets, {a, b, c, kFullTurn / length});
}
void ShaderState::set_wave_of(uint32_t n, float phase, float length, float height, float steepness, float x, float y) {
    set_constant(Wave + n, {phase, length, height, steepness});
    set_constant(WaveSecond + n, {x, 0, y, kFullTurn / length});
}
void ShaderState::set_waves(const Vector* first, float b, float c, float d, float e, int32_t count, float g, const Vector* offsets, const float* widths, const Vector* third, float k, float l, float m, float n, float o) {
    const float unset = port::undefined_number();
    const port::Temporary<std::array<Vector, 8>> rows;
    for (Vector& row : *rows) row = {unset, unset, unset, unset};
    for (int32_t i = 0; i < count; ++i) (*rows)[size_t(i)].x = widths[i];
    (*rows)[0].w = d;
    set_constant(Wave, {first->x, first->y, first->z, c});
    set_constant(WaveB, {m, g, k, e});
    set_constant(WaveC, *third);
    set_constant(WaveD, {n, o, l, b});
    if (!count) { set_constant(TextureMatrix, (*rows)[0]); return; }
    set_constants(WaveOffsets, offsets, uint32_t(count));
    set_constants(TextureMatrix, rows->data(), uint32_t(count));
}
} // namespace xmn::zge
