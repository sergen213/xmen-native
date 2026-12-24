// Uploads, order of work, compute, queries, frames, diagnostics.
#include <cstring>
#include <numeric>
#include <thread>
#include "harness.h"

namespace xmn::gpu::test {
namespace {
class Work : public GpuTest {};
XMN_GPU_TESTS(Work);

constexpr Color kRed{1, 0, 0, 1}, kGreen{0, 1, 0, 1}, kBlue{0, 0, 1, 1}, kBlack{0, 0, 0, 1}, kNone{0, 0, 0, 0};
const char* const kUniformColor = "layout(XMN_UBO(2), std140) uniform Block { vec4 color; }; layout(location = 0) out vec4 o; void main() { o = color; }";

TEST_P(Work, UploadsAreAlignedAndLarge) {
    Ref<Texture> t = make_target(1, 1, Format::RGBA32F);
    std::vector<Slice> slices;
    std::vector<std::byte> big(3 << 20);
    for (uint32_t i = 0; i < 24; ++i) {           // 72 MB in one frame
        const uint32_t tag = i + 1;
        std::memcpy(big.data() + big.size() - 4, &tag, 4);
        slices.push_back(dev().upload(big));
        ASSERT_TRUE(slices.back().buffer);
        EXPECT_EQ(slices.back().offset % 256, 0u);
        EXPECT_EQ(slices.back().size, big.size());
        EXPECT_EQ(dev().upload(bytes_of(tag)).offset % 256, 0u);
    }
    Ref<Buffer> sum = make_buffer({.size = 24 * 4, .storage = true});
    for (uint32_t i = 0; i < 24; ++i) dev().copy_buffer({slices[i].buffer, slices[i].offset + big.size() - 4, 4}, {sum.get(), i * 4, 4});
    begin(t.get());
    dev().set_storage(0, {sum.get(), 0, 24 * 4});
    full_screen("layout(XMN_SSBO(0), std430) readonly buffer B { uint v[24]; }; layout(location = 0) out vec4 o; void main() { uint s = 0; for (int i = 0; i < 24; ++i) s += v[i] * uint(i); o = vec4(s, 0, 0, 1); }");
    dev().end_pass();
    float want = 0;
    for (int i = 0; i < 24; ++i) want += float(i * (i + 1));
    EXPECT_EQ(pixel(t.get(), 0, 0)[0], want);
}

TEST_P(Work, UniformOffsetsPerDraw) {
    constexpr uint32_t n = 32;
    Ref<Texture> t = make_target(n, n, Format::RGBA32F);
    begin(t.get());
    PipelineDesc d{.program = program(kFullScreen, kUniformColor).get()};
    dev().set_pipeline(d);
    for (uint32_t i = 0; i < n * n; ++i) {
        const Color c{float(i), float(i) * 2, 0, 1};
        dev().set_uniforms(2, dev().upload(bytes_of(c)));
        dev().set_scissor({int(i % n), int(i / n), 1, 1});
        dev().draw(0, 3);
    }
    dev().end_pass();
    const Image image = read(t.get());
    for (uint32_t i = 0; i < n * n; ++i) ASSERT_COLOR(image.color(i % n, i / n), {float(i), float(i) * 2, 0, 1});
}

TEST_P(Work, UpdatesKeepTheirPlaceBetweenPasses) {
    Ref<Buffer> uniform = make_buffer({.size = 512, .uniform = true});
    Ref<Texture> picture = make_texture({.width = 1, .height = 1});
    Ref<Texture> t[4];
    const Color colors[4]{kRed, kGreen, kBlue, {1, 1, 0, 1}};
    for (int i = 0; i < 4; ++i) {
        t[i] = make_target(2, 1);
        dev().update_buffer(uniform.get(), 256, bytes_of(colors[i]));
        const uint8_t texel[4]{uint8_t(colors[i][0] * 255), uint8_t(colors[i][1] * 255), uint8_t(colors[i][2] * 255), 255};
        dev().update_texture(picture.get(), {.width = 1, .height = 1}, bytes_of(texel), 4);
        begin(t[i].get());
        dev().set_uniforms(2, {uniform.get(), 256, 16});
        dev().set_texture(0, picture.get(), {});
        dev().set_scissor({0, 0, 1, 1});
        full_screen(kUniformColor);
        dev().set_scissor({1, 0, 1, 1});
        full_screen("layout(XMN_TEX(0)) uniform sampler2D s; layout(location = 0) in vec2 uv; layout(location = 0) out vec4 o; void main() { o = texture(s, uv); }");
        dev().end_pass();
    }
    for (int i = 0; i < 4; ++i) {
        EXPECT_COLOR(pixel(t[i].get(), 0, 0), colors[i]) << i;
        EXPECT_COLOR(pixel(t[i].get(), 1, 0), colors[i]) << i;
    }
}

TEST_P(Work, ConsecutiveBufferWritesApplyInOrder) {
    Ref<Buffer> a = make_buffer({.size = 64, .uniform = true}), b = make_buffer({.size = 256, .uniform = true});
    for (int i = 0; i < 50; ++i) {
        const Color c{i / 49.f, 0, 1 - i / 49.f, 1};
        dev().update_buffer(a.get(), 0, bytes_of(c));
        dev().copy_buffer({a.get(), 0, 16}, {b.get(), 0, 16});
    }
    Ref<Texture> t = make_target(1, 1);
    begin(t.get());
    dev().set_uniforms(2, {b.get(), 0, 16});
    full_screen(kUniformColor);
    dev().end_pass();
    EXPECT_COLOR(pixel(t.get(), 0, 0), kRed);
}

TEST_P(Work, ComputeWritesBuffersAndImages) {
    if (!dev().info().compute) GTEST_SKIP();
    Ref<Buffer> vertices = make_buffer({.size = 6 * 8, .vertex = true, .storage = true});
    Ref<Texture> image = make_texture({.format = Format::RGBA16F, .width = 8, .height = 8, .storage = true});
    dev().set_storage(1, {vertices.get(), 0, 6 * 8});
    dev().dispatch(compute(R"(
        layout(local_size_x = 6) in;
        layout(XMN_SSBO(1), std430) writeonly buffer V { vec2 v[6]; };
        void main() {
            const vec2 corners[6] = vec2[6](vec2(-1, 1), vec2(0, 1), vec2(-1, -1), vec2(0, 1), vec2(0, -1), vec2(-1, -1));
            v[gl_LocalInvocationID.x] = corners[gl_LocalInvocationID.x];
        })").get(), 1, 1, 1);
    dev().set_image(0, image.get());
    dev().dispatch(compute(R"(
        layout(local_size_x = 4, local_size_y = 4) in;
        layout(XMN_IMG(0), rgba16f) writeonly uniform image2D to;
        void main() { imageStore(to, ivec2(gl_GlobalInvocationID.xy), vec4(vec2(gl_GlobalInvocationID.xy) / 8.0, 0, 1)); })").get(), 2, 2, 1);
    // A second step reads what the first one wrote.
    Ref<Texture> next = make_texture({.format = Format::RGBA16F, .width = 8, .height = 8, .storage = true});
    dev().set_image(0, next.get());
    dev().set_texture(0, image.get(), {.min = Filter::Nearest, .mag = Filter::Nearest});
    dev().dispatch(compute(R"(
        layout(local_size_x = 8, local_size_y = 8) in;
        layout(XMN_TEX(0)) uniform sampler2D from;
        layout(XMN_IMG(0), rgba16f) writeonly uniform image2D to;
        void main() { imageStore(to, ivec2(gl_GlobalInvocationID.xy), texelFetch(from, ivec2(gl_GlobalInvocationID.yx), 0) + vec4(0, 0, 0.5, 0)); })").get(), 1, 1, 1);
    Ref<Texture> t = make_target(8, 8);
    begin(t.get());
    PipelineDesc d{.program = program("layout(location = 0) in vec2 p; void main() { gl_Position = vec4(p, 0.5, 1); }",
                                      "layout(XMN_TEX(0)) uniform sampler2D s; layout(location = 0) out vec4 o; void main() { o = texelFetch(s, ivec2(gl_FragCoord.xy), 0); }").get()};
    d.attributes[0] = {0, 0, VertexFormat::Float2, 0};
    d.attribute_count = 1;
    d.strides = {8};
    dev().set_pipeline(d);
    dev().set_vertex_buffer(0, vertices.get(), 0);
    dev().set_texture(0, next.get(), {});
    dev().draw(0, 6);
    dev().end_pass();
    const Image result = read(t.get());
    EXPECT_COLOR(result.color(3, 6), {6 / 8.f, 3 / 8.f, 0.5f, 1}); // the first pixel row of a target is row 0 in gl_FragCoord too
    EXPECT_COLOR(result.color(5, 6), kNone);
    EXPECT_COLOR(read(image.get()).color(7, 2), {7 / 8.f, 2 / 8.f, 0, 1});
}

TEST_P(Work, ComputeChainThroughTheLevelsOfOneTexture) {
    if (!dev().info().compute) GTEST_SKIP();
    Ref<Texture> t = make_texture({.format = Format::R32F, .width = 8, .height = 8, .levels = 4, .storage = true});
    std::vector<float> v(64);
    std::iota(v.begin(), v.end(), 0.f);
    dev().update_texture(t.get(), {.width = 8, .height = 8}, std::as_bytes(std::span(v)), 32);
    Ref<Program> p = compute(R"(
        layout(local_size_x = 1, local_size_y = 1) in;
        layout(XMN_IMG(0), r32f) readonly uniform image2D from;
        layout(XMN_IMG(1), r32f) writeonly uniform image2D to;
        void main() {
            ivec2 p = ivec2(gl_GlobalInvocationID.xy);
            float m = 0;
            for (int i = 0; i < 4; ++i) m = max(m, imageLoad(from, p * 2 + ivec2(i & 1, i >> 1)).r);
            imageStore(to, p, vec4(m));
        })");
    for (uint32_t l = 1; l < 4; ++l) {
        dev().set_image(0, t.get(), l - 1);
        dev().set_image(1, t.get(), l);
        dev().dispatch(p.get(), 8u >> l, 8u >> l, 1);
    }
    EXPECT_EQ(*read(t.get(), 3).at<float>(0, 0), 63.f);
    EXPECT_EQ(*read(t.get(), 1).at<float>(0, 0), 9.f);
}

TEST_P(Work, ProgramWithManyResources) {
    if (!dev().info().compute) GTEST_SKIP();
    std::string text = "layout(local_size_x = 1) in;\n", sum;
    std::array<Ref<Texture>, 24> textures;
    std::array<Ref<Texture>, 8> images;
    float want = 0;
    for (uint32_t i = 0; i < 24; ++i) {
        textures[i] = make_texture({.format = Format::R32F});
        dev().clear_texture(textures[i].get(), {float(i + 1), 0, 0, 0});
        dev().set_texture(i, textures[i].get(), {});
        const std::string n = std::to_string(i);
        text += "layout(XMN_TEX(" + n + ")) uniform sampler2D t" + n + ";\n";
        if (i % 2 == 0) { sum += " + textureLod(t" + n + ", vec2(0.5), 0.0).r"; want += float(i + 1); } // the others are declared but unused
    }
    for (uint32_t i = 0; i < 4; ++i) {
        images[i] = make_texture({.format = Format::R32F, .storage = true});
        dev().clear_texture(images[i].get(), {100.f * float(i + 1), 0, 0, 0});
        dev().set_image(i, images[i].get());
        const std::string n = std::to_string(i);
        text += "layout(XMN_IMG(" + n + "), r32f) uniform image2D i" + n + ";\n";
        if (i) { sum += " + imageLoad(i" + n + ", ivec2(0)).r"; want += 100.f * float(i + 1); }
    }
    for (uint32_t i = 0; i < 8; ++i) {
        const Color c{1000.f * float(i + 1), 0, 0, 0};
        dev().set_storage(i, dev().upload(bytes_of(c)));
        dev().set_uniforms(i, dev().upload(bytes_of(c)));
        const std::string n = std::to_string(i);
        text += "layout(XMN_SSBO(" + n + "), std430) readonly buffer S" + n + " { vec4 s" + n + "; };\nlayout(XMN_UBO(" + n + "), std140) uniform U" + n + " { vec4 u" + n + "; };\n";
        sum += " + s" + n + ".x - u" + n + ".x * 0.5";
        want += 500.f * float(i + 1);
    }
    dev().dispatch(compute(text + "void main() { imageStore(i0, ivec2(0), vec4(0" + sum + ")); }").get(), 1, 1, 1);
    EXPECT_EQ(*read(images[0].get()).at<float>(0, 0), want);
}

TEST_P(Work, OcclusionQueriesCountSamples) {
    Ref<Texture> t = make_target(16, 16), depth = make_target(16, 16, Format::D24S8);
    begin(t.get(), Load::Clear, kNone, depth.get(), Load::Clear, 0.5f);
    const uint32_t visible = dev().begin_query();
    dev().set_scissor({0, 0, 4, 8});
    rectangle(-1, -1, 1, 1, kRed, 0.25f, {.depth_test = true});
    dev().set_scissor({8, 0, 2, 8});
    rectangle(-1, -1, 1, 1, kRed, 0.25f, {.depth_test = true});
    dev().end_query(visible);
    const uint32_t hidden = dev().begin_query();
    rectangle(-1, -1, 1, 1, kRed, 0.75f, {.depth_test = true});
    dev().end_query(hidden);
    const uint32_t empty = dev().begin_query();
    dev().end_query(empty);
    dev().end_pass();
    uint64_t n = 99;
    ASSERT_TRUE(dev().query_result(visible, n, true));
    EXPECT_EQ(n, 48u);
    ASSERT_TRUE(dev().query_result(hidden, n, true));
    EXPECT_EQ(n, 0u);
    ASSERT_TRUE(dev().query_result(empty, n, true));
    EXPECT_EQ(n, 0u);
}

TEST_P(Work, QueryResultsArriveWithoutWaiting) {
    Ref<Texture> t = make_target(4, 4);
    std::vector<uint32_t> open;
    uint32_t done = 0;
    for (int frame = 0; frame < 500 && (frame < 20 || !open.empty()); ++frame) {
        if (frame < 20) {
            begin(t.get());
            open.push_back(dev().begin_query());
            rectangle(-1, -1, 1, 1, kRed);
            dev().end_query(open.back());
            dev().end_pass();
        }
        dev().end_frame();
        dev().begin_frame();
        uint64_t n = 0;
        while (!open.empty() && dev().query_result(open.front(), n, false)) {
            EXPECT_EQ(n, 16u);
            open.erase(open.begin());
            ++done;
        }
    }
    EXPECT_EQ(done, 20u);
}

TEST_P(Work, FramesOverlapWithoutMixingData) {
    // Every frame draws with new data into its own target; the contents are checked long after.
    std::vector<Ref<Texture>> targets;
    for (int frame = 0; frame < 12; ++frame) {
        targets.push_back(make_target(4, 4, Format::RGBA32F));
        begin(targets.back().get());
        const Color c{float(frame), 1, 2, 3};
        dev().set_uniforms(2, dev().upload(bytes_of(c)));
        full_screen(kUniformColor);
        dev().end_pass();
        { Ref<Texture> dropped = make_target(64, 64); begin(dropped.get()); full_screen(kUniformColor); dev().end_pass(); } // destroyed while in flight
        dev().end_frame();
        dev().begin_frame();
    }
    for (int frame = 0; frame < 12; ++frame) EXPECT_COLOR(pixel(targets[frame].get(), 2, 2), {float(frame), 1, 2, 3});
}

TEST_P(Work, TexturesMayBeDroppedWhileBound) {
    Ref<Texture> t = make_target(2, 2);
    begin(t.get());
    {
        const uint8_t v[4]{0, 255, 0, 255};
        dev().end_pass();
        Ref<Texture> green = make_texture(1, 1, Format::RGBA8, bytes_of(v));
        begin(t.get());
        dev().set_texture(0, green.get(), {});
        const Slice s = dev().upload(bytes_of(v));
        dev().set_uniforms(2, s);
    }
    full_screen("layout(XMN_TEX(0)) uniform sampler2D s; layout(location = 0) in vec2 uv; layout(location = 0) out vec4 o; void main() { o = texture(s, uv); }");
    dev().end_pass();
    EXPECT_COLOR(pixel(t.get(), 1, 1), kGreen);
}

TEST_P(Work, FlushAndReadInTheMiddleOfAFrameKeepTheState) {
    Ref<Texture> t = make_target(2, 1);
    const Color c = kGreen;
    dev().set_uniforms(2, dev().upload(bytes_of(c)));
    begin(t.get());
    dev().set_scissor({0, 0, 1, 1});
    full_screen(kUniformColor);
    dev().end_pass();
    dev().flush();
    EXPECT_COLOR(pixel(t.get(), 0, 0), kGreen);
    begin(t.get(), Load::Load);
    dev().set_scissor({1, 0, 1, 1});
    full_screen(kUniformColor);                   // the uniforms are still bound
    dev().end_pass();
    EXPECT_COLOR(pixel(t.get(), 1, 0), kGreen);
}

TEST_P(Work, BrokenShadersReturnAnErrorText) {
    EXPECT_FALSE(dev().create_program({kFullScreen, "void main() { nonsense }", "broken"}));
    EXPECT_FALSE(dev().last_error().empty());
    EXPECT_FALSE(dev().create_compute({"layout(local_size_x = 1) in; void main() { missing(); }", "broken"}));
    EXPECT_FALSE(dev().last_error().empty());
}

TEST_P(Work, ProgramsPreparedByOtherThreads) {
    std::vector<std::string> texts;
    for (int i = 0; i < 12; ++i) texts.push_back("layout(location = 0) out vec4 o; void main() { o = vec4(" + std::to_string(i) + ".0 / 255.0, 0, 0, 1); }");
    {
        std::vector<std::jthread> threads;
        for (int n = 0; n < 3; ++n) threads.emplace_back([&] { for (const std::string& t : texts) dev().prepare_program({kFullScreen, t, "prepared"}); });
        dev().prepare_program({"broken", "broken", "prepared"}); // reported by create_program, not here
        EXPECT_TRUE(program(kFullScreen, texts[5]));
    }
    Ref<Texture> t = make_target(12, 1);
    begin(t.get());
    for (int i = 0; i < 12; ++i) {
        dev().set_scissor({i, 0, 1, 1});
        full_screen(texts[i]);
    }
    dev().end_pass();
    const Image image = read(t.get());
    for (uint32_t i = 0; i < 12; ++i) EXPECT_EQ(int(image.at<uint8_t>(i, 0)[0]), int(i));
}

TEST_P(Work, StatisticsAndTimings) {
    Ref<Texture> t = make_target(64, 64);
    const uint32_t draws = dev().statistics().draws;
    begin(t.get());
    rectangle(-1, -1, 1, 1, kRed);
    rectangle(-1, -1, 1, 1, kBlue);
    dev().end_pass();
    EXPECT_EQ(dev().statistics().draws, draws + 2);
    EXPECT_GE(dev().statistics().passes, 1u);
    EXPECT_GT(dev().statistics().uploaded_bytes, 0u);
    dev().end_frame();
    for (int i = 0; i < 6; ++i) {
        dev().begin_frame();
        EXPECT_EQ(dev().statistics().draws, 0u);
        dev().begin_scope("outer");
        dev().begin_scope("inner");
        begin(t.get());
        dev().begin_scope("draw");
        rectangle(-1, -1, 1, 1, kRed);
        dev().end_scope();
        dev().end_pass();
        dev().end_scope();
        dev().end_scope();
        dev().end_frame();
    }
    dev().begin_frame();
    const std::vector<Timing>& times = dev().timings();
    ASSERT_EQ(times.size(), 3u);
    EXPECT_EQ(times[0].name, "outer");
    EXPECT_EQ(times[1].name, "inner");
    EXPECT_EQ(times[2].name, "draw");
    EXPECT_GE(times[0].milliseconds, times[1].milliseconds);
    EXPECT_GE(times[2].milliseconds, 0);
    EXPECT_LT(times[0].milliseconds, 1000);
}

TEST_P(Work, DeviceDescribesItself) {
    const DeviceInfo& i = dev().info();
    EXPECT_EQ(i.api, GetParam());
    EXPECT_FALSE(i.name.empty());
    EXPECT_GE(i.max_samples, 4u);
    EXPECT_GE(i.max_anisotropy, 1u);
    EXPECT_GE(i.max_texture_size, 4096u);
    EXPECT_EQ(dev().acquire_backbuffer(), nullptr); // no window
}
} // namespace
} // namespace xmn::gpu::test
