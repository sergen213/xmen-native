// Texture formats, kinds, samplers, copies.
#include <algorithm>
#include <cmath>
#include <cstring>
#include "harness.h"

namespace xmn::gpu::test {
namespace {
class Textures : public GpuTest {
protected:
    static constexpr SamplerDesc kPoint{.min = Filter::Nearest, .mag = Filter::Nearest};
    // 2x2 RGBA8: red, green / blue, white
    Ref<Texture> four_colors() {
        const uint8_t t[]{255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255};
        return make_texture(2, 2, Format::RGBA8, bytes_of(t));
    }
};
XMN_GPU_TESTS(Textures);

constexpr Color kRed{1, 0, 0, 1}, kGreen{0, 1, 0, 1}, kBlue{0, 0, 1, 1}, kWhite{1, 1, 1, 1}, kBlack{0, 0, 0, 1}, kNone{0, 0, 0, 0};

TEST_P(Textures, EveryFormatUploadsSamplesAndReadsBack) {
    struct Case { Format format; std::vector<uint8_t> bytes; Color want; };
    const auto raw = [](auto... v) { std::vector<uint8_t> b; const auto add = [&](const auto& x) { const auto* p = reinterpret_cast<const uint8_t*>(&x); b.insert(b.end(), p, p + sizeof x); }; (add(v), ...); return b; };
    using u8 = uint8_t; using i8 = int8_t; using u16 = uint16_t; using i16 = int16_t; using u32 = uint32_t;
    const Case cases[]{
        {Format::R8, raw(u8(51)), {0.2f, 0, 0, 1}},
        {Format::RG8, raw(u8(51), u8(102)), {0.2f, 0.4f, 0, 1}},
        {Format::RGBA8, raw(u8(51), u8(102), u8(153), u8(204)), {0.2f, 0.4f, 0.6f, 0.8f}},
        {Format::BGRA8, raw(u8(51), u8(102), u8(153), u8(204)), {0.6f, 0.4f, 0.2f, 0.8f}},
        {Format::RGB10A2, raw(u32(1023u | 512u << 10 | 0u << 20 | 2u << 30)), {1, 512 / 1023.f, 0, 2 / 3.f}},
        {Format::R16, raw(u16(13107)), {0.2f, 0, 0, 1}},
        {Format::RG16, raw(u16(13107), u16(26214)), {0.2f, 0.4f, 0, 1}},
        {Format::RGBA16, raw(u16(13107), u16(26214), u16(0), u16(65535)), {0.2f, 0.4f, 0, 1}},
        {Format::RG8S, raw(i8(-127), i8(64)), {-1, 64 / 127.f, 0, 1}},
        {Format::RGBA8S, raw(i8(-127), i8(64), i8(0), i8(-64)), {-1, 64 / 127.f, 0, -64 / 127.f}},
        {Format::RG16S, raw(i16(-32767), i16(16384)), {-1, 0.500015f, 0, 1}},
        {Format::RGBA16S, raw(i16(-32767), i16(16384), i16(0), i16(32767)), {-1, 0.500015f, 0, 1}},
        {Format::R16F, raw(u16(0x3e00)), {1.5f, 0, 0, 1}},
        {Format::RG16F, raw(u16(0x3e00), u16(0xc000)), {1.5f, -2, 0, 1}},
        {Format::RGBA16F, raw(u16(0x3e00), u16(0xc000), u16(0x4200), u16(0x3800)), {1.5f, -2, 3, 0.5f}},
        {Format::R32F, raw(-7.25f), {-7.25f, 0, 0, 1}},
        {Format::RG32F, raw(-7.25f, 100.f), {-7.25f, 100, 0, 1}},
        {Format::RGBA32F, raw(-7.25f, 100.f, 0.125f, 2.f), {-7.25f, 100, 0.125f, 2}},
        {Format::R11G11B10F, raw(u32(0x3c0u | 0x380u << 11 | 0x200u << 22)), {1, 0.5f, 2, 1}},
    };
    for (const Case& c : cases) {
        std::vector<uint8_t> data;
        for (int i = 0; i < 9; ++i) data.insert(data.end(), c.bytes.begin(), c.bytes.end());
        Ref<Texture> t = make_texture(3, 3, c.format, std::as_bytes(std::span(data))); // odd rows: no padding expected
        ASSERT_TRUE(t) << int(c.format);
        const Image back = read(t.get());
        EXPECT_EQ(std::memcmp(back.bytes.data(), data.data(), data.size()), 0) << "format " << int(c.format);
        EXPECT_COLOR(back.color(2, 2), c.want, 0.002f) << "format " << int(c.format);
        EXPECT_COLOR(sample(t.get(), kPoint, 3, 3).color(1, 2), c.want, 0.002f) << "format " << int(c.format);
    }
    const uint32_t u[]{7, 4000000000u};
    EXPECT_COLOR(sample(make_texture(1, 1, Format::R32U, bytes_of(u[1])).get(), kPoint, 1, 1, "texelFetch(t, ivec2(0), 0)", "usampler2D").color(0, 0), {4e9f, 0, 0, 1}, 300.f);
    EXPECT_COLOR(sample(make_texture(1, 1, Format::RG32U, bytes_of(u)).get(), kPoint, 1, 1, "texelFetch(t, ivec2(0), 0)", "usampler2D").color(0, 0), {7, 4e9f, 0, 1}, 300.f);
}

TEST_P(Textures, BlockCompression) {
    // 8x4: a red block and one whose lower half has another colour.
    const uint8_t bc1[16]{0x00, 0xf8, 0x1f, 0x00, 0, 0, 0, 0, /* red > blue: four colours */ 0x00, 0x00, 0xe0, 0x07, 0x00, 0x00, 0xff, 0x55 /* black <= green: index 3 transparent */};
    Ref<Texture> t = make_texture(8, 4, Format::BC1, bytes_of(bc1));
    Image image = sample(t.get(), kPoint, 8, 4);
    EXPECT_COLOR(image.color(1, 1), kRed);
    EXPECT_COLOR(image.color(5, 0), kBlack);
    EXPECT_COLOR(image.color(5, 2), kNone);
    EXPECT_COLOR(image.color(5, 3), kGreen);
    EXPECT_EQ(std::memcmp(read(t.get()).bytes.data(), bc1, sizeof bc1), 0);

    const uint8_t bc2[16]{0x0f, 0, 0, 0, 0, 0, 0, 0xf0, 0x00, 0xf8, 0x00, 0xf8, 0, 0, 0, 0};
    image = sample(make_texture(4, 4, Format::BC2, bytes_of(bc2)).get(), kPoint, 4, 4);
    EXPECT_COLOR(image.color(0, 0), kRed);
    EXPECT_COLOR(image.color(1, 0), {1, 0, 0, 0});
    EXPECT_COLOR(image.color(3, 3), kRed);

    const uint8_t bc3[16]{204, 51, 0b001, 0, 0, 0, 0, 0, 0x1f, 0x00, 0x1f, 0x00, 0, 0, 0, 0};
    image = sample(make_texture(4, 4, Format::BC3, bytes_of(bc3)).get(), kPoint, 4, 4);
    EXPECT_COLOR(image.color(0, 0), {0, 0, 1, 0.2f});
    EXPECT_COLOR(image.color(1, 0), {0, 0, 1, 0.8f});
}

TEST_P(Textures, CompressedLevelsAndPartialUpdates) {
    Ref<Texture> t = make_texture({.format = Format::BC1, .width = 16, .height = 16, .levels = 5});
    const auto solid = [](uint16_t c, int blocks) { std::vector<uint16_t> v; for (int i = 0; i < blocks; ++i) v.insert(v.end(), {c, c, 0, 0}); return v; };
    const uint16_t colors[5]{0xf800, 0x07e0, 0x001f, 0xffff, 0x0000};
    for (uint32_t l = 0; l < 5; ++l) {
        const uint32_t size = 16u >> l, blocks = (size + 3) / 4;
        const auto data = solid(colors[l], blocks * blocks);
        dev().update_texture(t.get(), {.level = l, .width = size, .height = size}, std::as_bytes(std::span(data)), blocks * 8);
    }
    // Two blocks from a wider source: rows of three blocks.
    auto patch = solid(0x001f, 6);
    dev().update_texture(t.get(), {.level = 0, .x = 4, .y = 8, .width = 8, .height = 4}, std::as_bytes(std::span(patch)), 24);
    const Color want[5]{kRed, kGreen, kBlue, kWhite, kBlack};
    SamplerDesc levels = kPoint;
    levels.mip = MipFilter::Nearest;
    for (uint32_t l = 0; l < 5; ++l) EXPECT_COLOR(sample(t.get(), levels, 4, 4, "textureLod(t, uv, " + std::to_string(l) + ".0)").color(0, 0), want[l]) << l;
    const Image top = sample(t.get(), kPoint, 16, 16, "textureLod(t, uv, 0.0)");
    EXPECT_COLOR(top.color(3, 8), kRed);
    EXPECT_COLOR(top.color(4, 8), kBlue);
    EXPECT_COLOR(top.color(11, 11), kBlue);
    EXPECT_COLOR(top.color(12, 11), kRed);
    EXPECT_COLOR(top.color(4, 12), kRed);
}

TEST_P(Textures, SwizzlesEmulateLuminanceAndAlpha) {
    const uint8_t v[4]{51, 102, 153, 204};
    struct { Format format; std::array<Swizzle, 4> swizzle; Color want; } cases[]{
        {Format::R8, {Swizzle::R, Swizzle::R, Swizzle::R, Swizzle::One}, {0.2f, 0.2f, 0.2f, 1}},     // L8
        {Format::R8, {Swizzle::Zero, Swizzle::Zero, Swizzle::Zero, Swizzle::R}, {0, 0, 0, 0.2f}},    // A8
        {Format::RG8, {Swizzle::R, Swizzle::R, Swizzle::R, Swizzle::G}, {0.2f, 0.2f, 0.2f, 0.4f}},   // A8L8
        {Format::BGRA8, {Swizzle::R, Swizzle::G, Swizzle::B, Swizzle::One}, {0.6f, 0.4f, 0.2f, 1}},  // X8R8G8B8
        {Format::RGBA8, {Swizzle::A, Swizzle::B, Swizzle::G, Swizzle::R}, {0.8f, 0.6f, 0.4f, 0.2f}},
    };
    for (const auto& c : cases) {
        Ref<Texture> t = make_texture({.format = c.format, .swizzle = c.swizzle});
        dev().update_texture(t.get(), {.width = 1, .height = 1}, std::as_bytes(std::span(v)).first(block_bytes(c.format)), block_bytes(c.format));
        EXPECT_COLOR(sample(t.get(), kPoint, 1, 1).color(0, 0), c.want);
    }
    // Drawing into such a texture is not swizzled.
    Ref<Texture> t = make_texture({.format = Format::BGRA8, .target = true, .swizzle = {Swizzle::R, Swizzle::G, Swizzle::B, Swizzle::One}});
    begin(t.get(), Load::Clear, {0.2f, 0.4f, 0.6f, 0.8f});
    dev().end_pass();
    EXPECT_COLOR(pixel(t.get(), 0, 0), {0.2f, 0.4f, 0.6f, 0.8f});
    EXPECT_COLOR(sample(t.get(), kPoint, 1, 1).color(0, 0), {0.2f, 0.4f, 0.6f, 1});
}

TEST_P(Textures, SrgbDecodingIsChosenPerBinding) {
    const uint8_t v[4]{128, 128, 128, 128};
    Ref<Texture> t = make_texture(1, 1, Format::RGBA8, bytes_of(v));
    EXPECT_COLOR(sample(t.get(), kPoint, 1, 1, "texture(t, uv)", "sampler2D", true).color(0, 0), {0.2159f, 0.2159f, 0.2159f, 0.502f}, 0.002f);
    EXPECT_COLOR(sample(t.get(), kPoint, 1, 1).color(0, 0), {0.502f, 0.502f, 0.502f, 0.502f}, 0.002f);
    const uint16_t block[4]{0x8410, 0x8410, 0, 0};
    EXPECT_NEAR(sample(make_texture(4, 4, Format::BC1, bytes_of(block)).get(), kPoint, 1, 1, "texture(t, uv)", "sampler2D", true).color(0, 0)[0], 0.231f, 0.006f);
    const float f[4]{0.5f, 0.5f, 0.5f, 0.5f};     // formats without such a variant ignore it
    EXPECT_COLOR(sample(make_texture(1, 1, Format::RGBA32F, bytes_of(f)).get(), kPoint, 1, 1, "texture(t, uv)", "sampler2D", true).color(0, 0), {0.5f, 0.5f, 0.5f, 0.5f});
}

TEST_P(Textures, CubeFacesInTheOrderOfDirect3D) {
    Ref<Texture> t = make_texture({.kind = TextureKind::Cube, .width = 2, .height = 2});
    for (uint32_t face = 0; face < 6; ++face) {
        uint8_t data[4][4]{};
        for (int i = 0; i < 4; ++i) { data[i][0] = uint8_t(face * 40); data[i][1] = uint8_t(i * 60); data[i][3] = 255; }
        dev().update_texture(t.get(), {.layer = face, .width = 2, .height = 2}, bytes_of(data), 8);
    }
    const char* const directions[6]{"vec3(1, 0, 0)", "vec3(-1, 0, 0)", "vec3(0, 1, 0)", "vec3(0, -1, 0)", "vec3(0, 0, 1)", "vec3(0, 0, -1)"};
    for (int face = 0; face < 6; ++face) EXPECT_NEAR(sample(t.get(), kPoint, 1, 1, "texture(t, " + std::string(directions[face]) + ")", "samplerCube").color(0, 0)[0], face * 40 / 255.f, 0.003f) << face;
    // +X looks along x with z to the left and y up: the top left texel is (1, 1, 1).
    EXPECT_NEAR(sample(t.get(), kPoint, 1, 1, "texture(t, vec3(1, 0.5, 0.5))", "samplerCube").color(0, 0)[1], 0.f, 0.003f);
    EXPECT_NEAR(sample(t.get(), kPoint, 1, 1, "texture(t, vec3(1, 0.5, -0.5))", "samplerCube").color(0, 0)[1], 60 / 255.f, 0.003f);
    EXPECT_NEAR(sample(t.get(), kPoint, 1, 1, "texture(t, vec3(1, -0.5, 0.5))", "samplerCube").color(0, 0)[1], 120 / 255.f, 0.003f);
}

TEST_P(Textures, VolumesAndArrays) {
    Ref<Texture> volume = make_texture({.kind = TextureKind::Tex3D, .format = Format::R8, .width = 2, .height = 2, .depth = 4});
    const uint8_t all[16]{0, 0, 0, 0, 80, 80, 80, 80, 160, 160, 160, 160, 240, 240, 240, 240};
    dev().update_texture(volume.get(), {.width = 2, .height = 2, .depth = 4}, bytes_of(all), 2);
    SamplerDesc linear;
    EXPECT_NEAR(sample(volume.get(), linear, 1, 1, "texture(t, vec3(0.5, 0.5, 0.25))", "sampler3D").color(0, 0)[0], 40 / 255.f, 0.003f);
    const uint8_t part[4]{255, 255, 255, 255};
    dev().update_texture(volume.get(), {.y = 1, .z = 1, .width = 2, .height = 1, .depth = 2}, bytes_of(part), 2);
    EXPECT_NEAR(sample(volume.get(), kPoint, 1, 1, "texture(t, vec3(0.5, 0.2, 0.4))", "sampler3D").color(0, 0)[0], 80 / 255.f, 0.003f);
    EXPECT_NEAR(sample(volume.get(), kPoint, 1, 1, "texture(t, vec3(0.5, 0.8, 0.4))", "sampler3D").color(0, 0)[0], 1.f, 0.003f);
    EXPECT_NEAR(sample(volume.get(), kPoint, 1, 1, "texture(t, vec3(0.5, 0.8, 0.9))", "sampler3D").color(0, 0)[0], 240 / 255.f, 0.003f);

    Ref<Texture> array = make_texture({.kind = TextureKind::Tex2DArray, .width = 1, .height = 1, .depth = 3});
    for (uint32_t layer = 0; layer < 3; ++layer) {
        const uint8_t v[4]{uint8_t(layer * 100), 0, 0, 255};
        dev().update_texture(array.get(), {.layer = layer, .width = 1, .height = 1}, bytes_of(v), 4);
    }
    EXPECT_NEAR(sample(array.get(), kPoint, 1, 1, "texture(t, vec3(0.5, 0.5, 2))", "sampler2DArray").color(0, 0)[0], 200 / 255.f, 0.003f);
}

TEST_P(Textures, AddressModes) {
    Ref<Texture> t = four_colors();
    const auto at = [&](Address a, const char* u, uint32_t border = 0) {
        SamplerDesc s = kPoint;
        s.u = s.v = a;
        s.border_argb = border;
        return sample(t.get(), s, 1, 1, "texture(t, vec2(" + std::string(u) + ", 0.25))").color(0, 0);
    };
    EXPECT_COLOR(at(Address::Wrap, "1.25"), kRed);
    EXPECT_COLOR(at(Address::Wrap, "-0.25"), kGreen);
    EXPECT_COLOR(at(Address::Mirror, "1.25"), kGreen);
    EXPECT_COLOR(at(Address::Mirror, "-0.25"), kRed);
    EXPECT_COLOR(at(Address::Mirror, "2.25"), kRed);
    EXPECT_COLOR(at(Address::Clamp, "1.25"), kGreen);
    EXPECT_COLOR(at(Address::Clamp, "-3.0"), kRed);
    EXPECT_COLOR(at(Address::MirrorOnce, "-0.75"), kGreen);
    EXPECT_COLOR(at(Address::MirrorOnce, "2.25"), kGreen);
    EXPECT_COLOR(at(Address::Border, "0.75"), kGreen);
    EXPECT_COLOR(at(Address::Border, "1.25", 0x00000000), kNone);
    EXPECT_COLOR(at(Address::Border, "1.25", 0xff000000), kBlack);
    EXPECT_COLOR(at(Address::Border, "1.25", 0xffffffff), kWhite);
    const Color custom = at(Address::Border, "-0.25", 0x80ff0040);
    EXPECT_TRUE(near(custom, {1, 0, 0.251f, 0.502f}) || near(custom, kWhite) || near(custom, kBlack) || near(custom, kNone));
}

TEST_P(Textures, FiltersLevelsAndBias) {
    Ref<Texture> t = make_texture({.width = 8, .height = 8, .levels = 4});
    for (uint32_t l = 0; l < 4; ++l) {
        std::vector<uint8_t> v;
        for (uint32_t i = 0; i < (8u >> l) * (8u >> l); ++i) v.insert(v.end(), {uint8_t(l * 80), uint8_t(i % (8u >> l) % 2 * 255), 0, 255});
        dev().update_texture(t.get(), {.level = l, .width = 8u >> l, .height = 8u >> l}, std::as_bytes(std::span(v)), (8u >> l) * 4);
    }
    const auto level = [&](SamplerDesc s, uint32_t size) { return sample(t.get(), s, size, size).color(size / 2, size / 2)[0] * 255 / 80; };
    SamplerDesc s = kPoint;
    EXPECT_NEAR(level(s, 2), 0, 0.02f);                                // MipFilter::None
    s.max_level = 2;
    EXPECT_NEAR(level(s, 8), 2, 0.02f);                                // only the most detailed allowed one
    s.max_level = 0;
    s.mip = MipFilter::Nearest;
    EXPECT_NEAR(level(s, 8), 0, 0.02f);
    EXPECT_NEAR(level(s, 4), 1, 0.02f);
    EXPECT_NEAR(level(s, 2), 2, 0.02f);
    s.lod_bias = 1;
    EXPECT_NEAR(level(s, 4), 2, 0.02f);
    s.lod_bias = -1;
    EXPECT_NEAR(level(s, 4), 0, 0.02f);
    s.lod_bias = 0;
    s.max_level = 2;
    EXPECT_NEAR(level(s, 8), 2, 0.02f);
    s.max_level = 0;
    s.mip = MipFilter::Linear;
    s.lod_bias = 0.5f;
    EXPECT_NEAR(level(s, 8), 0.5f, 0.05f);
    // Minification and magnification have their own filters, also without mip levels.
    SamplerDesc mixed{.min = Filter::Linear, .mag = Filter::Nearest};
    EXPECT_NEAR(sample(t.get(), mixed, 32, 32).color(3, 3)[1], 0.f, 0.003f);
    const float middle = sample(t.get(), mixed, 4, 4).color(1, 1)[1];  // halfway between two texels
    EXPECT_NEAR(middle, 0.5f, 0.02f);
    SamplerDesc aniso{.min = Filter::Linear, .mag = Filter::Linear, .mip = MipFilter::Linear, .anisotropy = 16};
    // Stretched along x: an isotropic filter takes a coarse level, an anisotropic one stays near level 0.
    const std::string slanted = "texture(t, vec2(uv.x * 0.125, uv.y))";
    const float iso = sample(t.get(), {.min = Filter::Linear, .mag = Filter::Linear, .mip = MipFilter::Linear}, 2, 2, slanted).color(1, 1)[0];
    EXPECT_LT(sample(t.get(), aniso, 2, 2, slanted).color(1, 1)[0], iso - 0.2f);
}

TEST_P(Textures, DepthComparisonAndRawDepth) {
    for (const Format format : {Format::D16, Format::D24S8, Format::D32F, Format::D32FS8}) {
        Ref<Texture> depth = make_target(2, 2, format);
        begin(nullptr, Load::Load, kNone, depth.get(), Load::Clear, 0.5f);
        dev().end_pass();
        EXPECT_NEAR(sample(depth.get(), kPoint, 1, 1, "texture(t, uv).r").color(0, 0)[0], 0.5f, 1e-4) << int(format);
        const auto lit = [&](Compare c, const char* z) {
            SamplerDesc s{.compare = true, .compare_op = c};
            return sample(depth.get(), s, 1, 1, "texture(t, vec3(uv, " + std::string(z) + "))", "sampler2DShadow").color(0, 0)[0];
        };
        EXPECT_EQ(lit(Compare::LessEqual, "0.4"), 1);
        EXPECT_EQ(lit(Compare::LessEqual, "0.6"), 0);
        EXPECT_EQ(lit(Compare::Greater, "0.6"), 1);
        EXPECT_EQ(lit(Compare::Greater, "0.4"), 0);
        EXPECT_EQ(lit(Compare::Always, "0.9"), 1);
    }
}

TEST_P(Textures, ReadOnlyDepthTargetCanBeSampled) {
    Ref<Texture> t = make_target(8, 8), depth = make_target(8, 8, Format::D24S8);
    begin(t.get(), Load::Clear, kNone, depth.get());
    rectangle(-1, -1, 0, 1, kRed, 0.25f, {.depth_test = true, .depth_write = true});
    dev().set_texture(0, depth.get(), kPoint);
    PipelineDesc s{.depth_test = true, .depth_write = false, .depth_compare = Compare::Less}; // the triangle is at 0.5
    full_screen("layout(XMN_TEX(0)) uniform sampler2D t; layout(location = 0) in vec2 uv; layout(location = 0) out vec4 o; void main() { o = vec4(0, texture(t, uv).r, 0, 1); }", s);
    rectangle(-1, -1, 1, 0, kBlue, 0.1f, {.depth_test = true, .depth_write = true});          // and written again
    dev().end_pass();
    const Image image = read(t.get());
    EXPECT_COLOR(image.color(1, 1), kRed);
    EXPECT_COLOR(image.color(6, 1), kGreen);
    EXPECT_COLOR(image.color(6, 6), kBlue);
    EXPECT_NEAR(*read(depth.get()).at<float>(6, 6), 0.1f, 1e-5);
}

TEST_P(Textures, UnsetAndUnsuitableTexturesReadOpaqueBlack) {
    EXPECT_COLOR(sample(nullptr, kPoint, 1, 1).color(0, 0), kBlack);
    EXPECT_COLOR(sample(nullptr, kPoint, 1, 1, "texture(t, vec3(0, 0, 1))", "samplerCube").color(0, 0), kBlack);
    EXPECT_COLOR(sample(nullptr, kPoint, 1, 1, "texture(t, vec3(0.5))", "sampler3D").color(0, 0), kBlack);
    // A 2D texture where the shader wants a cube: defined and harmless, the colour is black.
    EXPECT_COLOR(sample(four_colors().get(), kPoint, 1, 1, "texture(t, vec3(0, 0, 1))", "samplerCube").color(0, 0), kBlack);
}

TEST_P(Textures, UpdatesOfPartsKeepTheRest) {
    std::vector<uint8_t> base(16 * 16 * 4, 255);
    Ref<Texture> t = make_texture(16, 16, Format::RGBA8, std::as_bytes(std::span(base)));
    std::vector<uint8_t> patch(7 * 5 * 4, 0);      // rows of 7 texels, 3 of them used
    for (int y = 0; y < 5; ++y) for (int x = 0; x < 3; ++x) patch[(y * 7 + x) * 4 + 1] = patch[(y * 7 + x) * 4 + 3] = 255;
    dev().update_texture(t.get(), {.x = 5, .y = 6, .width = 3, .height = 5}, std::as_bytes(std::span(patch)), 28);
    const Image image = read(t.get());
    for (uint32_t y = 0; y < 16; ++y)
        for (uint32_t x = 0; x < 16; ++x) ASSERT_COLOR(image.color(x, y), x >= 5 && x < 8 && y >= 6 && y < 11 ? kGreen : kWhite) << x << "," << y;
    const std::vector<std::byte> part = dev().read_texture(t.get(), {.x = 7, .y = 10, .width = 2, .height = 1});
    ASSERT_EQ(part.size(), 8u);
    EXPECT_EQ(int(part[0]), 0);
    EXPECT_EQ(int(part[4]), 255);
}

TEST_P(Textures, BlitsScaleConvertAndCopy) {
    Ref<Texture> t = four_colors();
    Ref<Texture> big = make_target(8, 8, Format::RGBA16F);
    dev().blit_texture(t.get(), {.width = 2, .height = 2}, big.get(), {.width = 8, .height = 8}, Filter::Nearest);
    Image image = read(big.get());
    EXPECT_COLOR(image.color(3, 3), kRed);
    EXPECT_COLOR(image.color(4, 3), kGreen);
    EXPECT_COLOR(image.color(3, 4), kBlue);
    EXPECT_COLOR(image.color(4, 4), kWhite);
    Ref<Texture> small = make_target(4, 4, Format::BGRA8);
    dev().clear_texture(small.get(), kNone);
    dev().blit_texture(big.get(), {.width = 8, .height = 8}, small.get(), {.x = 1, .y = 1, .width = 1, .height = 1}, Filter::Linear);
    image = read(small.get());
    EXPECT_COLOR(image.color(1, 1), {0.5f, 0.5f, 0.5f, 1}, 0.01f);
    EXPECT_COLOR(image.color(0, 0), kNone);
    dev().copy_texture(big.get(), {.x = 3, .y = 3, .width = 2, .height = 2}, big.get(), {.x = 0, .y = 6, .width = 2, .height = 2}); // within one texture
    image = read(big.get());
    EXPECT_COLOR(image.color(0, 6), kRed);
    EXPECT_COLOR(image.color(1, 7), kWhite);

    Ref<Texture> depth = make_target(8, 8, Format::D24S8), copy = make_target(8, 8, Format::D24S8);
    dev().clear_texture(depth.get(), {0.25f, 0, 0, 0});
    dev().copy_texture(depth.get(), {.width = 8, .height = 8}, copy.get(), {.width = 8, .height = 8});
    EXPECT_NEAR(*read(copy.get()).at<float>(5, 5), 0.25f, 1e-6);
}

TEST_P(Textures, CopiesBetweenLevelsLayersAndCompressedTextures) {
    Ref<Texture> t = make_texture({.width = 4, .height = 4, .levels = 2});
    dev().clear_texture(t.get(), kRed);
    Ref<Texture> green = make_target(2, 2);
    dev().clear_texture(green.get(), kGreen);
    dev().copy_texture(green.get(), {.width = 2, .height = 2}, t.get(), {.level = 1, .width = 2, .height = 2});
    EXPECT_COLOR(read(t.get(), 0).color(3, 3), kRed);
    EXPECT_COLOR(read(t.get(), 1).color(1, 1), kGreen);
    dev().copy_texture(t.get(), {.level = 1, .width = 1, .height = 2}, t.get(), {.x = 2, .y = 2, .width = 1, .height = 2});
    EXPECT_COLOR(read(t.get(), 0).color(2, 3), kGreen);
    EXPECT_COLOR(read(t.get(), 0).color(3, 3), kRed);

    Ref<Texture> cube = make_texture({.kind = TextureKind::Cube, .width = 2, .height = 2});
    dev().clear_texture(cube.get(), kBlue);
    dev().copy_texture(green.get(), {.width = 2, .height = 2}, cube.get(), {.layer = 4, .width = 2, .height = 2});
    EXPECT_COLOR(read(cube.get(), 0, 3).color(0, 0), kBlue);
    EXPECT_COLOR(read(cube.get(), 0, 4).color(0, 0), kGreen);

    const uint16_t blocks[8]{0xf800, 0xf800, 0, 0, 0x001f, 0x001f, 0, 0};
    Ref<Texture> from = make_texture(8, 4, Format::BC1, bytes_of(blocks)), to = make_texture(8, 4, Format::BC1, bytes_of(blocks));
    dev().copy_texture(from.get(), {.x = 4, .width = 4, .height = 4}, to.get(), {.width = 4, .height = 4});
    EXPECT_COLOR(sample(to.get(), kPoint, 8, 4).color(1, 1), kBlue);
}

TEST_P(Textures, GeneratedLevels) {
    Ref<Texture> t = make_texture({.width = 4, .height = 4, .levels = 3});
    uint8_t v[16][4]{};
    for (int i = 0; i < 16; ++i) { v[i][0] = i % 4 < 2 ? 255 : 0; v[i][1] = i % 2 ? 255 : 0; v[i][3] = 255; }
    dev().update_texture(t.get(), {.width = 4, .height = 4}, bytes_of(v), 16);
    dev().generate_mips(t.get());
    const Image one = read(t.get(), 1);
    EXPECT_COLOR(one.color(0, 0), {1, 0.5f, 0, 1}, 0.01f);
    EXPECT_COLOR(one.color(1, 1), {0, 0.5f, 0, 1}, 0.01f);
    EXPECT_COLOR(read(t.get(), 2).color(0, 0), {0.5f, 0.5f, 0, 1}, 0.01f);
    EXPECT_COLOR(sample(t.get(), {.mip = MipFilter::Nearest}, 1, 1, "textureLod(t, uv, 2.0)").color(0, 0), {0.5f, 0.5f, 0, 1}, 0.01f);
}

TEST_P(Textures, ClearTexture) {
    Ref<Texture> t = make_texture({.kind = TextureKind::Tex2DArray, .format = Format::RGBA16F, .width = 4, .height = 4, .depth = 2, .levels = 2});
    dev().clear_texture(t.get(), {0.25f, 2, -1, 0.5f});
    EXPECT_COLOR(read(t.get(), 1, 1).color(1, 1), {0.25f, 2, -1, 0.5f});
    EXPECT_COLOR(read(t.get(), 0, 0).color(3, 3), {0.25f, 2, -1, 0.5f});
    Ref<Texture> d = make_target(4, 4, Format::D32F);
    dev().clear_texture(d.get(), {0.125f, 0, 0, 0});
    EXPECT_NEAR(*read(d.get()).at<float>(1, 1), 0.125f, 1e-6);
}

TEST_P(Textures, MultisampledTexturesCanBeReadAndFetched) {
    if (dev().info().max_samples < 4) GTEST_SKIP() << "no multisampling";
    Ref<Texture> t = make_target(4, 4, Format::RGBA8, 4);
    begin(t.get(), Load::Clear, kGreen);
    dev().end_pass();
    EXPECT_COLOR(read(t.get()).color(2, 2), kGreen);
    EXPECT_COLOR(sample(t.get(), kPoint, 4, 4, "texelFetch(t, ivec2(uv * 4.0), 3)", "sampler2DMS").color(1, 2), kGreen);
}

TEST_P(Textures, CreationErrorsAreReported) {
    EXPECT_FALSE(dev().create_texture({.width = 1u << 20, .height = 4}));
    EXPECT_FALSE(dev().last_error().empty());
    EXPECT_FALSE(dev().create_texture({.width = 0, .height = 4}));
    EXPECT_FALSE(dev().create_texture({.format = Format::None, .width = 4, .height = 4}));
}
} // namespace
} // namespace xmn::gpu::test
