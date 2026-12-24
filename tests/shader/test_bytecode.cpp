#include "asm.h"
#include "check.h"
#include "corpus.h"
#include <gtest/gtest.h>
#include <random>

using namespace xmn::shader;
using namespace xmn::shader::test;

namespace {
constexpr const char* kAll11 = R"(vs_1_1
    def c3, 0.5, -1, 1e-20, 3
    dcl_position v0
    dcl_blendindices v1
    dcl_texcoord3 v2.xy
    mov a0.x, v1.x
    m4x4 oPos, v0, c[a0.x + 4]
    mad r0.xz, -v2.yx, c3, r1.w
    expp r1.y, r0.x
    mul oFog, r0.x, r0.x
    mov oPts, c3.w
    mov oD1, r0
    mov oT7.xy, r1
)";
constexpr const char* kPixel11 = R"(ps_1_1
    def c0, 0.25, 0.5, 0.75, 1
    tex t0
    texbem t1, t0_bx2
    mul_x2_sat r0.xyz, t1_bias, 1-v0
  + mov_d2 r0.w, -v1.w
    lrp r0, r0.w, t0, -t1_bx2
)";
constexpr const char* kPixel14 = R"(ps_1_4
    texld r0, t0.xyw_dw
    texcrd r1.xyz, t1
    phase
    texld r2, r1.xyz_dz
    bem r0.xy, r0, r2_x2
    cnd r0, r0.x, r1, r2
)";
constexpr const char* kAll30 = R"(vs_3_0
    defi i1, 3, 0, 1, 0
    defb b2, true
    dcl_position v0
    dcl_position o0
    dcl_texcoord5 o1.xy
    dcl_texcoord6 o1.zw
    dcl_volume s1
    mov r1, v0
    setp_gt p0, r1, c0
    (!p0.x) add_sat r1, r1, c[aL + 2]
    loop aL, i1
        if_lt r1.x, c1.x
            break_ne r1.x, -c1.y_abs
        else
            callnz l3, !b2
        endif
    endloop
    if p0.x
        texldl r2, r1, s1
    endif
    mova a0.xy, r1
    mov o[a0.y + 1].xy, r2
    mov o0, r1
    ret
label l3
    add r1, r1, r1
    ret
)";
constexpr const char* kPixel30 = R"(ps_3_0
    dcl_texcoord1_centroid v0
    dcl vPos.xy
    dcl_2d s2
    dsx r0, v0
    texldd r1, v0, s2, r0, r0
    texldp r2, v0, s2
    mad_pp r0, r1, vFace, r2
    mov oC0, r0
    mov oC2, r0.x
    mov oDepth, r0.x
)";
} // namespace

// Disassembling and assembling again must give the same tokens, which checks both directions of every field.
TEST(Bytecode, RoundTrip) {
    for (const char* text : {kAll11, kPixel11, kPixel14, kAll30, kPixel30}) {
        const auto tokens = bytecode(text);
        const std::string listing = disassemble(tokens);
        EXPECT_EQ(bytecode(listing), tokens) << listing;
    }
}

TEST(Bytecode, KnownTokens) {
    // mul r0, v0, t0 as fxc writes it
    EXPECT_EQ(bytecode("ps_1_1\ntex t0\nmul r0, v0, t0"), (std::vector<uint32_t>{0xffff0101, 0x42, 0xb00f0000, 0x5, 0x800f0000, 0x90e40000, 0xb0e40000, 0xffff}));
    EXPECT_EQ(bytecode("vs_2_0\ndcl_position v0\nmov oPos, v0"), (std::vector<uint32_t>{0xfffe0200, 0x0200001f, 0x80000000, 0x900f0000, 0x02000001, 0xc00f0000, 0x90e40000, 0xffff}));
}

TEST(Bytecode, Length) {
    auto tokens = bytecode(kAll11);
    const auto size = static_cast<uint32_t>(tokens.size());
    tokens.insert(tokens.begin() + 1, {0x0003fffe, 0xffff, 0xffff, 0xffff}); // a comment may contain the end token
    tokens.insert(tokens.end(), {1, 2, 3});
    EXPECT_EQ(length(tokens.data(), static_cast<uint32_t>(tokens.size())), size + 4);
    EXPECT_EQ(length(tokens.data(), size + 3), 0u);
    EXPECT_EQ(length(nullptr, 10), 0u);
}

TEST(Bytecode, Info) {
    Info i;
    std::string error;
    ASSERT_TRUE(inspect(bytecode(kAll11), i, error)) << error;
    EXPECT_TRUE(i.vertex && i.writes_fog && i.writes_point_size);
    ASSERT_EQ(i.inputs.size(), 3u);
    EXPECT_EQ(i.inputs[2].reg, 2); EXPECT_EQ(i.inputs[2].usage, Usage::TexCoord); EXPECT_EQ(i.inputs[2].index, 3);
    EXPECT_EQ(i.float_constants, 256u);
    ASSERT_EQ(i.immediates.size(), 1u);
    EXPECT_EQ(i.immediates[0].first, 3);
    ASSERT_TRUE(inspect(bytecode("vs_1_1\ndef c9, 1, 1, 1, 1\ndcl_position v0\nm4x4 oPos, v0, c4\nadd r0, r0, c9"), i, error));
    EXPECT_EQ(i.float_constants, 8u);
    ASSERT_TRUE(inspect(bytecode(kPixel11), i, error)) << error;
    EXPECT_EQ(i.samplers, 3); EXPECT_EQ(i.float_constants, 0u);
    ASSERT_TRUE(inspect(bytecode(kPixel30), i, error)) << error;
    EXPECT_EQ(i.samplers, 4); EXPECT_EQ(i.sampler_dims[2], 2); EXPECT_EQ(i.color_outputs, 5);
    EXPECT_TRUE(i.writes_depth);
    ASSERT_TRUE(inspect(bytecode(kAll30), i, error)) << error;
    EXPECT_FALSE(i.int_constants);
}

TEST(Bytecode, Refuses) {
    const VertexKey v;
    const PixelKey p;
    for (const char* text : {
             "ps_1_1\nrcp r0, r0", "ps_1_1\nmov r2, v0", "ps_1_1\ntexcrd r0, t0", "ps_1_4\ntexbem t1, t0", "ps_1_1\ntexm3x3tex t2, t0", "ps_1_1\ntexm3x2tex t1, t0",
             "ps_2_0\nif b0\nmov oC0, c0", "ps_2_0\nendif", "ps_2_0\nbreak", "ps_2_0\ncall l0", "ps_2_0\nret\nlabel l0\ncall l0\nret", "ps_2_0\nmov c0, r0", "ps_2_0\nmov r0, s0",
         })
        EXPECT_FALSE(translate_pixel(bytecode(text), p).ok) << text;
    for (const char* text : {"vs_1_1\nmov v0, c0", "vs_1_1\nmov r0, a0", "vs_1_1\nmov r12, c0", "vs_1_1\nm4x4 r0, r1, c254", "vs_1_1\ntex t0", "vs_1_1\nadd a0.x, c0, c0"})
        EXPECT_FALSE(translate_vertex(bytecode(text), v).ok) << text;
    EXPECT_FALSE(translate_vertex(bytecode("ps_1_1\nmov r0, v0"), v).ok);
    EXPECT_FALSE(translate_vertex({}, v).ok);
}

// What the translator accepts must be GLSL that compiles, also for bytecode no assembler would write.
TEST(Bytecode, AcceptedMeansValid) {
    std::mt19937 random(3);
    std::string error;
    unsigned valid = 0;
    for (const char* text : kCorpus) {
        const auto original = bytecode(text);
        for (int round = 0; round < 300; ++round) {
            auto t = original;
            for (unsigned edits = round ? 1 + random() % 3 : 0; edits; --edits) {
                uint32_t& token = t[1 + random() % (t.size() - 1)];
                if (token & 0x80000000u) token ^= 1u << (random() % 4 ? 11 + random() % 17 : random() % 3); // masks, swizzles and modifiers more than numbers
                else if (random() % 2) token = t[1 + random() % (t.size() - 1)];
            }
            PixelKey key;
            key.dims = random(), key.shadow = static_cast<uint16_t>(random()), key.projected = static_cast<uint16_t>(random()), key.alpha_test = round & 1, key.point_sprite = round & 2;
            const bool vertex = t[0] >> 16 == 0xfffe;
            const Result r = vertex ? translate_vertex(t, {.flat = false, .clip_planes = key.alpha_test}) : translate_pixel(t, key);
            if (!r.ok) {
                ASSERT_NE(round, 0) << r.error << "\n" << text;
                continue;
            }
            ++valid;
            ASSERT_TRUE(vertex ? to_spirv(r.text, {}, error) : to_spirv({}, r.text, error)) << error << disassemble(t);
        }
    }
    EXPECT_GT(valid, 300u);
}
