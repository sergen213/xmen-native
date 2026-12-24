#include "check.h"
#include <cstddef>
#include <random>

using namespace xmn::shader;
using namespace xmn::shader::test;

namespace {
Vec4 all(float v) { return {v, v, v, v}; }
Vec4 rgba(float r, float g, float b, float a) { return {r, g, b, a}; }
void identity(float (&m)[16]) {
    for (int n = 0; n < 16; ++n) m[n] = n % 5 == 0 ? 1.f : 0.f;
}
void set(float (&to)[4], const Vec4& v) { std::copy_n(v.data(), 4, to); }

struct Scene {
    std::array<Vec4, 16> in{};
    FixedVertex state{};
    DrawParams draw;
    Scene() {
        for (auto* m : {&state.world_view[0], &state.world_view[1], &state.world_view[2], &state.world_view[3], &state.projection, &state.view}) identity(*m);
        for (auto& m : state.texture) identity(m);
        state.point_size = 1, state.point_max = 64;
        in[InPosition] = {1, 2, 4, 1};
        in[InNormal] = {0, 0, -1, 0};
        in[InColor0] = {0.2f, 0.4f, 0.6f, 0.8f}, in[InColor1] = {0.5f, 0.3f, 0.1f, 0.7f};
        in[InTexCoord0] = {0.25f, 0.5f, 0, 1}, in[InTexCoord0 + 1] = {2, 3, 4, 1};
        draw.viewport[2] = 640, draw.viewport[3] = 480;
    }
};
class FixedVertexStage : public Numeric {
protected:
    VertexResult run(const FixedVertexKey& key, const Scene& s) {
        VertexResult r;
        const Result t = fixed_vertex(key);
        EXPECT_TRUE(t.ok) << t.error;
        Bindings b;
        b.set(4, s.draw), b.set(5, s.state);
        std::string error;
        EXPECT_TRUE(run_vertex(t.text, s.in, b, r, error, key.clip_planes)) << error;
        EXPECT_TRUE(to_spirv(t.text, {}, error)) << error;
        return r;
    }
};
} // namespace

// The C++ mirrors must agree with what the compiler makes of the blocks.
TEST_F(FixedVertexStage, BlockLayout) {
    FixedVertexKey k;
    k.lighting = k.has_normal = k.specular = true, k.light_count = 1, k.light_types[0] = 2;
    const std::string text = fixed_vertex(k).text;
    std::string error;
    int size = 0;
    auto o = uniform_offsets(text, "FixedVertex", size, error);
    EXPECT_EQ(size, int(sizeof(FixedVertex))) << error;
    const std::pair<const char*, size_t> fixed[] = {
        {"world_view[0]", offsetof(FixedVertex, world_view)}, {"projection", offsetof(FixedVertex, projection)}, {"view", offsetof(FixedVertex, view)},
        {"texture_transform[0]", offsetof(FixedVertex, texture)}, {"ambient", offsetof(FixedVertex, ambient)}, {"material_emissive", offsetof(FixedVertex, material_emissive)},
        {"material_power", offsetof(FixedVertex, material_power)}, {"point_max", offsetof(FixedVertex, point_max)}, {"point_scale", offsetof(FixedVertex, point_scale)},
        {"fog", offsetof(FixedVertex, fog)}, {"lights[0].diffuse", offsetof(FixedVertex, lights)}, {"lights[0].cone", offsetof(FixedVertex, lights) + offsetof(FixedVertex::Light, cone)},
        {"lights[1].diffuse", offsetof(FixedVertex, lights) + sizeof(FixedVertex::Light)}};
    for (const auto& [name, offset] : fixed) {
        ASSERT_TRUE(o.contains(std::string("FixedVertex.") + name)) << name;
        EXPECT_EQ(o[std::string("FixedVertex.") + name], int(offset)) << name;
    }
    o = uniform_offsets(text, "DrawParams", size, error);
    EXPECT_EQ(size, int(sizeof(DrawParams)));
    const std::pair<const char*, size_t> draw[] = {
        {"alpha_func", offsetof(DrawParams, alpha_func)}, {"fog_mode", offsetof(DrawParams, fog_mode)}, {"fog_density", offsetof(DrawParams, fog_density)}, {"clip_mask", offsetof(DrawParams, clip_mask)},
        {"fog_color", offsetof(DrawParams, fog_color)}, {"texture_factor", offsetof(DrawParams, texture_factor)}, {"bump_matrix[0]", offsetof(DrawParams, bump_matrix)},
        {"bump_luminance[0]", offsetof(DrawParams, bump_luminance)}, {"stage_constant[0]", offsetof(DrawParams, stage_constant)}, {"clip_plane[0]", offsetof(DrawParams, clip_plane)},
        {"viewport", offsetof(DrawParams, viewport)}, {"viewport_depth", offsetof(DrawParams, viewport_depth)}};
    for (const auto& [name, offset] : draw) EXPECT_EQ(o[std::string("DrawParams.") + name], int(offset)) << name;
}

TEST_F(FixedVertexStage, Transform) {
    Scene s;
    // Row vectors: translation is in the fourth row
    s.state.world_view[0][12] = 10, s.state.world_view[0][13] = 20, s.state.world_view[0][14] = 30;
    s.state.projection[0] = 2, s.state.projection[10] = 0.5f, s.state.projection[11] = 1, s.state.projection[14] = -1, s.state.projection[15] = 0;
    VertexResult r = run({.has_color0 = true, .has_color1 = true}, s);
    EXPECT_TRUE(close(r.position, {22, 22, 34 * 0.5f - 1, 34}));
    EXPECT_TRUE(close(r.color[0], s.in[InColor0]));
    EXPECT_TRUE(close(r.color[1], s.in[InColor1]));
    EXPECT_FLOAT_EQ(r.depth, 34);
    EXPECT_FLOAT_EQ(r.fog, 0.7f); // no fog mode: alpha of the specular colour
    r = run({}, s);
    EXPECT_TRUE(close(r.color[0], all(1)));
    EXPECT_TRUE(close(r.color[1], all(0)));
    EXPECT_FLOAT_EQ(r.fog, 1);
}

TEST_F(FixedVertexStage, Pretransformed) {
    Scene s;
    s.draw.viewport[0] = 100, s.draw.viewport[1] = 50, s.draw.viewport[2] = 200, s.draw.viewport[3] = 100;
    s.draw.viewport_depth[0] = 0.2f, s.draw.viewport_depth[1] = 0.8f;
    s.in[InPosition] = {150, 75, 0.35f, 0.5f}; // a quarter into the viewport, w = 2
    s.in[InTexCoord0] = {1, 2, 3, 4};
    FixedVertexKey k{.pretransformed = true, .texcoord_count = 1, .texcoord_sizes = 2};
    k.texcoord_transform[0] = 3 | 0x80;
    const VertexResult r = run(k, s);
    EXPECT_TRUE(close(r.position, {-1, 1, 0.5f, 2}));
    EXPECT_TRUE(close(r.texcoord[0], {1, 2, 3, 3})); // no matrix, but the divisor is in w
}

TEST_F(FixedVertexStage, Blending) {
    Scene s;
    s.state.world_view[1][12] = 8, s.state.world_view[2][13] = 8, s.state.world_view[3][14] = 8;
    s.in[InBlendWeight] = {0.25f, 0.5f, 0, 0}, s.in[InBlendIndices] = {3, 1, 2, 0};
    EXPECT_TRUE(close(run({.vertex_blend = 1}, s).position, {1 + 0.75f * 8, 2, 4, 1}));
    EXPECT_TRUE(close(run({.vertex_blend = 2}, s).position, {1 + 0.5f * 8, 2 + 0.25f * 8, 4, 1}));
    EXPECT_TRUE(close(run({.vertex_blend = 2, .indexed_blend = true}, s).position, {1 + 0.5f * 8, 2 + 0.25f * 8, 4 + 0.25f * 8, 1}));
    EXPECT_TRUE(close(run({.vertex_blend = 255, .indexed_blend = true}, s).position, {1, 2, 12, 1}));
    EXPECT_TRUE(close(run({.vertex_blend = 255}, s).position, {1, 2, 4, 1}));
}

TEST_F(FixedVertexStage, DirectionalLight) {
    Scene s;
    auto& l = s.state.lights[0];
    const float c = std::sqrt(0.5f);
    set(l.direction, {0, c, c, 0}); // light travels up and away from the viewer: N.L = c
    set(l.diffuse, {0.8f, 0.6f, 0.4f, 1}), set(l.ambient, {0.1f, 0.1f, 0.2f, 0}), set(l.specular, {1, 0.5f, 0.25f, 0.5f});
    set(s.state.ambient, {0.2f, 0.1f, 0, 0});
    set(s.state.material_diffuse, {0.5f, 0.5f, 1, 0.9f}), set(s.state.material_ambient, {1, 0.5f, 0.5f, 0}), set(s.state.material_emissive, {0.05f, 0, 0.1f, 0});
    set(s.state.material_specular, {0.5f, 1, 1, 1});
    s.state.material_power = 4;
    FixedVertexKey k{.has_normal = true, .has_color0 = true, .has_color1 = true, .lighting = true, .specular = true, .light_count = 1};
    k.light_types[0] = 3;
    VertexResult r = run(k, s);
    EXPECT_TRUE(close(r.color[0], {0.05f + 0.3f + 0.4f * c, 0.5f * 0.2f + 0.3f * c, 0.1f + 0.5f * 0.2f + 0.4f * c, 0.9f}));
    // The viewer is at infinity: H = normalize(L + (0, 0, -1)), N.H = cos(22.5 degrees)
    float shine = std::pow(std::cos(float(M_PI) / 8), 4.f);
    EXPECT_TRUE(close(r.color[1], {0.5f * shine, 0.5f * shine, 0.25f * shine, 0.5f * shine}));
    k.local_viewer = true;
    r = run(k, s);
    const float n = std::sqrt(21.f), h[3] = {-1 / n, -c - 2 / n, -c - 4 / n}; // position (1, 2, 4)
    shine = std::pow(-h[2] / std::sqrt(h[0] * h[0] + h[1] * h[1] + h[2] * h[2]), 4.f);
    EXPECT_TRUE(close(r.color[1], {0.5f * shine, 0.5f * shine, 0.25f * shine, 0.5f * shine}));
    // Material colours from the vertex
    k.diffuse_source = 1, k.ambient_source = 2, k.specular = false;
    r = run(k, s);
    EXPECT_TRUE(close(r.color[0], {0.05f + 0.5f * 0.3f + 0.2f * 0.8f * c, 0.3f * 0.2f + 0.4f * 0.6f * c, 0.1f + 0.1f * 0.2f + 0.6f * 0.4f * c, 0.8f}));
    EXPECT_TRUE(close(r.color[1], all(0)));
    k.has_color0 = false; // then the material counts
    EXPECT_NEAR(run(k, s).color[0][3], 0.9f, 1e-5f);
    // From behind only the ambient light is left
    s.in[InNormal] = {0, 0, 1, 0};
    k.diffuse_source = k.ambient_source = 0;
    EXPECT_TRUE(close(run(k, s).color[0], {0.35f, 0.1f, 0.2f, 0.9f}));
}

TEST_F(FixedVertexStage, PointAndSpotLight) {
    Scene s;
    auto& l = s.state.lights[1];
    set(l.position, {1, 2, 2, 10}); // 2 in front of the vertex, range 10
    set(l.diffuse, all(1)), set(l.ambient, all(0.5f)), set(l.attenuation, {1, 0.5f, 0.25f, 0});
    set(s.state.material_diffuse, {1, 0.5f, 0.25f, 1}), set(s.state.material_ambient, {0, 0, 1, 0});
    FixedVertexKey k{.has_normal = true, .lighting = true, .light_count = 2};
    k.light_types[0] = 3, k.light_types[1] = 1;
    const float a = 1 / (1 + 1 + 1.f);
    EXPECT_TRUE(close(run(k, s).color[0], {a, 0.5f * a, 0.25f * a + 0.5f * a, 1}));
    l.position[3] = 1.9f;
    EXPECT_TRUE(close(run(k, s).color[0], {0, 0, 0, 1}));
    l.position[3] = 10;
    k.light_types[1] = 2;
    const float rho = std::cos(0.3f);
    set(l.direction, {std::sin(0.3f), 0, rho, 2}); // falloff 2
    set(l.cone, {std::cos(0.2f), std::cos(0.5f), 0, 0});
    const float f = std::pow((rho - std::cos(0.5f)) / (std::cos(0.2f) - std::cos(0.5f)), 2.f) * a;
    EXPECT_TRUE(close(run(k, s).color[0], {f, 0.5f * f, 0.75f * f, 1}));
    set(l.cone, {std::cos(0.35f), std::cos(0.5f), 0, 0});
    EXPECT_NEAR(run(k, s).color[0][0], a, 1e-5f);
    set(l.cone, {std::cos(0.1f), std::cos(0.2f), 0, 0});
    EXPECT_NEAR(run(k, s).color[0][0], 0, 1e-6f);
}

// Normals go through the inverse transpose, also with unequal scales.
TEST_F(FixedVertexStage, Normals) {
    Scene s;
    s.state.world_view[0][0] = 2, s.state.world_view[0][5] = 4, s.state.world_view[0][10] = 0.5f;
    s.in[InNormal] = {0.6f, 0, -0.8f, 0};
    FixedVertexKey k{.has_normal = true, .texcoord_count = 0};
    k.texcoord_index[2] = 1 << 4;
    EXPECT_TRUE(close(run(k, s).texcoord[2], {0.3f, 0, -1.6f, 1}));
    k.normalize_normals = true;
    const float l = std::sqrt(0.09f + 2.56f);
    EXPECT_TRUE(close(run(k, s).texcoord[2], {0.3f / l, 0, -1.6f / l, 1}));
}

TEST_F(FixedVertexStage, TextureCoordinates) {
    Scene s;
    auto& m = s.state.texture;
    for (int n = 0; n < 8; ++n) m[n][0] = 2, m[n][8] = 0.1f, m[n][9] = 0.2f, m[n][12] = 100;
    FixedVertexKey k{.has_normal = true, .texcoord_count = 2, .texcoord_sizes = 1 | 2 << 2};
    k.texcoord_index = {0, 0, 1, 1, 2 << 4, 3 << 4, 4 << 4, 7};
    k.texcoord_transform = {0, 2, 0, 3 | 0x80, 2, 0, 0, 0};
    const VertexResult r = run(k, s);
    EXPECT_TRUE(close(r.texcoord[0], {0.25f, 0.5f, 0, 1}));
    EXPECT_NEAR(r.texcoord[1][0], 0.6f, 1e-5f); // two components: the third is 1, so row 3 moves
    EXPECT_NEAR(r.texcoord[1][1], 0.7f, 1e-5f);
    EXPECT_TRUE(close(r.texcoord[2], {2, 3, 4, 1}));
    EXPECT_TRUE(close(r.texcoord[3], {4 + 0.4f + 100, 3.8f, 4, 4})); // three components: row 4 moves; divides by the third
    EXPECT_NEAR(r.texcoord[4][0], 2 + 0.4f + 100, 1e-4f); // position in view space
    const float n = std::sqrt(21.f);
    EXPECT_TRUE(close(r.texcoord[5], {1 / n, 2 / n, -4 / n, 1})); // reflected at (0, 0, -1)
    const float f = 2 * std::sqrt(5 / 21.f + (4 / n + 1) * (4 / n + 1));
    EXPECT_TRUE(close(r.texcoord[6], {1 / n / f + 0.5f, 2 / n / f + 0.5f, 0, 1}));
    EXPECT_TRUE(close(r.texcoord[7], {0, 0, 0, 1})); // set 7 does not exist
}

TEST_F(FixedVertexStage, FogPointsClip) {
    Scene s;
    set(s.state.fog, {2, 10, 0.5f, 0});
    EXPECT_NEAR(run({.fog_mode = 3}, s).fog, 0.75f, 1e-5f);
    EXPECT_NEAR(run({.fog_mode = 3, .range_fog = true}, s).fog, (10 - std::sqrt(21.f)) / 8, 1e-5f);
    EXPECT_NEAR(run({.fog_mode = 1}, s).fog, std::exp(-2.f), 1e-5f);
    EXPECT_NEAR(run({.fog_mode = 2}, s).fog, std::exp(-4.f), 1e-5f);
    s.state.point_size = 5, s.state.point_min = 2, s.state.point_max = 60, s.draw.viewport_depth[2] = 2;
    s.in[InPointSize] = {100, 0, 0, 0};
    EXPECT_NEAR(run({}, s).point_size, 10, 1e-5f);
    EXPECT_NEAR(run({.has_point_size = true}, s).point_size, 120, 1e-4f);
    set(s.state.point_scale, {0, 0, 4, 1}); // 480 * 5 / sqrt(4 * 21), limited to 60 below
    s.state.point_max = 1000;
    EXPECT_NEAR(run({}, s).point_size, 2 * 480 * 5 / std::sqrt(84.f), 0.01f);
    s.draw.clip_mask = 2;
    set(s.draw.clip_plane[1], {0, 0, 1, -10});
    const VertexResult r = run({.clip_planes = true}, s);
    EXPECT_FLOAT_EQ(r.clip[0], 1);
    EXPECT_FLOAT_EQ(r.clip[1], -6);
}

// ---- pixel ------------------------------------------------------------------------------------------
namespace {
constexpr Vec4 D{0.2f, 0.4f, 0.6f, 0.8f}, S{0.5f, 0.3f, 0.1f, 0.7f}, T{0.75f, 0.25f, 0.5f, 0.6f}, F{0.9f, 0.1f, 0.3f, 0.4f}, K{0.15f, 0.35f, 0.55f, 0.95f};
enum : uint8_t { DIFFUSE, CURRENT, TEXTURE, TFACTOR, SPECULAR, TEMP, CONSTANT, COMPLEMENT = 16, ALPHA = 32 };
struct PixelScene {
    PixelInput in;
    DrawParams draw;
    std::map<unsigned, Texture> textures;
    PixelScene() {
        in.varyings[0] = D, in.varyings[1] = S, in.varyings[10] = {1, 1, 0, 0};
        for (int n = 0; n < 8; ++n) in.varyings[2 + n] = {0.5f, 0.1f, 0.3f, 2}, textures[n] = {Texture::Constant, 0, T};
        std::copy_n(F.data(), 4, draw.texture_factor), std::copy_n(K.data(), 4, draw.stage_constant[0]);
    }
};
class FixedPixelStage : public Numeric {
protected:
    PixelResult run(const FixedPixelKey& key, const PixelScene& s = {}) {
        PixelResult r;
        const Result t = fixed_pixel(key);
        EXPECT_TRUE(t.ok) << t.error;
        Bindings b;
        b.set(4, s.draw), b.textures = s.textures;
        std::string error;
        EXPECT_TRUE(run_pixel(t.text, s.in, b, r, error)) << error;
        EXPECT_TRUE(to_spirv({}, t.text, error)) << error;
        return r;
    }
};
FixedStage stage(uint8_t op, uint8_t a1, uint8_t a2, uint8_t a0 = CURRENT) {
    return {.color_op = op, .color_arg1 = a1, .color_arg2 = a2, .color_arg0 = a0, .alpha_op = op, .alpha_arg1 = a1, .alpha_arg2 = a2, .alpha_arg0 = a0, .texture_bound = true};
}
} // namespace

// Every D3DTEXTUREOP for colour and alpha against the formula of the reference pages.
TEST_F(FixedPixelStage, Operations) {
    auto want = [](int op, float x, float y, float z, float xa, float previous) {
        switch (op) {
        case 2: return x;
        case 3: return y;
        case 4: return x * y;
        case 5: return x * y * 2;
        case 6: return x * y * 4;
        case 7: return x + y;
        case 8: return x + y - 0.5f;
        case 9: return (x + y - 0.5f) * 2;
        case 10: return x - y;
        case 11: return x + y - x * y;
        case 12: return x * D[3] + y * (1 - D[3]);
        case 13: return x * T[3] + y * (1 - T[3]);
        case 14: return x * F[3] + y * (1 - F[3]);
        case 15: return x + y * (1 - T[3]);
        case 16: return x * D[3] + y * (1 - D[3]);
        case 18: return x + xa * y;
        case 19: return x * y + xa;
        case 20: return (1 - xa) * y + x;
        case 21: return (1 - x) * y + xa;
        case 25: return z + x * y;
        case 26: return z * x + (1 - z) * y;
        default: return previous;
        }
    };
    for (uint8_t op = 2; op <= 26; ++op) {
        if (op == 17 || op == 22 || op == 23 || op == 24) continue;
        FixedPixelKey k;
        k.stages[0] = stage(op, TEXTURE, SPECULAR, TFACTOR);
        const Vec4 got = run(k).color[0];
        for (int n = 0; n < 4; ++n) EXPECT_NEAR(got[n], std::clamp(want(op, T[n], S[n], F[n], T[3], D[n]), 0.f, 1.f), 2e-5f) << "operation " << int(op) << " component " << n;
    }
    FixedPixelKey k;
    k.stages[0] = stage(24, TEXTURE, SPECULAR);
    const float dot = 4 * ((T[0] - .5f) * (S[0] - .5f) + (T[1] - .5f) * (S[1] - .5f) + (T[2] - .5f) * (S[2] - .5f));
    EXPECT_TRUE(close(run(k).color[0], all(std::clamp(dot, 0.f, 1.f)))); // also in alpha
}

TEST_F(FixedPixelStage, Arguments) {
    const std::pair<uint8_t, Vec4> cases[] = {
        {DIFFUSE, D}, {CURRENT, D}, {TEXTURE, T}, {TFACTOR, F}, {SPECULAR, S}, {TEMP, all(0)}, {CONSTANT, K},
        {TEXTURE | COMPLEMENT, rgba(1 - T[0], 1 - T[1], 1 - T[2], 1 - T[3])}, {TFACTOR | ALPHA, all(F[3])}, {SPECULAR | ALPHA | COMPLEMENT, all(1 - S[3])}};
    for (const auto& [argument, value] : cases) {
        FixedPixelKey k;
        k.stages[0] = stage(2, argument, CURRENT);
        EXPECT_TRUE(close(run(k).color[0], value)) << int(argument);
    }
    FixedPixelKey k;
    EXPECT_TRUE(close(run(k).color[0], D)); // no stage: the diffuse colour
    k.specular = true;
    EXPECT_TRUE(close(run(k).color[0], {0.7f, 0.7f, 0.7f, 0.8f}));
    k.stages[0] = stage(4, TEXTURE, DIFFUSE);
    k.stages[0].texture_bound = false; // reads opaque black
    EXPECT_TRUE(close(run(k).color[0], {S[0], S[1], S[2], D[3]}));
}

TEST_F(FixedPixelStage, Stages) {
    FixedPixelKey k;
    // Separate operations, the TEMP register, and a third stage that uses both
    k.stages[0] = {.color_op = 4, .color_arg1 = TEXTURE, .color_arg2 = DIFFUSE, .alpha_op = 2, .alpha_arg1 = TFACTOR, .texture_bound = true};
    k.stages[1] = stage(2, SPECULAR, CURRENT);
    k.stages[1].result_temp = true;
    k.stages[2] = stage(7, CURRENT, TEMP);
    k.stages[3].color_op = 1;
    k.stages[4] = stage(2, TFACTOR, CURRENT); // behind the end of the list
    EXPECT_TRUE(close(run(k).color[0], {T[0] * D[0] + S[0], T[1] * D[1] + S[1], T[2] * D[2] + S[2], 1}));
    k = {};
    k.stages[0] = {.color_op = 4, .color_arg1 = TEXTURE, .color_arg2 = DIFFUSE, .alpha_op = 1, .texture_bound = true};
    EXPECT_NEAR(run(k).color[0][3], D[3], 1e-5f); // alpha disabled: stays
    EXPECT_EQ(fixed_pixel(k).info.samplers, 1);
}

TEST_F(FixedPixelStage, Coordinates) {
    PixelScene s;
    s.textures[0] = {Texture::Coordinates, 0, {}};
    FixedPixelKey k;
    k.stages[0] = stage(2, TEXTURE, CURRENT);
    EXPECT_TRUE(close(run(k, s).color[0], {0.5f, 0.1f, 0.25f, 0.75f}));
    k.common.projected = 1;
    EXPECT_TRUE(close(run(k, s).color[0], {0.25f, 0.05f, 0.25f, 0.75f}));
    s.textures[0].dims = 2, k.common.dims = 2;
    EXPECT_TRUE(close(run(k, s).color[0], {0.25f, 0.05f, 0.15f, 0.75f}));

    s = {}, k = {};
    s.textures[3] = {Texture::Coordinates, 0, {}}, s.in.point = k.common.point_sprite = true;
    for (int n = 0; n < 4; ++n) k.stages[n] = stage(2, n == 3 ? TEXTURE : DIFFUSE, CURRENT);
    EXPECT_TRUE(close(run(k, s).color[0], {0.375f, 0.625f, 0.25f, 0.75f}));

    // Bump mapping: the texel of stage 0 moves the coordinates of stage 1
    s = {}, k = {};
    s.textures[1] = {Texture::Coordinates, 0, {}};
    const float m[4] = {0.1f, 0.2f, -0.05f, 0.15f};
    std::copy_n(m, 4, s.draw.bump_matrix[0]);
    s.draw.bump_luminance[0][0] = 0.5f, s.draw.bump_luminance[0][1] = 0.25f;
    k.stages[0] = stage(22, TEXTURE, CURRENT), k.stages[1] = stage(2, TEXTURE, CURRENT);
    const float u = 0.5f + m[0] * T[0] + m[2] * T[1], v = 0.1f + m[1] * T[0] + m[3] * T[1], l = 0.5f * T[2] + 0.25f;
    EXPECT_TRUE(close(run(k, s).color[0], {u, v, 0.25f, 0.75f}));
    k.stages[0].color_op = 23;
    EXPECT_TRUE(close(run(k, s).color[0], {u * l, v * l, 0.25f * l, 0.75f * l}));

    s = {}, k = {};
    s.textures[0] = {Texture::Depth, 0, {0.25f}};
    k.stages[0] = stage(2, TEXTURE, CURRENT), k.common.shadow = 1;
    EXPECT_TRUE(close(run(k, s).color[0], all(0))); // 0.3 is behind 0.25
    k.common.projected = 1;
    EXPECT_TRUE(close(run(k, s).color[0], all(1))); // 0.15
}

// Specular is added before fog; the alpha test sees the alpha of the stages.
TEST_F(FixedPixelStage, OrderOfFogAndSpecular) {
    PixelScene s;
    s.draw.fog_enable = 1, s.in.varyings[10][0] = 0.5f;
    s.draw.fog_color[2] = 1;
    FixedPixelKey k;
    k.specular = k.common.alpha_test = true;
    s.draw.alpha_func = 5, s.draw.alpha_ref = 0.7f;
    PixelResult r = run(k, s);
    EXPECT_TRUE(r.drawn);
    EXPECT_TRUE(close(r.color[0], {0.35f, 0.35f, 0.85f, 0.8f}));
    s.draw.alpha_ref = 0.8f;
    EXPECT_FALSE(run(k, s).drawn);
}

TEST_F(FixedPixelStage, Epilogue) {
    const std::string text = inject_epilogue(fixed_pixel({}).text, "layout(location = 1) out vec4 xmn_normal_depth;\n", "    xmn_normal_depth = vec4(0.25, 0.5, oC0.b, 1.0);\n");
    PixelResult r;
    std::string error;
    Bindings b;
    b.set(4, DrawParams{});
    ASSERT_TRUE(run_pixel(text, PixelScene().in, b, r, error)) << error;
    EXPECT_TRUE(close(r.color[1], {0.25f, 0.5f, D[2], 1}));
    EXPECT_EQ(inject_epilogue("no shader", "a", "b"), "no shader");
}

// Any combination of render states gives code that compiles and fits the other stage.
TEST(Fixed, RandomKeysCompile) {
    std::mt19937 random(5);
    auto pick = [&](unsigned n) { return static_cast<uint8_t>(random() % n); };
    std::string error;
    for (int round = 0; round < 250; ++round) {
        const uint32_t bits = random();
        FixedVertexKey v{.pretransformed = round % 8 == 0, .has_normal = bool(bits & 2), .has_color0 = bool(bits & 4), .has_color1 = bool(bits & 8), .has_point_size = bool(bits & 16), .lighting = bool(bits & 32),
                         .normalize_normals = bool(bits & 64), .local_viewer = bool(bits & 128), .specular = bool(bits & 256), .diffuse_source = pick(3), .specular_source = pick(3), .ambient_source = pick(3),
                         .emissive_source = pick(3), .vertex_blend = bits & 512 ? pick(4) : uint8_t(0), .indexed_blend = bool(bits & 1024), .fog_mode = pick(4), .range_fog = bool(bits & 2048), .texcoord_count = pick(9),
                         .texcoord_sizes = static_cast<uint16_t>(random()), .light_count = pick(9), .flat = bool(bits & 4096), .clip_planes = bool(bits & 8192)};
        FixedPixelKey p;
        for (int n = 0; n < 8; ++n) {
            v.texcoord_index[n] = static_cast<uint8_t>(pick(8) | pick(5) << 4), v.texcoord_transform[n] = static_cast<uint8_t>(pick(5) | (random() & 0x80)), v.light_types[n] = static_cast<uint8_t>(1 + pick(3));
            auto argument = [&] { return static_cast<uint8_t>(pick(7) | (random() & 0x30)); };
            p.stages[n] = {.color_op = static_cast<uint8_t>(2 + pick(n < 3 ? 25 : 12)), .color_arg1 = argument(), .color_arg2 = argument(), .color_arg0 = argument(), .alpha_op = static_cast<uint8_t>(1 + pick(26)),
                           .alpha_arg1 = argument(), .alpha_arg2 = argument(), .alpha_arg0 = argument(), .result_temp = pick(4) == 0, .texture_bound = pick(4) != 0};
        }
        p.stages[pick(8)].color_op = 1;
        p.specular = bits & 16384, p.common = {.dims = random(), .projected = static_cast<uint16_t>(random()), .shadow = static_cast<uint16_t>(random()), .flat = v.flat, .alpha_test = bool(bits & 32768), .point_sprite = bool(bits & 65536)};
        const Result a = fixed_vertex(v), b = fixed_pixel(p);
        ASSERT_TRUE(a.ok && b.ok) << a.error << b.error;
        ASSERT_TRUE(to_spirv(a.text, b.text, error)) << error;
    }
}
