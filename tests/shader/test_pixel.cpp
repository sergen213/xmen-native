#include "check.h"
#include <functional>

using namespace xmn::shader;
using namespace xmn::shader::test;

namespace {
constexpr Vec4 kColor0{0.8f, 0.4f, 0.2f, 0.6f}, kColor1{0.1f, 0.9f, 0.5f, 0.3f};
constexpr Vec4 T0{0.75f, 0.25f, 0.5f, 0.6f}, T1{0.2f, 0.3f, 0.7f, 0.1f}; // constant textures
constexpr Vec4 kConst0{0.5f, -0.25f, 0.75f, 1}, kConst1{3, -4, 0.125f, 0.5f};

struct Scene {
    PixelInput varyings;
    std::array<Vec4, 224> constants{};
    ShaderInt integers{};
    DrawParams draw;
    std::map<unsigned, Texture> textures;
    PixelKey key;
};
Scene inputs() {
    Scene i;
    auto& v = i.varyings.varyings;
    v[0] = kColor0, v[1] = kColor1;
    v[2] = {0.3f, 0.6f, 0.4f, 0.5f}, v[3] = {0.4f, 0.2f, 0.7f, 0.8f}, v[4] = {0.5f, 0.1f, 0.3f, 0.4f}, v[5] = {-0.2f, 1.4f, 0.5f, 2};
    v[10] = {1, 5, 0, 0};
    i.constants[0] = kConst0, i.constants[1] = kConst1;
    i.textures[0] = {Texture::Constant, 0, T0}, i.textures[1] = {Texture::Constant, 0, T1};
    i.textures[2] = {Texture::Coordinates, 0, {}}, i.textures[3] = {Texture::Coordinates, 0, {}};
    return i;
}
class Pixel : public Numeric {
protected:
    PixelResult run(const std::string& text, const Scene& in = inputs()) {
        PixelResult r;
        const Result t = translate_pixel(bytecode(text), in.key);
        EXPECT_TRUE(t.ok) << t.error << "\n" << text;
        if (!t.ok) return r;
        Bindings b;
        b.set(2, in.constants), b.set(3, in.integers), b.set(4, in.draw);
        b.textures = in.textures;
        std::string error;
        EXPECT_TRUE(run_pixel(t.text, in.varyings, b, r, error)) << error << text;
        EXPECT_TRUE(to_spirv({}, t.text, error)) << error << text;
        return r;
    }
    void check(const std::string& text, const Vec4& want, const Scene& in = inputs(), float tolerance = 1e-4f) {
        const PixelResult r = run(text, in);
        EXPECT_TRUE(r.drawn) << text;
        EXPECT_TRUE(close(r.color[0], want, tolerance)) << text;
    }
};
Vec4 each(const std::function<float(int)>& f) { return {f(0), f(1), f(2), f(3)}; }
Vec4 all(float v) { return {v, v, v, v}; }
Vec4 clamped(const std::function<float(int)>& f) { return each([&](int n) { return std::clamp(f(n), 0.f, 1.f); }); }
float dot3(const Vec4& a, const Vec4& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
constexpr float X0 = 0.3f, Y0 = 0.6f; // TEXCOORD0.xy
} // namespace

TEST_F(Pixel, Arithmetic1) {
    const std::string head = "ps_1_3\ntex t0\ntex t1\n";
    const struct { const char* code; Vec4 want; } cases[] = {
        {"mov r0, t0", T0},
        {"mov r0, v1", kColor1},
        {"mov r0, 1-t0", each([](int n) { return 1 - T0[n]; })},
        {"mov r0, t0_x2", clamped([](int n) { return 2 * T0[n]; })},
        {"mov r0, t0_bias", clamped([](int n) { return T0[n] - 0.5f; })},
        {"mov r0, -t0_bias", clamped([](int n) { return 0.5f - T0[n]; })},
        {"mov r0, t0_bx2", clamped([](int n) { return 2 * T0[n] - 1; })},
        {"mov r0, -t0_bx2", clamped([](int n) { return 1 - 2 * T0[n]; })},
        {"mov r0, -c0", {0, 0.25f, 0, 0}},
        {"mov r0, t0.a", all(T0[3])},
        {"mov r0, t0\nmov r0.rgb, 1-t0.b", {0.5f, 0.5f, 0.5f, T0[3]}},
        {"mov_d2 r0, t0", each([](int n) { return T0[n] / 2; })},
        {"mov_d4 r0, t0", each([](int n) { return T0[n] / 4; })},
        {"mov_d8 r0, t0", each([](int n) { return T0[n] / 8; })},
        {"mov_x2 r0, t1", clamped([](int n) { return T1[n] * 2; })},
        {"mov_x4 r1, t1\nmov_d8 r0, r1", each([](int n) { return T1[n] / 2; })},
        {"mov_x8 r1, t1\nmov_d8 r0, r1", T1},
        {"mov_x4_sat r1, t1\nmov_d2 r0, r1", {0.4f, 0.5f, 0.5f, 0.2f}},
        {"add r0, t0, t1", clamped([](int n) { return T0[n] + T1[n]; })},
        {"sub r0, t0, t1", clamped([](int n) { return T0[n] - T1[n]; })},
        {"mul r0, v0, t0", each([](int n) { return kColor0[n] * T0[n]; })},
        {"mad r0, v0, t0, t1", clamped([](int n) { return kColor0[n] * T0[n] + T1[n]; })},
        {"lrp r0, v0, t0, t1", each([](int n) { return kColor0[n] * T0[n] + (1 - kColor0[n]) * T1[n]; })},
        {"dp3 r0, t0_bx2, t1", all(std::clamp(0.5f * T1[0] - 0.5f * T1[1], 0.f, 1.f))},
        {"dp3 r0, t0, t1", all(dot3(T0, T1))},
        {"dp4 r0, t0, t1", all(dot3(T0, T1) + T0[3] * T1[3])},
        {"mov r0, v0\ndp3 r0.a, t0, t1", {kColor0[0], kColor0[1], kColor0[2], dot3(T0, T1)}},
        {"mov r0, t0\ncnd r0, r0.a, v0, v1", kColor0},
        {"mov r0, t1\ncnd r0, r0.a, v0, v1", kColor1},
        {"cmp r0, c0, v0, v1", {kColor0[0], kColor1[1], kColor0[2], kColor0[3]}},
        // constants are limited to -1..1, registers to -8..8
        {"mov_d2 r0, c1", {0.5f, 0, 0.0625f, 0.25f}},
        {"def c2, 5.5, -2, 0.5, 10.5\nmov_d4 r0, c2", {0.25f, 0, 0.125f, 0.25f}},
        {"def c2, 1, 1, 1, 1\nmov_x8 r0, c2\nmov_x8 r0, r0\nmov_d8 r0, r0\nmov_d2 r0, r0", all(0.5f)},
        {"add r1, t0, t0\nadd r1, r1, r1\nadd r1, r1, r1\nadd r1, r1, r1\nmov_d8 r0, r1", {1, 0.5f, 1, 1}},
        // pairs read the values from before the pair
        {"mov r0, t0\nmov r0.rgb, r0.a\n+mov r0.a, r0.b", {T0[3], T0[3], T0[3], T0[2]}},
        {"mov r0, t0\nmul r0.rgb, r0, v0\n+mov r0.a, r0.b", {T0[0] * kColor0[0], T0[1] * kColor0[1], T0[2] * kColor0[2], T0[2]}},
        {"mov r0, t0\nmov r1, t1\nadd r0.rgb, r0, r1\n+mov r1.a, r0.a\nmov r0.a, r1.a", {0.95f, 0.55f, 1, T0[3]}},
        {"mov r0, v0\n+mov r1, v1\nadd r0, r0, r1", clamped([](int n) { return kColor0[n] + kColor1[n]; })},
        // a register that was never written counts as zero
        {"mov r0.rgb, t0", {T0[0], T0[1], T0[2], 0}},
    };
    for (const auto& c : cases) check(head + c.code, c.want);
}

TEST_F(Pixel, Texture1) {
    Scene in = inputs();
    // tN keeps the raw coordinate for texcoord, which limits it to 0..1 and sets alpha to 1
    check("ps_1_1\ntexcoord t3\nmov r0, t3", {0, 1, 0.5f, 1}, in);
    check("ps_1_1\ntex t2\nmov r0, t2", {0.5f, 0.1f, 0.25f, 0.75f}, in);
    in.key.projected = 1 << 2;
    in.varyings.varyings[4] = {0.5f, 0.1f, 0.3f, 2};
    check("ps_1_1\ntex t2\nmov r0, t2", {0.25f, 0.05f, 0.25f, 0.75f}, in);

    in = inputs();
    in.textures[2] = {Texture::Coordinates, 2, {}}, in.key.dims = 2 << 4;
    check("ps_1_1\ntex t2\nmov r0, t2", {0.5f, 0.1f, 0.3f, 0.75f}, in);
    in.key.projected = 1 << 2;
    in.varyings.varyings[4] = {1, 0.4f, 0.6f, 2};
    check("ps_1_1\ntex t2\nmov r0, t2", {0.5f, 0.2f, 0.3f, 0.75f}, in);
    in = inputs();
    in.textures[2] = {Texture::Coordinates, 1, {}}, in.key.dims = 1 << 4, in.key.projected = 1 << 2;
    in.varyings.varyings[4] = {1, 0.5f, 2, -3}; // a cube direction has no divisor
    check("ps_1_1\ntex t2\nmov r0, t2", {1 / std::sqrt(5.25f), 0.5f / std::sqrt(5.25f), 2 / std::sqrt(5.25f), 0.75f}, in, 0.002f);
}

TEST_F(Pixel, Bump1) {
    Scene in = inputs();
    const float m[4] = {0.1f, 0.2f, -0.05f, 0.15f}; // m00 m01 m10 m11
    std::copy_n(m, 4, in.draw.bump_matrix[2]);
    in.draw.bump_luminance[2][0] = 0.5f, in.draw.bump_luminance[2][1] = 0.25f;
    const float du = T0[0], dv = T0[1], u = 0.5f + m[0] * du + m[2] * dv, v = 0.1f + m[1] * du + m[3] * dv, l = T0[2] * 0.5f + 0.25f;
    check("ps_1_1\ntex t0\ntexbem t2, t0\nmov r0, t2", {u, v, 0.25f, 0.75f}, in);
    check("ps_1_1\ntex t0\ntexbeml t2, t0\nmov r0, t2", {u * l, v * l, 0.25f * l, 0.75f * l}, in);
    const float du2 = 2 * du - 1, dv2 = 2 * dv - 1;
    check("ps_1_1\ntex t0\ntexbem t2, t0_bx2\nmov r0, t2", {0.5f + m[0] * du2 + m[2] * dv2, 0.1f + m[1] * du2 + m[3] * dv2, 0.25f, 0.75f}, in);
    in.key.projected = 1 << 2;
    in.varyings.varyings[4] = {1, 0.2f, 0, 2};
    check("ps_1_1\ntex t0\ntexbem t2, t0\nmov r0, t2", {u, v, 0.25f, 0.75f}, in);
}

TEST_F(Pixel, Dependent1) {
    const Scene in = inputs();
    const auto& v = in.varyings.varyings;
    check("ps_1_1\ntex t0\ntexreg2ar t2, t0\nmov r0, t2", {T0[3], T0[0], 0.25f, 0.75f});
    check("ps_1_1\ntex t0\ntexreg2gb t2, t0\nmov r0, t2", {T0[1], T0[2], 0.25f, 0.75f});
    check("ps_1_2\ntex t0\ntexreg2rgb t2, t0\nmov r0, t2", {T0[0], T0[1], 0.25f, 0.75f});
    // rows of the matrix are the texture coordinates of the stages
    const float a = dot3(v[3], T0), b = dot3(v[4], T0), c = dot3(v[5], T0);
    check("ps_1_1\ntex t0\ntexm3x2pad t1, t0\ntexm3x2tex t2, t0\nmov r0, t2", {a, b, 0.25f, 0.75f});
    check("ps_1_2\ntex t0\ntexdp3 t2, t0\nmov r0, t2", all(b));
    check("ps_1_2\ntex t0\ntexdp3tex t2, t0\nmov r0, t2", {b, 1 / 128.f, 0.25f, 0.75f}); // second coordinate 0, half a texel of 64 at the edge
    check("ps_1_2\ntex t0\ntexm3x3pad t1, t0\ntexm3x3pad t2, t0\ntexm3x3 t3, t0\nmov r0, t3", {a, b, c, 1});
    check("ps_1_1\ntex t0\ntexm3x2pad t1, t0_bx2\ntexm3x2tex t2, t0_bx2\nmov r0, t2", {0.5f * v[3][0] - 0.5f * v[3][1], 0.5f * v[4][0] - 0.5f * v[4][1], 0.25f, 0.75f});

    Scene cube = in;
    cube.textures[3] = {Texture::Coordinates, 1, {}}, cube.key.dims = 1 << 6;
    const float l = std::sqrt(a * a + b * b + c * c);
    check("ps_1_1\ntex t0\ntexm3x3pad t1, t0\ntexm3x3pad t2, t0\ntexm3x3tex t3, t0\nmov r0, t3", {a / l, b / l, c / l, 0.75f}, cube, 0.002f);
    auto reflected = [&](Vec4 e) {
        const Vec4 n{a, b, c, 0};
        const float k = 2 * dot3(n, e) / dot3(n, n);
        Vec4 r{k * a - e[0], k * b - e[1], k * c - e[2], 0};
        const float s = std::sqrt(dot3(r, r));
        return Vec4{(r[0] / s + 1) / 2, (r[1] / s + 1) / 2, (r[2] / s + 1) / 2, 0.875f}; // the test shader scales to 0..1
    };
    const char* scale = "def c5, 0.5, 0.5, 0.5, 0.5\nmad r0, t3, c5, c5";
    check(std::string("ps_1_1\ntex t0\ntexm3x3pad t1, t0\ntexm3x3pad t2, t0\ntexm3x3spec t3, t0, c0\n") + scale, reflected(kConst0), cube, 0.002f);
    check(std::string("ps_1_1\ntex t0\ntexm3x3pad t1, t0\ntexm3x3pad t2, t0\ntexm3x3vspec t3, t0\n") + scale, reflected({v[3][3], v[4][3], v[5][3], 0}), cube, 0.002f);

    Scene zero = in;
    zero.varyings.varyings[5] = {1, 1, 1, 0};
    EXPECT_NEAR(run("ps_1_3\ntex t0\ntexm3x2pad t2, t0\ntexm3x2depth t3, t0\nmov r0, t0", zero).depth, b / (T0[0] + T0[1] + T0[2]), 1e-5f);
    zero.varyings.varyings[5] = {};
    EXPECT_NEAR(run("ps_1_3\ntex t0\ntexm3x2pad t2, t0\ntexm3x2depth t3, t0\nmov r0, t0", zero).depth, 1, 1e-6f);
}

TEST_F(Pixel, Kill) {
    Scene in = inputs();
    EXPECT_TRUE(run("ps_1_1\ntexkill t0\nmov r0, v0", in).drawn);
    EXPECT_FALSE(run("ps_1_1\ntexkill t3\nmov r0, v0", in).drawn); // x is negative
    in.varyings.varyings[2] = {1, 1, 1, -1};
    EXPECT_TRUE(run("ps_1_1\ntexkill t0\nmov r0, v0", in).drawn); // w does not count
    EXPECT_FALSE(run("ps_2_0\ndcl t0\ndcl v0\ntexkill t0\nmov oC0, v0", in).drawn);
    EXPECT_TRUE(run("ps_2_0\ndcl t0\ndcl v0\nmov r1, t0\ntexkill r1.xy\nmov oC0, v0", in).drawn);
    EXPECT_FALSE(run("ps_1_4\ntexcrd r0.xyz, t3\nphase\ntexkill r0\nmov r0, v0", in).drawn);
}

TEST_F(Pixel, Model14) {
    Scene in = inputs();
    auto& v = in.varyings.varyings;
    v[5] = {0.4f, 1, 0.5f, 2};
    check("ps_1_4\ntexld r2, t2\nmov r0, r2", {0.5f, 0.1f, 0.25f, 0.75f}, in);
    check("ps_1_4\ntexld r2, t3_dz.xyz\nmov r0, r2", {0.8f, 1 - 1 / 128.f, 0.25f, 0.75f}, in); // clamped at the last texel
    check("ps_1_4\ntexld r2, t3_dw.xyw\nmov r0, r2", {0.2f, 0.5f, 0.25f, 0.75f}, in);
    check("ps_1_4\ntexcrd r0.xyz, t0\nmov r0.a, v0.a", {X0, Y0, 0.4f, kColor0[3]}, in);
    check("ps_1_4\ntexcrd r1.xy, t3_dw.xyw\nmov r0, v0\nmov r0.xy, r1", {0.2f, 0.5f, kColor0[2], kColor0[3]}, in);
    check("ps_1_4\ntexld r0, t0\nphase\ntexld r2, r0.xyz\nmov r0, r2", {T0[0], T0[1], 0.25f, 0.75f}, in);
    check("ps_1_4\ntexld r0, t0\nphase\ntexld r2, r0_dz.xyz\nmov r0, r2", {1 - 1 / 128.f, 0.5f, 0.25f, 0.75f}, in);
    check("ps_1_4\ntexld r0, t0\ntexld r1, t1\ncnd r0, r0, v0, r1", {kColor0[0], T1[1], T1[2], kColor0[3]}, in); // for each component
    check("ps_1_4\ntexld r0, t0\nmov r0.gb, r0.r", {T0[0], T0[0], T0[0], T0[3]}, in);
    const float m[4] = {0.1f, 0.2f, -0.05f, 0.15f};
    std::copy_n(m, 4, in.draw.bump_matrix[1]);
    check("ps_1_4\ntexld r0, t0\nmov r1, v0\nbem r1.xy, v0, r0\nmov r0, r1", {kColor0[0] + m[0] * T0[0] + m[2] * T0[1], kColor0[1] + m[1] * T0[0] + m[3] * T0[1], kColor0[2], kColor0[3]}, in);
    EXPECT_NEAR(run("ps_1_4\ntexcrd r5.xyz, t0\nphase\ntexdepth r5\nmov r0, v0", in).depth, X0 / Y0, 1e-5f);
    v[2][1] = 0;
    EXPECT_NEAR(run("ps_1_4\ntexcrd r5.xyz, t0\nphase\ntexdepth r5\nmov r0, v0", in).depth, 1, 1e-6f);
}

TEST_F(Pixel, Model2) {
    Scene in = inputs();
    in.textures[4] = {Texture::Coordinates, 2, {}};
    in.varyings.varyings[6] = {0.4f, 0.8f, 1.2f, 2};
    in.integers.b[0] = 2;
    const std::string head = "ps_2_x\ndcl t0\ndcl t2\ndcl t4\ndcl v0\ndcl v1\ndcl_2d s0\ndcl_2d s2\ndcl_volume s4\n";
    const struct { const char* code; Vec4 want; } cases[] = {
        {"texld r0, t2, s2\nmov oC0, r0", {0.5f, 0.1f, 0.25f, 0.75f}},
        {"texldp r0, t4, s2\nmov oC0, r0", {0.2f, 0.4f, 0.25f, 0.75f}},
        {"texldb r0, t2, s2\nmov oC0, r0", {0.5f, 0.1f, 0.25f, 0.75f}},
        {"texldp r0, t4, s4\nmov oC0, r0", {0.2f, 0.4f, 0.6f, 0.75f}},
        {"mov r0, c1\nmov oC0, r0", kConst1}, // neither constants nor results are limited
        {"mov oC0, c1.x\nmov oC0.y, c0.w", {3, 1, 3, 3}},
        {"dp2add r0, v0, v1, c0.z\nmov oC0, r0", all(0.08f + 0.36f + 0.75f)},
        {"cmp r0, c1, v0, v1\nmov oC0, r0", {kColor0[0], kColor1[1], kColor0[2], kColor0[3]}},
        {"rcp r0, c1.y\nmov oC0, r0", all(-0.25f)},
        {"if b1\nmov r0, v0\nelse\nmov r0, v1\nendif\nmov oC0, r0", kColor0},
        {"mov r0, v0\ncall l0\nmov oC0, r0\nret\nlabel l0\nmov r0, v1\nret", kColor1},
    };
    for (const auto& c : cases) check(head + c.code, c.want, in);
    in.varyings.step[4] = {0.01f, 0.02f, 0, 0};
    check(head + "dsx r0, t2\ndsy r1, t2\nmov r0.zw, r1.xyxy\nmov oC0, r0", {0.01f, 0.02f, 0.005f, 0.01f}, in, 1e-5f);
    PixelResult r = run(head + "mov oC0, v0\nmov oC1.xy, v1\nmov oDepth, c0.z", in);
    EXPECT_TRUE(close(r.color[1], {0.1f, 0.9f, 0, 0}));
    EXPECT_NEAR(r.depth, 0.75f, 1e-6f);
}

TEST_F(Pixel, Model3) {
    Scene in = inputs();
    in.varyings.varyings[10] = {0.35f, 9, 0, 0};
    in.varyings.varyings[11] = {5, 6, 7, 8}, in.varyings.varyings[12] = {1, 2, 3, 4};
    check("ps_3_0\ndcl_texcoord1 v0\ndcl_color v3\ndcl_fog v4.x\nadd r0, v0, v3\nadd r0.x, r0, v4.x\nmov oC0, r0", {0.4f + 0.8f + 0.35f, 0.6f, 0.9f, 1.4f}, in);
    // Others follow from location 11 in the order of (usage, index)
    check("ps_3_0\ndcl_texcoord9 v0\ndcl_normal v1\nsub r0, v0, v1\nmov oC0, r0", {-4, -4, -4, -4}, in);
    check("ps_3_0\ndcl_texcoord0 v0.xy\ndcl_texcoord1 v0.zw\nmov oC0, v0", {X0, Y0, 0.7f, 0.8f}, in);
    check("ps_3_0\ndcl vPos.xy\ndcl vFace\nmov r0, vPos.xyxy\nmov r0.w, vFace\nmov oC0, r0", {1, 2, 1, 1}, in); // whole pixels; clockwise is the front
    check("ps_3_0\ndefi i0, 2, 1, 1, 0\ndcl_color0 v1\ndcl_color1 v2\nmov r0, c0.w\nloop aL, i0\nmul r0, r0, v[aL]\nendloop\nmov oC0, r0", each([](int n) { return kColor0[n] * kColor1[n]; }), in);
    in.textures[2] = {Texture::Coordinates, 0, {}};
    check("ps_3_0\ndcl_texcoord2 v0\ndcl_2d s2\ntexldl r0, v0, s2.yxwz\ndsx r1, v0\ntexldd r1, v0, s2, r1, r1\nadd r0, r0, r1\nmov oC0, r0", {0.6f, 0.6f, 1, 1}, in);
}

TEST_F(Pixel, Shadow) {
    Scene in = inputs();
    in.key.shadow = 1 << 1;
    in.textures[1] = {Texture::Depth, 0, {0.6f}};
    check("ps_1_1\ntex t1\nmov r0, t1", all(0), in); // reference 0.7
    in.varyings.varyings[3][2] = 0.5f;
    check("ps_1_1\ntex t1\nmov r0, t1", all(1), in);
    in.key.projected = 1 << 1; // 0.5 / 0.8 = 0.625
    check("ps_1_1\ntex t1\nmov r0, t1", all(0), in);
    check("ps_2_0\ndcl t1\ndcl_2d s1\ntexldp r0, t1, s1\nmov oC0, r0", all(0), in);
}

TEST_F(Pixel, Fog) {
    Scene in = inputs();
    const Vec4 fog{0.1f, 0.2f, 0.9f, 1};
    std::copy_n(fog.data(), 4, in.draw.fog_color);
    in.varyings.varyings[10] = {0.25f, 5, 0, 0}, in.varyings.z = 0.4f;
    auto mixed = [&](float f) { return Vec4{fog[0] + (kColor0[0] - fog[0]) * f, fog[1] + (kColor0[1] - fog[1]) * f, fog[2] + (kColor0[2] - fog[2]) * f, kColor0[3]}; };
    const char* text = "ps_1_1\nmov r0, v0";
    check(text, kColor0, in);
    in.draw.fog_enable = 1;
    check(text, mixed(0.25f), in);
    in.draw.fog_enable = 2, in.draw.fog_mode = 3, in.draw.fog_start = 0.2f, in.draw.fog_end = 0.6f;
    check(text, mixed(0.5f), in);
    in.draw.fog_enable = 3, in.draw.fog_start = 4, in.draw.fog_end = 8;
    check(text, mixed(0.75f), in);
    in.draw.fog_mode = 1, in.draw.fog_density = 0.2f;
    check(text, mixed(std::exp(-1.f)), in);
    in.draw.fog_mode = 2;
    check("ps_2_0\ndcl v0\nmov oC0, v0", mixed(std::exp(-1.f)), in);
    in.draw.fog_density = 0.1f;
    check(text, mixed(std::exp(-0.25f)), in);
    check("ps_3_0\ndcl_color v0\nmov oC0, v0", kColor0, in); // 3.0 does its own fog
}

TEST_F(Pixel, AlphaTest) {
    Scene in = inputs();
    in.key.alpha_test = true;
    in.varyings.varyings[0][3] = 128 / 255.f + 0.001f; // a quarter of a step above: equal to 128
    const bool want[9][3] = {{}, {false, false, false}, {false, false, true}, {false, true, false}, {false, true, true}, {true, false, false}, {true, false, true}, {true, true, false}, {true, true, true}};
    for (uint32_t function = 1; function <= 8; ++function)
        for (int k = 0; k < 3; ++k) {
            in.draw.alpha_func = function, in.draw.alpha_ref = (127 + k) / 255.f;
            EXPECT_EQ(run("ps_1_1\nmov r0, v0", in).drawn, want[function][k]) << function << " " << k;
        }
    in.draw.alpha_func = 7, in.draw.alpha_ref = 1;
    EXPECT_TRUE(run("ps_1_1\nadd r0, v0, v0", in).drawn);
    EXPECT_TRUE(translate_pixel(bytecode("ps_1_1\nmov r0, v0"), in.key).info.uses_discard);
}

TEST_F(Pixel, PointSprite) {
    Scene in = inputs();
    in.key.point_sprite = in.varyings.point = true;
    const Vec4 corner{0.375f, 0.625f, 0.25f, 0.75f}; // pixel (1, 2) of 4: from the top left corner
    check("ps_1_1\ntex t2\nmov r0, t2", corner, in);
    check("ps_1_4\ntexld r2, t0\nmov r0, r2", corner, in);
    check("ps_2_0\ndcl t1\ndcl_2d s2\ntexld r0, t1, s2\nmov oC0, r0", corner, in);
    check("ps_3_0\ndcl_texcoord v0\ndcl_color v1\ndcl_2d s2\ntexld r0, v0, s2\nmov r0.w, v1.x\nmov oC0, r0", {0.375f, 0.625f, 0.25f, kColor0[0]}, in);
}
