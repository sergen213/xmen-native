#include "shader/assemble.h"
#include <gtest/gtest.h>

namespace {
using Code = std::vector<uint32_t>;
Code code(std::string_view text) {
    Code c;
    EXPECT_TRUE(xmn::shader::assemble(text, c)) << text;
    return c;
}
bool refused(std::string_view text) {
    Code c{1};
    return !xmn::shader::assemble(text, c) && c.empty();
}
// The expected tokens are those that D3DXAssembleShader gives for the same words.
TEST(Assemble, NamesIndicesAndMissingComponents) {
    EXPECT_EQ(code("vs.1.1\ndcl_texcoord1 v10 ; comment\n#define INDEX a0.x\n#define table 41\n#define table 42\nmov r1.xz, -c[INDEX + table + 1].zxy\nrsq r0.w, r1"),
        (Code{0xfffe0101, 0x1f, 0x80010005, 0x900f000a, 1, 0x80050001, 0xa152202b, 7, 0x80080000, 0x80ff0001, 0xffff}));
}
TEST(Assemble, VertexShadersAddWhatTheySubtractAndMatricesWriteThree) {
    EXPECT_EQ(code("vs.1.1 sub r0, r1, r2 sub r0, r1, -r2 m3x3 r3, v2, c18"),
        (Code{0xfffe0101, 2, 0x800f0000, 0x80e40001, 0x81e40002, 2, 0x800f0000, 0x80e40001, 0x80e40002, 23, 0x80070003, 0x90e40002, 0xa0e40012, 0xffff}));
}
TEST(Assemble, PixelShaders) {
    EXPECT_EQ(code("ps.1.1\ndef c0, 1.0f, -0.5, 0, 1\ntex t0\nmul_x2_sat r0.rgb, t0_bx2, 1-r0.a\n+ mov r0.a, -c0.a\nsub r0, r0, r1"),
        (Code{0xffff0101, 0x51, 0xa00f0000, 0x3f800000, 0xbf000000, 0, 0x3f800000, 0x42, 0xb00f0000, 5, 0x81170000, 0xb4e40000, 0x86ff0000, 0x40000001, 0x80080000,
              0xa1ff0000, 3, 0x800f0000, 0x80e40000, 0x80e40001, 0xffff}));
}
TEST(Assemble, Mistakes) {
    EXPECT_TRUE(refused("vs.1.1 mov oFog.x, r0.x"));          // has only one component
    EXPECT_TRUE(refused("vs.1.1 mov_sat r0, r1"));
    EXPECT_TRUE(refused("vs.1.1 mov r0, t0"));
    EXPECT_TRUE(refused("vs.1.1 mov r0, c[a0.x - 1]"));
    EXPECT_TRUE(refused("vs.1.1 mov r0, r1 + mov r2, r1"));
    EXPECT_TRUE(refused("ps.1.1 dp4 r0, r1, r2"));
    EXPECT_TRUE(refused("ps.1.1 mov r0"));
    EXPECT_TRUE(refused("#define a a\n#define b a b\nvs.1.1 mov r0, a"));
    EXPECT_TRUE(refused(""));
}
} // namespace
