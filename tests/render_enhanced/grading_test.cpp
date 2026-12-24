// Tone curves, exposure, bloom, HDR signal.
#include "fixture.h"

namespace xmn::render::enhanced::test {
namespace {
class GradingTest : public EnhancedTest {
protected:
    Ref<Texture> colours() {                       // 32 x 32 x 32 values of the cube
        std::vector<uint8_t> v(256 * 128 * 4);
        for (uint32_t n = 0; n < 256 * 128; ++n) {
            v[n * 4] = uint8_t((n & 31) * 255 / 31); v[n * 4 + 1] = uint8_t((n >> 5 & 31) * 255 / 31);
            v[n * 4 + 2] = uint8_t((n >> 10 & 31) * 255 / 31); v[n * 4 + 3] = 255;
        }
        return make_texture(256, 128, Format::RGBA8, std::as_bytes(std::span(v)));
    }
    Ref<Texture> plain(float value, uint32_t w = kWidth, uint32_t h = kHeight) {
        const std::vector<uint8_t> v(size_t(w) * h * 4, uint8_t(std::lround(value * 255)));
        return make_texture(w, h, Format::RGBA8, std::as_bytes(std::span(v)));
    }
    void start(const Texture* t, uint32_t curve, float seconds = 1.f / 60) {
        const float w = float(t->desc().width), h = float(t->desc().height);
        block = {.size = {w, h, 1 / w, 1 / h}, .depth = {-1, 2, 1, seconds}, .counts = {0, 0, curve, 0}};
        tools->frame(block);
    }
};
// ACES as the shader has it, for grey.
float aces(float x) { return x * (2.51f * x + 0.03f) / (x * (2.43f * x + 0.59f) + 0.14f); }
float aces_back(float y) { const float a = 2.51f - 2.43f * y, b = 0.03f - 0.59f * y; return (-b + std::sqrt(b * b + 0.56f * a * y)) / (2 * a); }

TEST_P(GradingTest, CurvesLeaveTheGamesColoursAlone) {
    const Ref<Texture> t = colours();
    const Image before = read(t.get());
    for (const uint32_t curve : {0u, 1u, 2u}) {
        start(t.get(), curve);
        Grading g;
        const Image after = read(g.run(*tools, surfaces, {.scene = t.get()}));
        int most = 0;
        for (size_t n = 0; n < before.bytes.size(); ++n) most = std::max(most, std::abs(int(before.bytes[n]) - int(after.bytes[n])));
        EXPECT_LE(most, 1) << "curve " << curve;
    }
}

TEST_P(GradingTest, ExposureFollowsTheCurve) {
    const Ref<Texture> t = plain(0.5f);
    const float was = to_light(128 / 255.f);
    start(t.get(), 1);
    Grading g;
    for (const float stops : {-2.f, 1.f, 3.f}) {
        const float want = std::pow(std::min(aces(aces_back(was) * std::exp2(stops)), 1.f), 1 / 2.2f);
        EXPECT_NEAR(read(g.run(*tools, surfaces, {.scene = t.get(), .stops = stops})).color(100, 100)[0], want, 0.012f) << stops;
    }
    // AgX: brighter without ever reaching a hard end, and grey stays grey.
    start(t.get(), 2);
    float last = 0;
    for (const float stops : {0.f, 1.f, 2.f, 3.f}) {
        const Color c = read(g.run(*tools, surfaces, {.scene = t.get(), .stops = stops})).color(100, 100);
        EXPECT_GT(c[0], last);
        EXPECT_NEAR(c[0], c[1], 0.01f);
        EXPECT_NEAR(c[0], c[2], 0.01f);
        last = c[0];
    }
    EXPECT_LT(last, 0.995f);
}

TEST_P(GradingTest, TheMeterAdaptsSlowlyAndOnlyInPart) {
    const auto state = [&](ExposureMeter& m) {
        std::array<float, 2> out{};                // through a texture, as buffers cannot be read back
        const Ref<Texture> to = make_texture({.format = Format::RG32F, .width = 1, .height = 1, .storage = true, .name = "state"});
        m.bind(*tools);
        dev().set_image(0, to.get());
        dev().dispatch(compute(R"(layout(local_size_x = 1) in; layout(XMN_SSBO(1), std430) readonly buffer E { vec4 e; };
            layout(XMN_IMG(0), rg32f) writeonly uniform image2D o; void main() { imageStore(o, ivec2(0), e); })").get(), 1, 1, 1);
        dev().set_image(0, nullptr);
        const Color c = read(to.get()).color(0, 0);
        out = {c[0], c[1]};
        return out;
    };
    ExposureMeter m;
    const Ref<Texture> dark = plain(0.02f), middle = plain(0.15f), bright = plain(1);
    start(middle.get(), 1);
    m.run(*tools, middle.get());
    EXPECT_NEAR(state(m)[0], 0, 0.02f) << "a middle picture stays as it is";
    m.run(*tools, dark.get());
    const float first = state(m)[0];
    EXPECT_GT(first, 0);
    EXPECT_LT(first, 0.05f) << "one picture is a sixtieth of a second";
    EXPECT_NEAR(state(m)[1], std::log2(std::max(aces_back(to_light(5 / 255.f)), 0.002f)), 0.05f);
    start(dark.get(), 1, 60);
    m.run(*tools, dark.get());
    EXPECT_GT(state(m)[0], 0.3f);
    EXPECT_LE(state(m)[0], 0.351f);
    m.run(*tools, bright.get());
    EXPECT_NEAR(state(m)[0], -0.175f, 0.001f) << "bright places stay bright";
    start(dark.get(), 1);
    m.reset();
    m.run(*tools, dark.get());
    EXPECT_GT(state(m)[0], 0.3f) << "starts adapted";
    // It reaches the picture.
    Grading g;
    EXPECT_GT(read(g.run(*tools, surfaces, {.scene = dark.get(), .meter = &m})).color(9, 9)[0], 5.5f / 255);
}

TEST_P(GradingTest, BloomSpreadsBrightThingsOnly) {
    std::vector<uint8_t> v(size_t(kWidth) * kHeight * 4, 90);
    for (uint32_t y = 90; y < 110; ++y) for (uint32_t x = 150; x < 170; ++x) for (int c = 0; c < 4; ++c) v[(y * kWidth + x) * 4 + c] = 255;
    const Ref<Texture> lamp = make_texture(kWidth, kHeight, Format::RGBA8, std::as_bytes(std::span(v))), wall = plain(0.6f);
    for (const uint32_t curve : {0u, 1u, 2u}) {
        SCOPED_TRACE(curve);
        start(lamp.get(), curve);
        Bloom b;
        const Image none = read(b.run(*tools, wall.get()));
        EXPECT_EQ(none.color(80, 50)[0], 0);
        gpu::Texture* t = b.run(*tools, lamp.get());
        const Image glow = read(t);
        const float in = glow.color(80, 50)[1], near = glow.color(90, 50)[1], far = glow.color(110, 50)[1];
        EXPECT_GT(in, near);
        EXPECT_GT(near, far);
        EXPECT_GT(near, 0.01f);
        EXPECT_GE(far, 0);
        EXPECT_NEAR(glow.color(80 - 12, 50)[1], glow.color(79 + 12, 50)[1], near * 0.1f) << "even on both sides";
        Grading g;
        gpu::Texture* out = g.run(*tools, surfaces, {.scene = lamp.get(), .bloom = t, .bloom_strength = 0.2f});
        if (curve == 1) save_picture(dev(), out, "bloom");
        const Image graded = read(out);
        EXPECT_GT(graded.color(173, 100)[1], 90 / 255.f + 0.01f);
        EXPECT_NEAR(graded.color(3, 3)[1], 90 / 255.f, 0.012f);
    }
}

float pq(float nits) {
    const float y = std::pow(nits / 10000, 0.1593017578125f);
    return std::pow((0.8359375f + 18.8515625f * y) / (1 + 18.6875f * y), 78.84375f);
}
TEST_P(GradingTest, HdrShowsHighlightsBrighterButNotTheInterface) {
    targets();
    Pipeline p(dev());
    p.configure({.tone_map = ToneMap::Aces}, 4);
    p.begin_picture();
    // Left half white, right half grey.
    begin(color.get());
    rectangle(-1, -1, 0, 1, {1, 1, 1, 1});
    rectangle(0, -1, 1, 1, {0.5f, 0.5f, 0.5f, 1});
    dev().end_pass();
    SceneInput in;
    in.color = color.get();
    p.scene_done(in);
    begin(color.get(), gpu::Load::Load);           // the interface, white as well
    rectangle(-1, 0.5f, 1, 1, {0.8f, 0.8f, 0.8f, 1});
    dev().end_pass();
    const Image got = read(p.hdr_signal(color.get(), 200, nullptr));
    EXPECT_NEAR(got.color(50, 150)[1], pq(800), 0.004f) << "a highlight of the scene";
    EXPECT_NEAR(got.color(250, 150)[1], pq(200 * to_light(128 / 255.f)), 0.004f);
    EXPECT_NEAR(got.color(50, 20)[1], pq(200 * to_light(204 / 255.f)), 0.004f) << "interface";
    std::array<uint16_t, 768> half;
    for (size_t n = 0; n < half.size(); ++n) half[n] = uint16_t((n % 256) * 257 / 2);
    EXPECT_NEAR(read(p.hdr_signal(color.get(), 200, &half)).color(250, 150)[1], pq(200 * to_light(64 / 255.f)), 0.004f) << "the game's gamma ramp";
}
XMN_GPU_TESTS(GradingTest);
} // namespace
} // namespace xmn::render::enhanced::test
