// Passes, clears, fixed state, vertex input, rasterisation.
#include <algorithm>
#include <cmath>
#include <functional>
#include "harness.h"

namespace xmn::gpu::test {
namespace {
class Draw : public GpuTest {};
XMN_GPU_TESTS(Draw);

constexpr Color kRed{1, 0, 0, 1}, kGreen{0, 1, 0, 1}, kBlue{0, 0, 1, 1}, kBlack{0, 0, 0, 1}, kNone{0, 0, 0, 0};

TEST_P(Draw, ClearsEveryTargetWithItsOwnColour) {
    std::array<Ref<Texture>, kMaxTargets> t;
    PassDesc p;
    for (uint32_t i = 0; i < kMaxTargets; ++i) {
        t[i] = make_target(8, 4, i == 2 ? Format::RGBA16F : Format::RGBA8);
        p.color[i] = {.texture = t[i].get(), .load = Load::Clear};
        p.clear_color[i] = {i * 0.2f, 0.4f, 0.6f, 1};
    }
    dev().begin_pass(p);
    dev().end_pass();
    for (uint32_t i = 0; i < kMaxTargets; ++i) {
        const Image image = read(t[i].get());
        EXPECT_COLOR(image.color(0, 0), {i * 0.2f, 0.4f, 0.6f, 1});
        EXPECT_COLOR(image.color(7, 3), {i * 0.2f, 0.4f, 0.6f, 1});
    }
}

TEST_P(Draw, LoadKeepsTheOldPicture) {
    Ref<Texture> t = make_target(8, 8);
    begin(t.get(), Load::Clear, kRed);
    dev().end_pass();
    begin(t.get(), Load::Load);
    rectangle(-1, -1, 0, 1, kGreen);
    dev().end_pass();
    const Image image = read(t.get());
    EXPECT_COLOR(image.color(1, 4), kGreen);
    EXPECT_COLOR(image.color(6, 4), kRed);
}

TEST_P(Draw, ClearAttachmentsRespectsRectangleAndScissor) {
    Ref<Texture> a = make_target(16, 16), b = make_target(16, 16), depth = make_target(16, 16, Format::D24S8);
    PassDesc p;
    p.color[0] = {.texture = a.get(), .load = Load::Clear};
    p.color[1] = {.texture = b.get(), .load = Load::Clear};
    p.clear_color[0] = p.clear_color[1] = kBlack;
    p.depth = {.texture = depth.get(), .load = Load::Clear};
    p.stencil_load = Load::Clear;
    dev().begin_pass(p);
    dev().clear_attachments(1, kRed, false, 0, false, 0, {4, 4, 8, 8});          // only the first target
    dev().clear_attachments(0, {}, true, 0.25f, false, 0, {0, 0, 16, 2});        // only depth
    dev().set_scissor({0, 0, 16, 6});
    dev().clear_attachments(2, kGreen, false, 0, false, 0, {-5, 4, 100, 100});   // cut by scissor and target
    dev().end_pass();
    const Image ia = read(a.get()), ib = read(b.get()), id = read(depth.get());
    EXPECT_COLOR(ia.color(4, 4), kRed);
    EXPECT_COLOR(ia.color(11, 11), kRed);
    EXPECT_COLOR(ia.color(3, 4), kBlack);
    EXPECT_COLOR(ia.color(12, 11), kBlack);
    EXPECT_COLOR(ia.color(4, 12), kBlack);
    EXPECT_COLOR(ib.color(0, 3), kBlack);
    EXPECT_COLOR(ib.color(0, 4), kGreen);
    EXPECT_COLOR(ib.color(15, 5), kGreen);
    EXPECT_COLOR(ib.color(15, 6), kBlack);
    EXPECT_NEAR(*id.at<float>(3, 1), 0.25f, 1e-6);
    EXPECT_NEAR(*id.at<float>(3, 2), 1.f, 1e-6);
}

TEST_P(Draw, ClearOfTheWholeTargetAtTheStartOfAPass) {
    Ref<Texture> t = make_target(8, 8), depth = make_target(8, 8, Format::D24S8);
    begin(t.get(), Load::Discard, kNone, depth.get(), Load::Discard);
    dev().clear_attachments(1, kBlue, true, 0.5f, true, 3, {0, 0, 8, 8});
    PipelineDesc s{.depth_test = true, .depth_compare = Compare::Less, .stencil = true};
    s.front.compare = s.back.compare = Compare::Equal;
    dev().set_stencil_reference(3);
    rectangle(-1, -1, 0, 1, kRed, 0.4f, s);
    rectangle(0, -1, 1, 1, kGreen, 0.6f, s);     // behind the cleared depth
    dev().end_pass();
    EXPECT_COLOR(pixel(t.get(), 1, 1), kRed);
    EXPECT_COLOR(pixel(t.get(), 6, 1), kBlue);
}

TEST_P(Draw, PassWithoutDrawsStillClears) {
    Ref<Texture> t = make_target(4, 4);
    begin(t.get(), Load::Load);
    dev().clear_attachments(1, kGreen, false, 0, false, 0, {0, 0, 4, 4});
    dev().end_pass();
    EXPECT_COLOR(pixel(t.get(), 3, 3), kGreen);
}

TEST_P(Draw, YPointsUpAndTheOriginOfTargetsIsTopLeft) {
    Ref<Texture> t = make_target(8, 8);
    begin(t.get());
    rectangle(-1, 0, 0, 1, kRed);                 // left, upper half
    dev().end_pass();
    const Image image = read(t.get());
    EXPECT_COLOR(image.color(0, 0), kRed);
    EXPECT_COLOR(image.color(3, 3), kRed);
    EXPECT_COLOR(image.color(4, 0), kNone);
    EXPECT_COLOR(image.color(0, 4), kNone);
    // Sampling what was drawn keeps the direction.
    const Image copy = sample(t.get(), {.min = Filter::Nearest, .mag = Filter::Nearest}, 8, 8);
    EXPECT_COLOR(copy.color(0, 0), kRed);
    EXPECT_COLOR(copy.color(0, 7), kNone);
}

TEST_P(Draw, ScissorAndViewportAreInPixelsFromTheTopLeft) {
    Ref<Texture> t = make_target(16, 16);
    begin(t.get());
    dev().set_scissor({2, 1, 3, 4});
    rectangle(-1, -1, 1, 1, kRed);
    dev().set_scissor({0, 0, 16, 16});
    dev().set_viewport({8, 2, 4, 6, 0, 1});
    rectangle(-1, -1, 1, 1, kGreen);
    dev().end_pass();
    const Image image = read(t.get());
    for (uint32_t y = 0; y < 16; ++y)
        for (uint32_t x = 0; x < 16; ++x) {
            const bool red = x >= 2 && x < 5 && y >= 1 && y < 5, green = x >= 8 && x < 12 && y >= 2 && y < 8;
            ASSERT_COLOR(image.color(x, y), red ? kRed : green ? kGreen : kNone) << x << "," << y;
        }
}

TEST_P(Draw, FractionalViewportOffsetsMoveTheEdges) {
    // Direct3D 9 puts pixel centres on whole numbers; the front end moves the viewport by half a pixel to get the same coverage.
    for (const float offset : {0.f, 0.25f, 0.5f, 0.75f}) {
        Ref<Texture> t = make_target(16, 16);
        begin(t.get());
        dev().set_viewport({offset, offset, 16, 16, 0, 1});
        const auto clip = [](float pixel) { return pixel / 8 - 1; };
        rectangle(clip(4.3f), -clip(9.3f), clip(9.3f), -clip(4.3f), kRed);
        dev().end_pass();
        const Image image = read(t.get());
        const auto inside = [&](uint32_t p) { return p + 0.5f > 4.3f + offset && p + 0.5f < 9.3f + offset; };
        for (uint32_t i = 0; i < 16; ++i) {
            EXPECT_COLOR(image.color(i, 6), inside(i) ? kRed : kNone) << "x " << i << " offset " << offset;
            EXPECT_COLOR(image.color(6, i), inside(i) ? kRed : kNone) << "y " << i << " offset " << offset;
        }
    }
}

TEST_P(Draw, EdgesThroughPixelCentresFollowTheTopLeftRule) {
    Ref<Texture> t = make_target(16, 16);
    begin(t.get());
    const auto clip = [](float pixel) { return pixel / 8 - 1; };
    rectangle(clip(4.5f), -clip(8.5f), clip(8.5f), -clip(4.5f), kRed);
    dev().end_pass();
    const Image image = read(t.get());
    EXPECT_COLOR(image.color(4, 6), kRed);
    EXPECT_COLOR(image.color(8, 6), kNone);
    EXPECT_COLOR(image.color(6, 4), kRed);
    EXPECT_COLOR(image.color(6, 8), kNone);
}

TEST_P(Draw, DepthRangeOfTheViewport) {
    Ref<Texture> t = make_target(4, 4), depth = make_target(4, 4, Format::D32F);
    begin(t.get(), Load::Clear, kNone, depth.get());
    dev().set_viewport({0, 0, 4, 4, 0.2f, 0.6f});
    rectangle(-1, -1, 1, 1, kRed, 0.5f, {.depth_test = true, .depth_write = true});
    dev().end_pass();
    EXPECT_NEAR(*read(depth.get()).at<float>(1, 1), 0.4f, 1e-5);
}

TEST_P(Draw, CullingRemovesTheNamedWinding) {
    struct { Cull cull; bool clockwise, counter; } cases[]{{Cull::None, true, true}, {Cull::Clockwise, false, true}, {Cull::CounterClockwise, true, false}};
    for (const auto& c : cases) {
        Ref<Texture> t = make_target(8, 8);
        begin(t.get());
        rectangle(-1, -1, 0, 1, kRed, 0.5f, {.cull = c.cull});   // clockwise on the screen
        rectangle(1, -1, 0, 1, kGreen, 0.5f, {.cull = c.cull});  // mirrored
        dev().end_pass();
        const Image image = read(t.get());
        EXPECT_COLOR(image.color(1, 4), c.clockwise ? kRed : kNone) << int(c.cull);
        EXPECT_COLOR(image.color(6, 4), c.counter ? kGreen : kNone) << int(c.cull);
    }
}

TEST_P(Draw, EveryBlendFactorAndOperation) {
    const Color src{0.8f, 0.3f, 0.5f, 0.6f}, dst{0.2f, 0.7f, 0.4f, 0.25f}, constant{0.3f, 0.9f, 0.1f, 0.45f};
    const auto factor = [&](Blend b, int c) -> float {
        switch (b) {
        case Blend::Zero: return 0;
        case Blend::One: return 1;
        case Blend::SrcColor: return src[c];
        case Blend::InvSrcColor: return 1 - src[c];
        case Blend::SrcAlpha: return src[3];
        case Blend::InvSrcAlpha: return 1 - src[3];
        case Blend::DstAlpha: return dst[3];
        case Blend::InvDstAlpha: return 1 - dst[3];
        case Blend::DstColor: return dst[c];
        case Blend::InvDstColor: return 1 - dst[c];
        case Blend::SrcAlphaSaturate: return c == 3 ? 1 : std::min(src[3], 1 - dst[3]);
        case Blend::Constant: return constant[c];
        case Blend::InvConstant: return 1 - constant[c];
        }
        return 0;
    };
    const auto result = [&](Blend s, Blend d, BlendOp op, int c) -> float {
        const float a = src[c] * factor(s, c), b = dst[c] * factor(d, c);
        switch (op) {
        case BlendOp::Add: return a + b;
        case BlendOp::Subtract: return a - b;
        case BlendOp::ReverseSubtract: return b - a;
        case BlendOp::Min: return std::min(src[c], dst[c]);
        case BlendOp::Max: return std::max(src[c], dst[c]);
        }
        return 0;
    };
    struct Case { BlendTarget blend; };
    std::vector<Case> cases;
    for (int op = 0; op < 5; ++op)
        for (int s = 0; s < 13; ++s)
            for (int d = 0; d < 13; ++d) {
                if (Blend(d) == Blend::SrcAlphaSaturate) continue; // not a destination factor in Direct3D 9
                if (op && d != (s + op) % 13) continue;            // every pair of factors with one operation; a software driver compiles each
                BlendTarget b{.enable = true, .src = Blend(s), .dst = Blend(d), .src_alpha = Blend((s + 4) % 13), .dst_alpha = Blend(d == 6 ? 0 : (d + 3) % 13), .op = BlendOp(op), .op_alpha = BlendOp((op + d) % 5)};
                if (b.dst_alpha == Blend::SrcAlphaSaturate) b.dst_alpha = Blend::One;
                cases.push_back({b});
            }
    for (const Format format : {Format::RGBA8, Format::RGBA16F}) {
        Ref<Texture> t = make_target(32, 32, format);
        begin(t.get(), Load::Clear, dst);
        dev().set_blend_constant(constant);
        ASSERT_LE(cases.size(), 32u * 32);
        const size_t step = format == Format::RGBA8 ? 1 : 5;
        for (size_t i = 0; i < cases.size(); i += step) {
            PipelineDesc p;
            p.blend[0] = cases[i].blend;
            dev().set_scissor({int(i % 32), int(i / 32), 1, 1});
            rectangle(-1, -1, 1, 1, src, 0.5f, p);
        }
        dev().end_pass();
        const Image image = read(t.get());
        for (size_t i = 0; i < cases.size(); i += step) {
            const BlendTarget& b = cases[i].blend;
            Color want;
            for (int c = 0; c < 4; ++c) {
                want[c] = c < 3 ? result(b.src, b.dst, b.op, c) : result(b.src_alpha, b.dst_alpha, b.op_alpha, c);
                if (format == Format::RGBA8) want[c] = std::clamp(want[c], 0.f, 1.f);
            }
            ASSERT_COLOR(image.color(i % 32, i / 32), want, 0.009f)
                << "src " << int(b.src) << " dst " << int(b.dst) << " op " << int(b.op) << " alpha " << int(b.src_alpha) << " " << int(b.dst_alpha) << " " << int(b.op_alpha);
        }
    }
}

TEST_P(Draw, DiscardedPixelsLeaveNoTrace) {
    Ref<Texture> t = make_target(4, 4), depth = make_target(4, 4, Format::D24S8);
    begin(t.get(), Load::Clear, kBlue, depth.get());
    full_screen("layout(location = 0) in vec2 uv; layout(location = 0) out vec4 o; void main() { if (uv.x < 0.5) discard; o = vec4(1, 0, 0, 1); }",
                {.depth_test = true, .depth_write = true});
    dev().end_pass();
    EXPECT_COLOR(pixel(t.get(), 1, 1), kBlue);
    EXPECT_COLOR(pixel(t.get(), 2, 1), kRed);
    EXPECT_NEAR(*read(depth.get()).at<float>(1, 1), 1.f, 1e-6);
    EXPECT_NEAR(*read(depth.get()).at<float>(2, 1), 0.5f, 1e-6);
}

TEST_P(Draw, WriteMasksAndBlendingPerTarget) {
    Ref<Texture> a = make_target(4, 4), b = make_target(4, 4);
    PassDesc p;
    p.color[0] = {.texture = a.get(), .load = Load::Clear};
    p.color[1] = {.texture = b.get(), .load = Load::Clear};
    p.clear_color[0] = p.clear_color[1] = {0.5f, 0.5f, 0.5f, 0.5f};
    dev().begin_pass(p);
    PipelineDesc s;
    s.blend[0].write_mask = 0b1001;
    s.blend[1] = {.enable = true, .src = Blend::One, .dst = Blend::One, .src_alpha = Blend::Zero, .dst_alpha = Blend::One};
    full_screen("layout(location = 0) out vec4 a; layout(location = 1) out vec4 b; void main() { a = vec4(1); b = vec4(0.25, 0, 0.25, 1); }", s);
    dev().end_pass();
    EXPECT_COLOR(pixel(a.get(), 1, 1), {1, 0.5f, 0.5f, 1});
    EXPECT_COLOR(pixel(b.get(), 1, 1), {0.75f, 0.5f, 0.75f, 0.5f});
}

TEST_P(Draw, DepthComparisons) {
    const std::function<bool(float, float)> pass[]{[](float, float) { return false; }, std::less<>(), std::equal_to<>(), std::less_equal<>(), std::greater<>(), std::not_equal_to<>(), std::greater_equal<>(), [](float, float) { return true; }};
    for (const Format format : {Format::D16, Format::D24S8, Format::D32F, Format::D32FS8}) {
        Ref<Texture> t = make_target(8, 3), depth = make_target(8, 3, format);
        begin(t.get(), Load::Clear, kNone, depth.get(), Load::Clear, 0.5f);
        const float z[3]{0.25f, 0.5f, 0.75f};
        for (int c = 0; c < 8; ++c)
            for (int i = 0; i < 3; ++i) {
                dev().set_scissor({c, i, 1, 1});
                rectangle(-1, -1, 1, 1, kRed, 0.5f, {.depth_test = true, .depth_write = true, .depth_compare = Compare::Always}); // the rounding of the format
                rectangle(-1, -1, 1, 1, kGreen, z[i], {.depth_test = true, .depth_write = i != 0, .depth_compare = Compare(c)});
            }
        dev().end_pass();
        const Image image = read(t.get()), id = read(depth.get());
        for (int c = 0; c < 8; ++c)
            for (int i = 0; i < 3; ++i) {
                const bool p = pass[c](z[i], 0.5f);
                EXPECT_COLOR(image.color(c, i), p ? kGreen : kRed) << "compare " << c << " z " << z[i] << " format " << int(format);
                EXPECT_NEAR(*id.at<float>(c, i), p && i != 0 ? z[i] : 0.5f, 1e-4) << "compare " << c << " z " << z[i];
            }
    }
}

TEST_P(Draw, StencilOperationsOnBothFaces) {
    const auto apply = [](StencilOp op, uint8_t v, uint8_t ref) -> uint8_t {
        switch (op) {
        case StencilOp::Keep: return v;
        case StencilOp::Zero: return 0;
        case StencilOp::Replace: return ref;
        case StencilOp::IncrementClamp: return v == 255 ? 255 : v + 1;
        case StencilOp::DecrementClamp: return v == 0 ? 0 : v - 1;
        case StencilOp::Invert: return ~v;
        case StencilOp::IncrementWrap: return v + 1;
        case StencilOp::DecrementWrap: return v - 1;
        }
        return 0;
    };
    const uint8_t starts[]{0, 5, 255};
    constexpr uint8_t ref = 7;
    // Columns: operation. Rows: start value, twice (clockwise, counterclockwise faces with different operations).
    Ref<Texture> t = make_target(8, 6), depth = make_target(8, 6, Format::D24S8);
    begin(t.get(), Load::Clear, kNone, depth.get());
    for (int i = 0; i < 6; ++i) dev().clear_attachments(0, {}, false, 0, true, starts[i % 3], {0, i, 8, 1});
    dev().set_stencil_reference(ref);
    PipelineDesc quiet;
    quiet.blend[0].write_mask = 0;
    for (int o = 0; o < 8; ++o) {
        PipelineDesc p = quiet;
        p.stencil = true;
        p.front = {.fail = StencilOp::Invert, .depth_fail = StencilOp::Invert, .pass = StencilOp(o)};
        p.back = {.fail = StencilOp::Invert, .depth_fail = StencilOp::Invert, .pass = StencilOp((o + 3) % 8)};
        for (int i = 0; i < 6; ++i) {
            dev().set_scissor({o, i, 1, 1});
            i < 3 ? rectangle(-1, -1, 1, 1, kRed, 0.5f, p) : rectangle(1, -1, -1, 1, kRed, 0.5f, p);
        }
    }
    PipelineDesc check;
    check.stencil = true;
    check.front.compare = check.back.compare = Compare::Equal;
    for (int o = 0; o < 8; ++o)
        for (int i = 0; i < 6; ++i) {
            dev().set_scissor({o, i, 1, 1});
            dev().set_stencil_reference(apply(StencilOp(i < 3 ? o : (o + 3) % 8), starts[i % 3], ref));
            rectangle(-1, -1, 1, 1, kGreen, 0.5f, check);
        }
    dev().end_pass();
    const Image image = read(t.get());
    for (int o = 0; o < 8; ++o)
        for (int i = 0; i < 6; ++i) EXPECT_COLOR(image.color(o, i), kGreen) << "operation " << o << " row " << i;
}

TEST_P(Draw, StencilFailDepthFailCompareAndMasks) {
    Ref<Texture> t = make_target(8, 2), depth = make_target(8, 2, Format::D24S8);
    begin(t.get(), Load::Clear, kNone, depth.get(), Load::Clear, 0.5f);
    dev().clear_attachments(0, {}, false, 0, true, 0x35, {0, 0, 8, 2});
    PipelineDesc p;
    p.depth_test = true;
    p.stencil = true;
    p.stencil_read = 0x0f;
    p.stencil_write = 0xf0;
    p.front = p.back = {.fail = StencilOp::Zero, .depth_fail = StencilOp::Invert, .pass = StencilOp::Replace, .compare = Compare::Less}; // ref & mask < value & mask
    dev().set_scissor({0, 0, 1, 2}); dev().set_stencil_reference(0xa4); rectangle(-1, -1, 1, 1, kRed, 0.25f, p);  // 4 < 5: pass, writes 0xa5
    dev().set_scissor({1, 0, 1, 2}); dev().set_stencil_reference(0xa4); rectangle(-1, -1, 1, 1, kRed, 0.75f, p);  // depth fails: 0xc5
    dev().set_scissor({2, 0, 1, 2}); dev().set_stencil_reference(0xa5); rectangle(-1, -1, 1, 1, kRed, 0.25f, p);  // fails: 0x05
    PipelineDesc check;
    check.stencil = true;
    check.front.compare = check.back.compare = Compare::Equal;
    const uint8_t want[]{0xa5, 0xc5, 0x05, 0x35};
    for (int i = 0; i < 4; ++i) {
        dev().set_scissor({i, 1, 1, 1});
        dev().set_stencil_reference(want[i]);
        rectangle(-1, -1, 1, 1, kGreen, 0.5f, check);
    }
    dev().end_pass();
    const Image image = read(t.get());
    EXPECT_COLOR(image.color(0, 0), kRed);
    EXPECT_COLOR(image.color(1, 0), kNone);
    EXPECT_COLOR(image.color(2, 0), kNone);
    for (int i = 0; i < 4; ++i) EXPECT_COLOR(image.color(i, 1), kGreen) << i;
}

TEST_P(Draw, EveryVertexFormat) {
    struct Case { VertexFormat format; std::vector<uint8_t> bytes; Color want; };
    const auto raw = [](auto... v) { std::vector<uint8_t> b; const auto add = [&](const auto& x) { const auto* p = reinterpret_cast<const uint8_t*>(&x); b.insert(b.end(), p, p + sizeof x); }; (add(v), ...); return b; };
    using i16 = int16_t; using u16 = uint16_t; using u8 = uint8_t;
    const Case cases[]{
        {VertexFormat::Float1, raw(1.5f), {1.5f, 0, 0, 1}},
        {VertexFormat::Float2, raw(1.5f, -2.f), {1.5f, -2, 0, 1}},
        {VertexFormat::Float3, raw(1.5f, -2.f, 3.f), {1.5f, -2, 3, 1}},
        {VertexFormat::Float4, raw(1.5f, -2.f, 3.f, 4.f), {1.5f, -2, 3, 4}},
        {VertexFormat::Color, raw(u8(51), u8(102), u8(153), u8(204)), {0.6f, 0.4f, 0.2f, 0.8f}},
        {VertexFormat::UByte4, raw(u8(0), u8(1), u8(128), u8(255)), {0, 1, 128, 255}},
        {VertexFormat::UByte4N, raw(u8(51), u8(102), u8(153), u8(204)), {0.2f, 0.4f, 0.6f, 0.8f}},
        {VertexFormat::Short2, raw(i16(-300), i16(20000)), {-300, 20000, 0, 1}},
        {VertexFormat::Short4, raw(i16(-300), i16(20000), i16(7), i16(-1)), {-300, 20000, 7, -1}},
        {VertexFormat::Short2N, raw(i16(-32767), i16(16384)), {-1, 0.500015f, 0, 1}},
        {VertexFormat::Short4N, raw(i16(-32767), i16(16384), i16(0), i16(32767)), {-1, 0.500015f, 0, 1}},
        {VertexFormat::UShort2N, raw(u16(65535), u16(13107)), {1, 0.2f, 0, 1}},
        {VertexFormat::UShort4N, raw(u16(65535), u16(13107), u16(0), u16(26214)), {1, 0.2f, 0, 0.4f}},
        {VertexFormat::Half2, raw(u16(0x3e00), u16(0xc000)), {1.5f, -2, 0, 1}},
        {VertexFormat::Half4, raw(u16(0x3e00), u16(0xc000), u16(0x4200), u16(0x3800)), {1.5f, -2, 3, 0.5f}},
    };
    const uint32_t count = std::size(cases);
    Ref<Texture> t = make_target(count, 1, Format::RGBA32F);
    Ref<Program> p = program(R"(
        layout(location = 3) in vec4 a;
        layout(location = 0) flat out vec4 v;
        void main() { v = a; gl_Position = vec4((VERTEX_INDEX & 1) * 4 - 1, (VERTEX_INDEX >> 1) * 4 - 1, 0.5, 1); })",
        "layout(location = 0) flat in vec4 v; layout(location = 0) out vec4 o; void main() { o = v; }");
    begin(t.get());
    for (uint32_t i = 0; i < count; ++i) {
        std::vector<uint8_t> data(4, 0xee);       // an attribute offset
        for (int v = 0; v < 3; ++v) data.insert(data.end(), cases[i].bytes.begin(), cases[i].bytes.end());
        const Slice s = dev().upload(std::as_bytes(std::span(data)));
        PipelineDesc d{.program = p.get()};
        d.attributes[0] = {3, 2, cases[i].format, 4};
        d.attribute_count = 1;
        d.strides[2] = uint16_t(cases[i].bytes.size());
        // The last attribute read must lie inside the stride rules of both interfaces, so the 4 bytes come from the buffer offset.
        d.attributes[0].offset = 0;
        dev().set_pipeline(d);
        dev().set_vertex_buffer(2, s.buffer, s.offset + 4);
        dev().set_scissor({int(i), 0, 1, 1});
        dev().draw(0, 3);
    }
    dev().end_pass();
    const Image image = read(t.get());
    for (uint32_t i = 0; i < count; ++i) EXPECT_COLOR(image.color(i, 0), cases[i].want, 1e-4f) << "vertex format " << int(cases[i].format);
}

// Four quarters of a target drawn from one vertex buffer in different ways.
struct Corner { float x, y; uint8_t bgra[4]; };
constexpr Corner kCorners[]{{9, 9, {}}, // never used: shows offsets that are ignored
                            {-1, 1, {0, 0, 255, 255}}, {1, 1, {0, 0, 255, 255}}, {-1, -1, {0, 0, 255, 255}}, {1, -1, {0, 0, 255, 255}}};
const char* const kCornerVertex = R"(
    layout(location = 0) in vec2 position;
    layout(location = 1) in vec4 color;
    layout(location = 2) in vec4 extra;
    layout(location = 0) out vec4 c;
    void main() { c = color + extra; gl_Position = vec4(position, 0.5, 1); })";
const char* const kPlainFragment = "layout(location = 0) in vec4 c; layout(location = 0) out vec4 o; void main() { o = c; }";

TEST_P(Draw, IndicesBaseVertexOffsetsAndStrideZero) {
    Ref<Texture> t = make_target(8, 2);
    Ref<Buffer> vertices = make_buffer({.size = sizeof kCorners, .vertex = true}, bytes_of(kCorners));
    const uint16_t i16[]{99, 0, 1, 2, 1, 3, 2};
    const uint32_t i32[]{1, 2, 3, 2, 4, 3};
    Ref<Buffer> indices = make_buffer({.size = 512, .index = true}, bytes_of(i16));
    dev().update_buffer(indices.get(), 256, bytes_of(i32));
    const Color extra{0, 0.4f, 0, 0};
    const Slice e = dev().upload(bytes_of(extra));

    PipelineDesc d{.program = program(kCornerVertex, kPlainFragment).get()};
    d.attributes[0] = {0, 0, VertexFormat::Float2, 0};
    d.attributes[1] = {1, 0, VertexFormat::Color, 8};
    d.attributes[2] = {2, 1, VertexFormat::Float4, 0};
    d.attribute_count = 3;
    d.strides = {sizeof(Corner), 0};
    begin(t.get());
    dev().set_pipeline(d);
    dev().set_vertex_buffer(1, e.buffer, e.offset);
    dev().set_vertex_buffer(0, vertices.get(), 0);
    dev().set_viewport({0, 0, 2, 2, 0, 1});
    dev().set_index_buffer(indices.get(), 0, false);
    dev().draw_indexed(1, 6, 1);
    dev().set_viewport({2, 0, 2, 2, 0, 1});
    dev().set_index_buffer(indices.get(), 256, true);
    dev().draw_indexed(0, 6, 0);
    dev().set_viewport({4, 0, 2, 2, 0, 1});
    dev().set_vertex_buffer(0, vertices.get(), sizeof(Corner));
    dev().draw_indexed(0, 6, -1);
    d.topology = Topology::TriangleStrip;
    dev().set_pipeline(d);
    dev().set_vertex_buffer(0, vertices.get(), 0);
    dev().set_viewport({6, 0, 2, 2, 0, 1});
    dev().draw(1, 4);
    dev().end_pass();
    const Image image = read(t.get());
    for (uint32_t x = 0; x < 8; ++x)
        for (uint32_t y = 0; y < 2; ++y) EXPECT_COLOR(image.color(x, y), {1, 0.4f, 0, 1}) << x << "," << y;
}

TEST_P(Draw, AttributesMissingInThePipelineReadZero) {
    Ref<Texture> t = make_target(2, 2);
    const Slice s = dev().upload(bytes_of(kCorners));
    PipelineDesc d{.program = program(kCornerVertex, kPlainFragment).get(), .topology = Topology::TriangleStrip};
    d.attributes[0] = {0, 0, VertexFormat::Float2, 0};
    d.attribute_count = 1;
    d.strides = {sizeof(Corner)};
    begin(t.get(), Load::Clear, {1, 1, 1, 1});
    dev().set_pipeline(d);
    dev().set_vertex_buffer(0, s.buffer, s.offset);
    dev().draw(1, 4);
    dev().end_pass();
    const Color c = pixel(t.get(), 1, 1);
    EXPECT_FLOAT_EQ(c[0], 0);
    EXPECT_FLOAT_EQ(c[1], 0);
    EXPECT_FLOAT_EQ(c[2], 0);
}

TEST_P(Draw, InstancesAndBuiltInIndices) {
    Ref<Texture> t = make_target(4, 1, Format::RGBA32F);
    const float shade[4]{10, 20, 30, 40};
    const Slice s = dev().upload(bytes_of(shade));
    PipelineDesc d{.program = program(R"(
        layout(location = 0) in float shade;
        layout(location = 0) flat out vec4 c;
        void main() {
            c = vec4(shade, INSTANCE_INDEX, 0, 1);
            vec2 p = vec2(VERTEX_INDEX & 1, VERTEX_INDEX >> 1);
            gl_Position = vec4((INSTANCE_INDEX + p.x) * 0.5 - 1, 1 - p.y * 2, 0.5, 1);
        })", "layout(location = 0) flat in vec4 c; layout(location = 0) out vec4 o; void main() { o = c; }").get(), .topology = Topology::TriangleStrip};
    d.attributes[0] = {0, 0, VertexFormat::Float1, 0};
    d.attribute_count = 1;
    d.strides = {4};
    d.instance_streams = 1;
    begin(t.get());
    dev().set_pipeline(d);
    dev().set_vertex_buffer(0, s.buffer, s.offset);
    dev().draw(0, 4, 4);
    dev().end_pass();
    const Image image = read(t.get());
    for (uint32_t i = 0; i < 4; ++i) EXPECT_COLOR(image.color(i, 0), {shade[i], float(i), 0, 1});
}

TEST_P(Draw, FlatShadingTakesTheFirstVertex) {
    for (const Topology topology : {Topology::Triangles, Topology::TriangleStrip}) {
        Ref<Texture> t = make_target(8, 8);
        begin(t.get());
        PipelineDesc d{.program = program(R"(
            layout(location = 0) flat out vec4 c;
            void main() {
                const vec4 colors[4] = vec4[4](vec4(1, 0, 0, 1), vec4(0, 1, 0, 1), vec4(0, 0, 1, 1), vec4(1, 1, 1, 1));
                c = colors[VERTEX_INDEX % 4];
                gl_Position = vec4((VERTEX_INDEX & 1) * 2 - 1, 1 - (VERTEX_INDEX >> 1) * 2, 0.5, 1);
            })", "layout(location = 0) flat in vec4 c; layout(location = 0) out vec4 o; void main() { o = c; }").get(), .topology = topology};
        dev().set_pipeline(d);
        dev().draw(0, topology == Topology::Triangles ? 3 : 4);
        dev().end_pass();
        const Image image = read(t.get());
        EXPECT_COLOR(image.color(1, 1), kRed);
        EXPECT_COLOR(image.color(7, 7), topology == Topology::Triangles ? kNone : kGreen); // second triangle of a strip: vertex 1
    }
}

TEST_P(Draw, PointsLinesAndWireframe) {
    Ref<Texture> t = make_target(32, 32);
    const float v[][2]{{-0.5f, 0.5f}, {0.5f, 0.5f}, {-0.5f, -0.5f}};
    const Slice s = dev().upload(bytes_of(v));
    PipelineDesc d{.program = program("layout(location = 0) in vec2 p; void main() { gl_Position = vec4(p, 0.5, 1); gl_PointSize = 5; }",
                                      "layout(location = 0) out vec4 o; void main() { o = vec4(1, 0, 0, 1); }").get()};
    d.attributes[0] = {0, 0, VertexFormat::Float2, 0};
    d.attribute_count = 1;
    d.strides = {8};
    const auto count = [&](Topology topology, bool wireframe, uint32_t vertices) {
        d.topology = topology;
        d.wireframe = wireframe;
        begin(t.get());
        dev().set_pipeline(d);
        dev().set_vertex_buffer(0, s.buffer, s.offset);
        dev().draw(0, vertices);
        dev().end_pass();
        const Image image = read(t.get());
        int n = 0;
        for (uint32_t y = 0; y < 32; ++y) for (uint32_t x = 0; x < 32; ++x) n += image.color(x, y)[0] > 0.5f;
        return n;
    };
    EXPECT_NEAR(count(Topology::Points, false, 1), 25, 6);
    EXPECT_NEAR(count(Topology::Lines, false, 2), 16, 1);
    EXPECT_NEAR(count(Topology::LineStrip, false, 3), 32, 3);
    EXPECT_NEAR(count(Topology::Triangles, false, 3), 128, 12);
    EXPECT_NEAR(count(Topology::Triangles, true, 3), 47, 5);
}

TEST_P(Draw, MultisamplingAndResolve) {
    if (dev().info().max_samples < 4) GTEST_SKIP() << "no multisampling";
    Ref<Texture> color = make_target(8, 8, Format::RGBA8, 4), depth = make_target(8, 8, Format::D24S8, 4);
    Ref<Texture> resolved = make_target(8, 8), resolved_depth = make_target(8, 8, Format::D24S8);
    PassDesc p;
    p.color[0] = {.texture = color.get(), .load = Load::Clear, .resolve = resolved.get()};
    p.depth = {.texture = depth.get(), .load = Load::Clear, .resolve = resolved_depth.get()};
    dev().begin_pass(p);
    rectangle(-1, -1, 1.0f / 8, 1, kRed, 0.25f, {.depth_test = true, .depth_write = true}); // ends in the middle of column 4
    dev().end_pass();
    Image image = read(resolved.get());
    EXPECT_COLOR(image.color(3, 3), kRed);
    EXPECT_COLOR(image.color(4, 3), {0.5f, 0, 0, 0.5f});
    EXPECT_COLOR(image.color(5, 3), kNone);
    EXPECT_NEAR(*read(resolved_depth.get()).at<float>(1, 3), 0.25f, 1e-6);
    EXPECT_NEAR(*read(resolved_depth.get()).at<float>(6, 3), 1.f, 1e-6);

    // The same outside a pass, and a pass that loads the multisampled contents again.
    begin(color.get(), Load::Load, kNone, depth.get(), Load::Load);
    rectangle(-1, 0, 1, 1, kGreen, 0.5f, {.depth_test = true, .depth_write = true});
    dev().end_pass();
    Ref<Texture> second = make_target(8, 8), second_depth = make_target(8, 8, Format::D24S8);
    dev().resolve_texture(color.get(), second.get());
    dev().resolve_texture(depth.get(), second_depth.get());
    image = read(second.get());
    EXPECT_COLOR(image.color(3, 1), kRed);        // nearer
    EXPECT_COLOR(image.color(4, 1), {0.5f, 0.5f, 0, 1});
    EXPECT_COLOR(image.color(6, 1), kGreen);
    EXPECT_COLOR(image.color(6, 6), kNone);
    EXPECT_NEAR(*read(second_depth.get()).at<float>(6, 1), 0.5f, 1e-6);
}

TEST_P(Draw, PassesThatDoNotFitTogetherAreLeftOut) {
    if (dev().info().max_samples < 4) GTEST_SKIP() << "no multisampling";
    Ref<Texture> color = make_target(8, 8), many = make_target(8, 8, Format::RGBA8, 4), depth = make_target(8, 8, Format::D24S8, 4), small = make_target(4, 4);
    dev().clear_texture(color.get(), kBlue);
    const auto refused = [&](const PassDesc& p) {
        dev().begin_pass(p);
        dev().clear_attachments(1, kGreen, true, 0, true, 0, {0, 0, 8, 8});
        rectangle(-1, -1, 1, 1, kRed, 0.5f, {.depth_test = true, .depth_write = true});
        dev().end_pass();
        return near(pixel(color.get(), 1, 1), kBlue);
    };
    PassDesc p;
    p.color[0] = {.texture = color.get(), .load = Load::Clear};
    p.depth = {.texture = depth.get(), .load = Load::Clear};
    EXPECT_TRUE(refused(p)) << "one sample with four";
    p.depth = {};
    p.color[1] = {.texture = many.get()};
    EXPECT_TRUE(refused(p)) << "one sample with four, colour only";
    p.color[1] = p.color[0];
    EXPECT_TRUE(refused(p)) << "the same twice";
    p.color[1] = {.texture = small.get(), .level = 3};
    EXPECT_TRUE(refused(p)) << "a level that is not there";
    p.color[1] = {};
    p.color[0] = {.texture = many.get(), .load = Load::Clear, .resolve = small.get()};
    EXPECT_TRUE(refused(p)) << "resolve to another size";
    EXPECT_TRUE(refused({})) << "nothing at all";
    begin(color.get());                           // and the next one works
    rectangle(-1, -1, 1, 1, kRed);
    dev().end_pass();
    EXPECT_COLOR(pixel(color.get(), 1, 1), kRed);
}

TEST_P(Draw, TheSmallestAttachmentLimitsDrawing) {
    Ref<Texture> large = make_target(16, 16), small = make_target(8, 4), depth = make_target(32, 32, Format::D24S8);
    dev().clear_texture(large.get(), kBlue);
    PassDesc p;
    p.color[0] = {.texture = large.get()};
    p.color[1] = {.texture = small.get(), .load = Load::Clear};
    p.depth = {.texture = depth.get(), .load = Load::Clear};
    dev().begin_pass(p);
    dev().set_viewport({0, 0, 32, 32, 0, 1});
    dev().set_scissor({-5, 0, 1000, 1000});
    rectangle(-1, -1, 1, 1, kRed);
    dev().set_scissor({20, 20, 4, 4});
    rectangle(-1, -1, 1, 1, kGreen);
    dev().end_pass();
    const Image image = read(large.get());
    EXPECT_COLOR(image.color(7, 3), kRed);
    EXPECT_COLOR(image.color(8, 3), kBlue);
    EXPECT_COLOR(image.color(7, 4), kBlue);
}

TEST_P(Draw, UnusualSampleCountsAreReplacedTogether) {
    for (uint32_t n = 2; n <= 16; n *= 2) {
        Ref<Texture> color = make_target(4, 4, Format::RGBA16F, n), depth = make_target(4, 4, Format::D24S8, n), resolved = make_target(4, 4, Format::RGBA16F);
        EXPECT_EQ(color->desc().samples, depth->desc().samples);
        PassDesc p;
        p.color[0] = {.texture = color.get(), .load = Load::Clear, .resolve = resolved.get()};
        p.depth = {.texture = depth.get(), .load = Load::Clear};
        dev().begin_pass(p);
        rectangle(-1, -1, 1, 1, kRed, 0.5f, {.depth_test = true});
        dev().end_pass();
        EXPECT_COLOR(pixel(resolved.get(), 1, 1), kRed) << n;
    }
}

TEST_P(Draw, SampleMaskAndAlphaToCoverage) {
    if (dev().info().max_samples < 4) GTEST_SKIP() << "no multisampling";
    Ref<Texture> color = make_target(8, 8, Format::RGBA8, 4), resolved = make_target(8, 8);
    PassDesc p;
    p.color[0] = {.texture = color.get(), .load = Load::Clear, .resolve = resolved.get()};
    dev().begin_pass(p);
    dev().set_scissor({0, 0, 4, 8});
    rectangle(-1, -1, 1, 1, kRed, 0.5f, {.sample_mask = 0b0010});
    dev().set_scissor({4, 0, 2, 8});
    rectangle(-1, -1, 1, 1, {0, 1, 0, 0}, 0.5f, {.alpha_to_coverage = true});
    dev().set_scissor({6, 0, 2, 8});
    rectangle(-1, -1, 1, 1, {0, 1, 0, 1}, 0.5f, {.alpha_to_coverage = true});
    dev().end_pass();
    const Image image = read(resolved.get());
    EXPECT_COLOR(image.color(1, 1), {0.25f, 0, 0, 0.25f});
    EXPECT_COLOR(image.color(4, 1), kNone);
    EXPECT_COLOR(image.color(7, 1), kGreen);
}

TEST_P(Draw, DepthBiasIsInUnitsOfTheDepthRange) {
    for (const Format format : {Format::D16, Format::D24S8, Format::D32F}) {
        Ref<Texture> t = make_target(4, 4), depth = make_target(4, 4, format);
        begin(t.get(), Load::Clear, kNone, depth.get());
        dev().set_depth_bias(0.01f, 0);
        rectangle(-1, -1, 1, 1, kRed, 0.6f, {.depth_test = true, .depth_write = true});
        dev().set_depth_bias(0, 0);
        rectangle(-1, -1, 1, 1, kGreen, 0.605f, {.depth_test = true});
        dev().end_pass();
        EXPECT_NEAR(*read(depth.get()).at<float>(1, 1), 0.61f, 4e-5) << "format " << int(format);
        EXPECT_COLOR(pixel(t.get(), 1, 1), kGreen);
    }
}

TEST_P(Draw, SlopeScaledDepthBias) {
    Ref<Texture> t = make_target(16, 16), depth = make_target(16, 16, Format::D24S8);
    const float v[3][3]{{-1, 1, 0.5f}, {3, 1, 0.9f}, {-1, -3, 0.5f}}; // 0.2 over 16 pixels in x
    const Slice s = dev().upload(bytes_of(v));
    PipelineDesc d{.program = program("layout(location = 0) in vec3 p; void main() { gl_Position = vec4(p, 1); }", "").get(), .depth_test = true, .depth_write = true};
    d.attributes[0] = {0, 0, VertexFormat::Float3, 0};
    d.attribute_count = 1;
    d.strides = {12};
    float got[2];
    for (int i = 0; i < 2; ++i) {
        begin(t.get(), Load::Clear, kNone, depth.get());
        dev().set_pipeline(d);
        dev().set_vertex_buffer(0, s.buffer, s.offset);
        dev().set_depth_bias(0, i ? 2.f : 0.f);
        dev().draw(0, 3);
        dev().end_pass();
        got[i] = *read(depth.get()).at<float>(8, 8);
    }
    EXPECT_NEAR(got[0], 0.5f + 0.2f * 8.5f / 16, 1e-4);
    EXPECT_NEAR(got[1] - got[0], 2 * 0.2f / 16, 1e-4);
}

TEST_P(Draw, DepthClampKeepsWhatTheClipPlanesRemove) {
    Ref<Texture> t = make_target(4, 4), depth = make_target(4, 4, Format::D24S8);
    begin(t.get(), Load::Clear, kNone, depth.get());
    dev().set_scissor({0, 0, 2, 4});
    rectangle(-1, -1, 1, 1, kRed, -0.5f, {.depth_test = true, .depth_write = true, .depth_clamp = false});
    dev().set_scissor({2, 0, 2, 4});
    rectangle(-1, -1, 1, 1, kRed, -0.5f, {.depth_test = true, .depth_write = true, .depth_clamp = true});
    dev().end_pass();
    EXPECT_COLOR(pixel(t.get(), 0, 0), kNone);
    EXPECT_COLOR(pixel(t.get(), 3, 0), kRed);
    EXPECT_NEAR(*read(depth.get()).at<float>(3, 0), 0.f, 1e-6);
}

TEST_P(Draw, DepthOnlyPassWithoutFragmentStage) {
    Ref<Texture> depth = make_target(8, 8, Format::D32F);
    begin(nullptr, Load::Load, kNone, depth.get());
    PipelineDesc d{.program = program(kFullScreen, "").get(), .depth_test = true, .depth_write = true};
    dev().set_pipeline(d);
    dev().set_scissor({0, 0, 4, 8});
    dev().draw(0, 3);
    dev().end_pass();
    const Image image = read(depth.get());
    EXPECT_NEAR(*image.at<float>(1, 1), 0.5f, 1e-6);
    EXPECT_NEAR(*image.at<float>(5, 1), 1.f, 1e-6);
}

TEST_P(Draw, EmptyViewportsAndScissorsDrawNothing) {
    Ref<Texture> t = make_target(4, 4);
    begin(t.get(), Load::Clear, kBlue);
    dev().set_viewport({0, 0, 0, 0, 0, 1});
    rectangle(-1, -1, 1, 1, kRed);
    dev().set_viewport({0, 0, 4, 4, 0, 1});
    dev().set_scissor({1, 1, 0, 0});
    rectangle(-1, -1, 1, 1, kRed);
    dev().set_scissor({-10, -10, 5, 5});
    rectangle(-1, -1, 1, 1, kRed);
    dev().set_scissor({-10, -10, 11, 11});        // only the first pixel is left
    rectangle(-1, -1, 1, 1, kGreen);
    dev().end_pass();
    EXPECT_COLOR(pixel(t.get(), 0, 0), kGreen);
    EXPECT_COLOR(pixel(t.get(), 1, 1), kBlue);
}

TEST_P(Draw, ProgramsAndTargetsNeedNotMatch) {
    // Fewer outputs than targets leaves the other targets alone, and a gap in the targets is allowed.
    Ref<Texture> a = make_target(4, 4), b = make_target(4, 4);
    PassDesc p;
    p.color[0] = {.texture = a.get(), .load = Load::Clear};
    p.color[2] = {.texture = b.get(), .load = Load::Clear};
    p.clear_color[0] = p.clear_color[2] = kBlue;
    dev().begin_pass(p);
    rectangle(-1, -1, 1, 1, kRed);
    dev().end_pass();
    EXPECT_COLOR(pixel(a.get(), 1, 1), kRed);
    EXPECT_COLOR(pixel(b.get(), 1, 1), kBlue);
}

TEST_P(Draw, RenderToEveryColourFormat) {
    for (const Format format : {Format::R8, Format::RG8, Format::RGBA8, Format::BGRA8, Format::RGB10A2, Format::R16, Format::RG16, Format::RGBA16, Format::R16F, Format::RG16F,
                                Format::RGBA16F, Format::R32F, Format::RG32F, Format::RGBA32F, Format::R11G11B10F}) {
        Ref<Texture> t = make_target(4, 4, format);
        if (!t) continue;
        begin(t.get());
        rectangle(-1, -1, 1, 1, {0.25f, 0.5f, 0.75f, 1});
        dev().end_pass();
        const Color c = pixel(t.get(), 2, 2);
        const uint32_t channels = format == Format::R8 || format == Format::R16 || format == Format::R16F || format == Format::R32F ? 1
                                : format == Format::RG8 || format == Format::RG16 || format == Format::RG16F || format == Format::RG32F ? 2 : 4;
        EXPECT_COLOR(c, {0.25f, channels > 1 ? 0.5f : 0, channels > 2 ? 0.75f : 0, 1}, 0.005f) << "format " << int(format);
    }
}

TEST_P(Draw, RenderToLevelsAndLayers) {
    Ref<Texture> t = make_texture({.kind = TextureKind::Cube, .width = 8, .height = 8, .levels = 3, .target = true});
    for (uint32_t level = 0; level < 3; ++level)
        for (uint32_t face = 0; face < 6; ++face) {
            PassDesc p;
            p.color[0] = {.texture = t.get(), .level = uint8_t(level), .layer = uint16_t(face), .load = Load::Clear};
            p.clear_color[0] = {face / 5.f, level / 2.f, 0, 1};
            dev().begin_pass(p);
            dev().end_pass();
        }
    for (uint32_t level = 0; level < 3; ++level)
        for (uint32_t face = 0; face < 6; ++face) EXPECT_COLOR(read(t.get(), level, face).color(1, 1), {face / 5.f, level / 2.f, 0, 1});

    Ref<Texture> volume = make_texture({.kind = TextureKind::Tex3D, .width = 4, .height = 4, .depth = 4, .target = true});
    for (uint32_t slice = 0; slice < 4; ++slice) {
        PassDesc p;
        p.color[0] = {.texture = volume.get(), .layer = uint16_t(slice), .load = Load::Clear};
        p.clear_color[0] = {slice / 3.f, 0, 0, 1};
        dev().begin_pass(p);
        dev().end_pass();
    }
    const std::vector<std::byte> bytes = dev().read_texture(volume.get(), {.z = 2, .width = 1, .height = 1, .depth = 2});
    ASSERT_EQ(bytes.size(), 8u);
    EXPECT_EQ(int(bytes[0]), 170);
    EXPECT_EQ(int(bytes[4]), 255);
}
} // namespace
} // namespace xmn::gpu::test
