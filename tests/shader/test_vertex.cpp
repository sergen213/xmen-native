#include "check.h"
#include <cfloat>
#include <functional>

using namespace xmn::shader;
using namespace xmn::shader::test;

namespace {
constexpr Vec4 A{1.5f, -2.25f, 3, 0.5f}, B{2, 4, -1, 0.25f}, C{-0.5f, 0.75f, 8, 1};
constexpr float kEpsilon = 1e-4f;

struct VertexInput {
    std::array<Vec4, 16> attributes{};
    std::array<Vec4, 256> constants{};
    ShaderInt integers{};
    DrawParams draw;
    std::map<unsigned, Texture> textures;
};
VertexInput inputs() {
    VertexInput i;
    i.attributes[0] = {1, 2, 3, 1};
    i.attributes[1] = A, i.attributes[2] = B, i.attributes[3] = C;
    i.constants[0] = {0, 1, 2, -1};
    i.constants[10] = {1, 0, 0, 5}, i.constants[11] = {0, 2, 0, 6}, i.constants[12] = {0, 0, 3, 7}, i.constants[13] = {1, 1, 1, 1};
    for (int n = 20; n < 40; ++n) i.constants[n] = {float(n), n + .25f, n + .5f, n + .75f};
    return i;
}
class Vertex : public Numeric {
protected:
    VertexResult run(const std::string& text, const VertexInput& in = inputs(), VertexKey key = {}) {
        VertexResult r;
        const auto tokens = bytecode(text);
        const Result t = translate_vertex(tokens, key);
        EXPECT_TRUE(t.ok) << t.error << "\n" << text;
        if (!t.ok) return r;
        Bindings b;
        b.set(0, in.constants), b.set(1, in.integers), b.set(4, in.draw);
        for (const auto& [n, texture] : in.textures) b.textures[16 + n] = texture;
        std::string error;
        EXPECT_TRUE(run_vertex(t.text, in.attributes, b, r, error, key.clip_planes)) << error << text;
        EXPECT_TRUE(to_spirv(t.text, {}, error)) << error << text;
        return r;
    }
    // r0 at the end of the code.
    Vec4 result(const std::string& version, const std::string& code, const VertexInput& in = inputs()) {
        return run(version + "\ndcl_position v0\ndcl_normal v1\ndcl_color v2\ndcl_texcoord v3\n" + code + "\nmov oT0, r0\nmov oPos, v0\n", in).texcoord[0];
    }
};
Vec4 each(const std::function<float(int)>& f) { return {f(0), f(1), f(2), f(3)}; }
Vec4 all(float v) { return {v, v, v, v}; }
float dot3(const Vec4& a, const Vec4& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
float dot4(const Vec4& a, const Vec4& b) { return dot3(a, b) + a[3] * b[3]; }
} // namespace

TEST_F(Vertex, Arithmetic11) {
    const struct { const char* code; Vec4 want; } cases[] = {
        {"mov r0, v1", A},
        {"mov r0, -v1.wzyx", {-A[3], -A[2], -A[1], -A[0]}},
        {"add r0, v1, v2", each([](int n) { return A[n] + B[n]; })},
        {"add r0, v1, -v2.x", each([](int n) { return A[n] - B[0]; })},
        {"sub r0, v1, -v2", each([](int n) { return A[n] + B[n]; })},
        {"mul r0, v1, v2", each([](int n) { return A[n] * B[n]; })},
        {"mul r0, -v1.y, v2.z", all(A[1] * -B[2])},
        {"mad r0, v1, v2, v3", each([](int n) { return A[n] * B[n] + C[n]; })},
        {"mad r0, v1.x, v2.y, -v3.z", all(A[0] * B[1] - C[2])},
        {"mov r0, v1\nmov r0.y, v2.x", {A[0], B[0], A[2], A[3]}},
        {"mov r0, v1\nmov r0.xw, v2.zyxw", {B[2], A[1], A[2], B[3]}},
        {"mov r0, v1\nmov r0.xyz, r0.yzx", {A[1], A[2], A[0], A[3]}},
        {"rcp r0, v1.y", all(1 / A[1])},
        {"rsq r0, v1.y", all(1 / std::sqrt(-A[1]))},
        {"rcp r0, c0.x", all(FLT_MAX)},
        {"rsq r0, c0.x", all(FLT_MAX)},
        {"rcp r0, c0.y", all(1)},
        {"dp3 r0, v1, v2", all(dot3(A, B))},
        {"dp4 r0, v1, -v2", all(-dot4(A, B))},
        {"mov r0, v1\ndp3 r0.yz, v1, v2", {A[0], dot3(A, B), dot3(A, B), A[3]}},
        {"min r0, v1, v2", each([](int n) { return std::min(A[n], B[n]); })},
        {"max r0, v1, v2.x", each([](int n) { return std::max(A[n], B[0]); })},
        {"slt r0, v1, v2", {1, 1, 0, 0}},
        {"sge r0, v1, v2", {0, 0, 1, 1}},
        {"slt r0, v1, v1", all(0)},
        {"sge r0, v1, v1", all(1)},
        {"mov r0, v1\nsge r0.y, v1.x, v2.x", {A[0], 0, A[2], A[3]}},
        {"exp r0, v1.x", all(std::exp2(1.5f))},
        {"exp r0, -v1.y", all(std::exp2(2.25f))},
        {"log r0, v1.y", all(std::log2(2.25f))},
        {"log r0, c0.x", all(-FLT_MAX)},
        {"expp r0, v1.y", {0.125f, 0.75f, std::exp2(-2.25f), 1}},
        {"mov r0, v1\nexpp r0.y, v1.x", {A[0], 0.5f, A[2], A[3]}},
        {"logp r0, v1.z", {1, 1.5f, std::log2(3.f), 1}},
        {"logp r0, c0.x", {-FLT_MAX, 1, -FLT_MAX, 1}},
        {"lit r0, v3.yyyx", {1, 0.75f, std::pow(0.75f, -0.5f), 1}},
        {"lit r0, v1", {1, 1.5f, 0, 1}},
        {"lit r0, v3.xyzw", {1, 0, 0, 1}},
        {"dst r0, v1, v2", {1, A[1] * B[1], A[2], B[3]}},
        {"dst r0.yw, v1, v2\nmov r0.xz, c0.x", {0, A[1] * B[1], 0, B[3]}},
        {"frc r0, v1", {0.5f, 0.75f, 0, 0.5f}},
        {"mov r0, v1\nfrc r0.xy, v2.w", {0.25f, 0.25f, A[2], A[3]}},
        {"m4x4 r0, v1, c10", {A[0] + 5 * A[3], 2 * A[1] + 6 * A[3], 3 * A[2] + 7 * A[3], A[0] + A[1] + A[2] + A[3]}},
        {"mov r0, v2\nm4x3 r0.xyz, v1, c10", {A[0] + 5 * A[3], 2 * A[1] + 6 * A[3], 3 * A[2] + 7 * A[3], B[3]}},
        {"m3x4 r0, v1, c10", {A[0], 2 * A[1], 3 * A[2], A[0] + A[1] + A[2]}},
        {"mov r0, v2\nm3x3 r0.xyz, v1, c10", {A[0], 2 * A[1], 3 * A[2], B[3]}},
        {"mov r0, v2\nm3x2 r0.xy, v1, c10", {A[0], 2 * A[1], B[2], B[3]}},
        {"mov r0, v2\nm3x3 r0, v1, c10", {A[0], 2 * A[1], 3 * A[2], B[3]}}, // writes three components, whatever the mask
        {"mov r0, v1\nm3x3 r0.xyz, r0, c10", {A[0], 2 * A[1], 3 * A[2], A[3]}}, // source and destination are the same
        {"def c50, 0.1, 0.2, 0.3, 0.4\nadd r0, c50, c50.x", {0.2f, 0.3f, 0.4f, 0.5f}},
        {"def c50, 2, 2, 2, 2\ndef c51, 3, 3, 3, 3\nmad r0, c50, c51, c50", all(8)},
        {"def c50, 2, 2, 2, 2\nmul r0.xy, c50, c50\nadd r0.zw, c50, c50", all(4)},
    };
    for (const auto& c : cases) EXPECT_TRUE(close(result("vs_1_1", c.code), c.want, kEpsilon)) << c.code;
}

TEST_F(Vertex, AddressRegister) {
    VertexInput in = inputs();
    const std::pair<float, float> rounded[] = {{2.0f, 2}, {2.9f, 2}, {-1.5f, -2}, {0.4f, 0}};
    for (const auto& [value, index] : rounded) {
        in.attributes[1][0] = value;
        EXPECT_TRUE(close(result("vs_1_1", "mov a0.x, v1.x\nmov r0, c[a0.x + 22]", in), in.constants[22 + int(index)])) << value; // 1.1 rounds down
    }
    in.attributes[1] = {2.6f, -1.4f, 3, 0};
    EXPECT_TRUE(close(result("vs_2_0", "mova a0.xy, v1\nmov r0, c[a0.x + 22]", in), in.constants[25])); // to the nearest
    EXPECT_TRUE(close(result("vs_2_0", "mova a0.xy, v1\nmov r0, c[a0.y + 22].wzyx", in), {21.75f, 21.5f, 21.25f, 21}));
    in.attributes[1][0] = 300;
    EXPECT_TRUE(close(result("vs_1_1", "mov a0.x, v1.x\nmov r0, c[a0.x]", in), all(0))); // outside
    in.attributes[1][0] = 9;
    EXPECT_TRUE(close(result("vs_1_1", "def c30, 9, 8, 7, 6\nmov a0.x, v1.x\nmov r0, c[a0.x + 21]", in), {9, 8, 7, 6})); // def is seen by a0
    EXPECT_TRUE(close(result("vs_1_1", "mov a0.x, v1.x\nm4x4 r0, v2, c[a0.x + 1]", in), {B[0] + 5 * B[3], 2 * B[1] + 6 * B[3], 3 * B[2] + 7 * B[3], dot4(B, {1, 1, 1, 1})}));
}

// 0 * infinity is 0 in Direct3D 9, infinity * infinity is not NaN, and normalising a zero vector gives zero.
TEST_F(Vertex, ZeroTimesInfinity) {
    EXPECT_TRUE(close(result("vs_1_1", "rcp r1.w, c0.x\nmul r0, c0.x, r1.w"), all(0)));
    EXPECT_TRUE(close(result("vs_1_1", "rcp r1, c0.x\nmul r1, r1, c0.z\nmul r0, r1, c0"), {0, INFINITY, INFINITY, -INFINITY}));
    EXPECT_TRUE(close(result("vs_1_1", "rcp r1, c0.x\nmul r1, r1, c0.z\nmad r0, c0.x, r1, v1"), A));
    EXPECT_TRUE(close(result("vs_1_1", "rcp r1, c0.x\nmul r1, r1, c0.z\nmov r2, c0.x\nmov r2.w, c0.y\ndp3 r0, r1, r2"), all(0)));
    EXPECT_TRUE(close(result("vs_1_1", "rcp r1, c0.x\nadd r1, r1, r1\nmov r2, c0.x\nmov r2.w, c0.y\ndp4 r0, r1, r2"), all(INFINITY)));
    EXPECT_TRUE(close(result("vs_1_1", "rcp r1, c0.x\nadd r1, r1, r1\ndst r0, c0.x, r1"), {1, 0, 0, INFINITY}));
    EXPECT_TRUE(close(result("vs_1_1", "mov r1, c0.x\ndp3 r1.w, r1, r1\nrsq r1.w, r1.w\nmul r0, r1, r1.w"), {0, 0, 0, INFINITY}));
    EXPECT_TRUE(close(result("vs_2_0", "mov r1, c0.x\nnrm r0.xyz, r1\nmov r0.w, c0.y"), {0, 0, 0, 1}));
}
// The normalisation every light uses needs no guard, so its code stays plain.
TEST_F(Vertex, NormalisingIsPlain) {
    const Result r = translate_vertex(bytecode("vs_1_1\ndcl_position v0\nsub r0, c0, v0\ndp3 r0.w, r0, r0\nrsq r1.w, r0.w\nmul r1.xyz, r0, r1.w\ndp3 r2, r1, c1\ndst r3, r0.w, r1.w\n"
                                               "dp3 r2.w, r3, c2\nmov oD0, r2\nmov oPos, r3"), {});
    ASSERT_TRUE(r.ok);
    EXPECT_EQ(r.text.find("mulz"), std::string::npos) << r.text;
    // r0.x has changed: no longer the root of this vector
    const Result s = translate_vertex(bytecode("vs_1_1\ndcl_position v0\nmov r0, v0\ndp3 r0.w, r0, r0\nrsq r1.w, r0.w\nadd r0.x, r0, r0\nmul r1.xyz, r0, r1.w\nmul r1.xyz, r1, c0\nmov oPos, r1"), {});
    EXPECT_NE(s.text.find("mulz"), std::string::npos) << s.text;
}

TEST_F(Vertex, Arithmetic2) {
    const struct { const char* code; Vec4 want; } cases[] = {
        {"abs r0, -v1", each([](int n) { return std::abs(A[n]); })},
        {"crs r0.xyz, v1, v2\nmov r0.w, c0.y", {A[1] * B[2] - A[2] * B[1], A[2] * B[0] - A[0] * B[2], A[0] * B[1] - A[1] * B[0], 1}},
        {"lrp r0, v2.w, v1, v3", each([](int n) { return B[3] * A[n] + (1 - B[3]) * C[n]; })},
        {"rcp r1, c0.x\nadd r1, r1, r1\nlrp r0, c0.x, r1, v3", C},
        {"nrm r0, v1", each([](int n) { return A[n] / std::sqrt(dot3(A, A)); })},
        {"pow r0, v1.y, v2.x", all(2.25f * 2.25f)},
        {"pow r0, c0.x, c0.x", all(1)},
        {"pow r0, c0.x, c0.w", all(FLT_MAX)},
        {"mov r1, v1\nmov r2, v1\nsgn r0, v1, r1, r2", {1, -1, 1, 1}},
        {"def c50, 0, 0, 0, 0\ndef c51, 0, 0, 0, 0\nmov r0, c0.x\nsincos r0.xy, v1.x, c50, c51", {std::cos(1.5f), std::sin(1.5f), 0, 0}},
        {"expp r0, v1.x", all(std::exp2(1.5f))},
        {"logp r0, v1.x", all(std::log2(1.5f))},
        {"add_sat r0, v1, v2.w", {1, 0, 1, 0.75f}},
    };
    for (const auto& c : cases) EXPECT_TRUE(close(result("vs_2_0", c.code), c.want, 2e-4f)) << c.code;
    EXPECT_TRUE(close(result("vs_3_0\ndcl_position o0\ndcl_texcoord o1\n#define oT0 o1\n#define oPos o0", "mov r0, -v1_abs"), each([](int n) { return -std::abs(A[n]); })));
}

TEST_F(Vertex, FlowControl) {
    VertexInput in = inputs();
    in.integers.i[2][0] = 3, in.integers.i[2][1] = 21, in.integers.i[2][2] = 2;
    in.integers.b[0] = 1u << 4;
    const struct { const char* code; Vec4 want; } cases[] = {
        {"mov r0, c0.x\nif b4\nmov r0, v1\nelse\nmov r0, v2\nendif", A},
        {"mov r0, c0.x\nif !b4\nmov r0, v1\nelse\nmov r0, v2\nendif", B},
        {"if b5\nmov r0, v1\nendif", all(0)},
        {"defb b5, true\nif b5\nmov r0, v1\nendif", A},
        {"if_ge v1.x, v2.x\nmov r0, v1\nelse\nif_lt v1.x, v2.x\nmov r0, v3\nendif\nendif", C},
        {"mov r0, c0.x\nrep i2\nadd r0, r0, c0.y\nendrep", all(3)},
        {"mov r0, c0.x\nloop aL, i2\nadd r0, r0, c[aL]\nendloop", {21 + 23 + 25, 69.75f, 70.5f, 71.25f}},
        {"defi i3, 2, 0, 1, 0\nmov r0, c0.x\nloop aL, i2\nloop aL, i3\nadd r0.x, r0, c[aL + 20]\nendloop\nadd r0.y, r0, c[aL].x\nendloop", {3 * 41, 69, 0, 0}},
        {"mov r0, c0.x\nrep i2\nadd r0, r0, c0.y\nbreak_ge r0.x, c0.z\nendrep", all(2)},
        {"setp_gt p0, v1, v2\nmov r0, v1\n(p0) mov r0, v3", {A[0], A[1], C[2], C[3]}},
        {"setp_gt p0, v1, v2\nmov r0, v1\n(!p0) mov r0, v3", {C[0], C[1], A[2], A[3]}},
        {"setp_gt p0, v1, v2\nmov r0, v1\n(p0.z) mov r0, v3", C},
        {"setp_gt p0, v1, v2\nmov r0, v1\nif p0.x\nmov r0, v3\nendif", A},
        {"setp_le p0, v1, v2\nmov r0, c0.x\nrep i2\nadd r0, r0, c0.y\nbreakp p0.x\nendrep", all(1)},
        {"mov r0, v1\ncall l1\ncallnz l1, b4\ncallnz l2, !b4\n#define END", {A[0] * 4, A[1] * 4, A[2] * 4, A[3] * 4}},
    };
    for (const auto& c : cases) {
        std::string code = c.code;
        std::string tail;
        if (code.find("call") != code.npos) tail = "ret\nlabel l1\nadd r0, r0, r0\nret\nlabel l2\nmov r0, c0.x\nret\n";
        const VertexResult r = run(std::string("vs_2_x\ndcl_position v0\ndcl_normal v1\ndcl_color v2\ndcl_texcoord v3\n") + code + "\nmov oT0, r0\nmov oPos, v0\n" + tail, in);
        EXPECT_TRUE(close(r.texcoord[0], c.want)) << c.code;
    }
}

TEST_F(Vertex, Outputs) {
    VertexInput in = inputs();
    in.draw.viewport_depth[2] = 2;
    const char* head = "vs_1_1\ndcl_position v0\ndcl_normal v1\ndcl_color v2\n";
    VertexResult r = run(std::string(head) + "mov oPos, v1\nmov oD0, v1\nmov oFog, v1.x\nmov oPts, v2.x\nmov oT1.xy, v2\n", in);
    EXPECT_TRUE(close(r.position, A));
    EXPECT_TRUE(close(r.color[0], {1, 0, 1, 0.5f})); // colours and fog are clamped
    EXPECT_TRUE(close(r.color[1], all(0)));
    EXPECT_TRUE(close(r.texcoord[0], all(0)));
    EXPECT_TRUE(close(r.texcoord[1], {2, 4, 0, 1}));
    EXPECT_FLOAT_EQ(r.fog, 1); EXPECT_FLOAT_EQ(r.depth, A[3]); EXPECT_FLOAT_EQ(r.point_size, 4);
    r = run(std::string(head) + "mov oPos, v0\nmov oFog.x, v1.y\nmov oD1.w, v2.w\n", in);
    EXPECT_TRUE(close(r.color[0], all(1)));
    EXPECT_TRUE(close(r.color[1], {0, 0, 0, 0.25f}));
    EXPECT_FLOAT_EQ(r.fog, 0); EXPECT_FLOAT_EQ(r.point_size, 2);
    r = run(std::string(head) + "mov oPos, v0", in);
    EXPECT_FLOAT_EQ(r.fog, 1);

    in.draw.clip_mask = 0b101;
    for (int n = 0; n < 3; ++n) in.draw.clip_plane[n][n] = 2, in.draw.clip_plane[n][3] = -1;
    r = run(std::string(head) + "mov oPos, v0", in, {.clip_planes = true});
    EXPECT_FLOAT_EQ(r.clip[0], 1); EXPECT_FLOAT_EQ(r.clip[1], 1); EXPECT_FLOAT_EQ(r.clip[2], 5);
}

TEST_F(Vertex, Model3) {
    VertexInput in = inputs();
    in.textures[1] = {Texture::Coordinates, 2, {}};
    in.attributes[2] = {0.25f, 0.5f, 0.75f, 0};
    // Several semantics in one register, relative input and output, a vertex texture
    const VertexResult r = run(R"(vs_3_0
        defi i0, 2, 0, 1, 0
        dcl_position v0
        dcl_normal v1
        dcl_color v2
        dcl_volume s1
        dcl_position o0
        dcl_texcoord2 o1.xy
        dcl_texcoord3 o1.zw
        dcl_color o2
        dcl_fog o3.x
        dcl_psize o4.x
        dcl_texcoord4 o5
        mov o0, v0
        mov o1, v1
        mov o3, v1.y
        mov o4, v1.z
        texldl o5, v2, s1
        loop aL, i0
            mov r0, v[aL]
            mov o[aL + 1].y, r0
        endloop
        mov o2, v2.x
    )", in);
    EXPECT_TRUE(close(r.position, in.attributes[0]));
    EXPECT_TRUE(close(r.texcoord[2], {A[0], 2, 0, 1}));
    EXPECT_TRUE(close(r.texcoord[3], {0, 0, A[2], A[3]}));
    EXPECT_TRUE(close(r.color[0], all(0.25f)));
    EXPECT_FLOAT_EQ(r.fog, A[1]); EXPECT_FLOAT_EQ(r.point_size, A[2]); // not clamped in 3.0
    EXPECT_TRUE(close(r.texcoord[4], {0.25f, 0.5f, 0.75f, 0.75f}));
}
