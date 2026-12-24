#include "fixture.h"

namespace xmn::render::enhanced::test {
namespace {
class AntiAliasing : public EnhancedTest {
protected:
    void SetUp() override {
        EnhancedTest::SetUp();
        // A white plate that leans, before a dark wall.
        scene.quad({-20, -10, 30}, {20, -10, 30}, {20, 10, 30}, {-20, 10, 30}, {0.1f, 0.1f, 0.1f, 1});
        scene.quad({-1, -1.1f, 5}, {1.1f, -1, 5}, {1, 1.1f, 5}, {-1.1f, 1, 5}, {0.9f, 0.9f, 0.9f, 1});
        scene.half_pixel = false;
        scene.look({0, 0, 0}, {0, 0, 5}, kWidth, kHeight);
    }
    // Average of 8 x 8 rays for each pixel.
    float truth(uint32_t x, uint32_t y) const {
        float sum = 0;
        for (int n = 0; n < 64; ++n) sum += scene.cast(float(x) + (float(n % 8) + 0.5f) / 8 - 0.5f, float(y) + (float(n / 8) + 0.5f) / 8 - 0.5f)->color[0];
        return sum / 64;
    }
    // Mean difference to the truth over the pixels that an edge crosses.
    float error(const Image& got) const {
        float sum = 0;
        int count = 0;
        for (uint32_t y = 40; y < 160; ++y)
            for (uint32_t x = 100; x < 220; ++x) {
                const float t = truth(x, y);
                if (t < 0.15f || t > 0.85f) continue;
                sum += std::abs(got.color(x, y)[0] - t);
                ++count;
            }
        return sum / float(count);
    }
};

TEST_P(AntiAliasing, FiltersSmoothTheStepsOfEdges) {
    show();
    const Image rough = read(color.get());
    Fxaa fxaa;
    Smaa smaa;
    gpu::Texture *a = fxaa.run(*tools, color.get()), *b = smaa.run(*tools, color.get());
    save_picture(dev(), color.get(), "edges");
    save_picture(dev(), a, "fxaa");
    save_picture(dev(), b, "smaa");
    const float before = error(rough), with_fxaa = error(read(a)), with_smaa = error(read(b));
    EXPECT_GT(before, 0.15f);
    EXPECT_LT(with_fxaa, before * 0.6f);
    EXPECT_LT(with_smaa, before * 0.35f);
    for (gpu::Texture* t : {a, b}) {
        const Image i = read(t);
        EXPECT_COLOR(i.color(160, 100), rough.color(160, 100));
        EXPECT_COLOR(i.color(20, 20), rough.color(20, 20));
    }
}

TEST_P(AntiAliasing, TemporalFilterGathersSamples) {
    targets();
    TemporalAa taa;
    gpu::Texture* t = nullptr;
    View before;
    for (uint64_t n = 0; n < 32; ++n) {
        const auto jitter = TemporalAa::jitter(n);
        EXPECT_LE(std::abs(jitter[0]), 0.5f);
        scene.draw(dev(), color.get(), depth.get(), jitter);
        const SceneInput in = scene.input(color.get(), depth.get());
        const View now = make_view(in);
        tools->frame(block = make_frame(in, now, before, jitter));
        surfaces.find_distance(*tools, depth.get());
        t = taa.run(*tools, color.get(), surfaces, nullptr);
        before = now;
        next_frame();
    }
    save_picture(dev(), t, "taa");
    const Image got = read(t);
    EXPECT_LT(error(got), 0.06f);
    EXPECT_COLOR(got.color(160, 100), Color{0.9f, 0.9f, 0.9f, got.color(160, 100)[3]}, 0.01f);
}

TEST_P(AntiAliasing, TemporalFilterFollowsTheCamera) {
    // Fine stripes on the wall: were the past taken from the wrong place, they would run together.
    scene.quads.resize(1);
    for (int n = -30; n < 30; ++n) scene.quad({n * 0.5f, -8, 20}, {n * 0.5f + 0.25f, -8, 20}, {n * 0.5f + 0.25f, 8, 20}, {n * 0.5f, 8, 20}, {0.9f, 0.9f, 0.9f, 1});
    targets();
    TemporalAa taa;
    gpu::Texture* t = nullptr;
    View before;
    for (int n = 0; n < 16; ++n) {
        const float x = float(n) * 0.11f;
        scene.look({x, 0, 0}, {x, 0, 5}, kWidth, kHeight);
        const auto jitter = TemporalAa::jitter(uint64_t(n));
        scene.draw(dev(), color.get(), depth.get(), jitter);
        const SceneInput in = scene.input(color.get(), depth.get());
        const View now = make_view(in);
        tools->frame(make_frame(in, now, before, jitter));
        surfaces.find_distance(*tools, depth.get());
        t = taa.run(*tools, color.get(), surfaces, nullptr);
        before = now;
        next_frame();
    }
    save_picture(dev(), t, "taa-moving");
    const Image got = read(t);
    for (int n = 2; n < 8; ++n) {                  // seen from x = 1.65
        EXPECT_GT(at(got, scene.pixel({n * 0.5f + 0.125f, 1, 20}))[0], 0.7f) << n;
        EXPECT_LT(at(got, scene.pixel({n * 0.5f + 0.375f, 1, 20}))[0], 0.3f) << n;
    }
}

TEST_P(AntiAliasing, WhatMovesByItselfHasNoGhost) {
    // Stripes that change places between two pictures: every old colour also stands next to the pixel, so the limit alone keeps it.
    const auto stripes = [&](int phase) {
        scene.quads.resize(1);
        for (int n = -60; n < 60; ++n) if ((n + phase) & 1) scene.quad({n * 0.1f, -4, 8}, {n * 0.1f + 0.1f, -4, 8}, {n * 0.1f + 0.1f, 4, 8}, {n * 0.1f, 4, 8}, {0.9f, 0.9f, 0.9f, 1});
        scene.draw(dev(), color.get(), depth.get());
    };
    targets();
    scene.look({0, 0, 0}, {0, 0, 5}, kWidth, kHeight);
    const View view = make_view(scene.input(color.get(), depth.get()));
    std::vector<uint8_t> blue(size_t(kWidth) * kHeight * 4, 255);
    const Ref<Texture> alive = make_texture(kWidth, kHeight, Format::RGBA8, std::as_bytes(std::span(blue)));
    for (const bool marked : {false, true}) {
        TemporalAa taa;
        gpu::Texture* t = nullptr;
        for (int n = 0; n < 2; ++n) {
            stripes(n);
            tools->frame(make_frame(scene.input(color.get(), depth.get()), view, n ? view : View{}, {}));
            surfaces.find_distance(*tools, depth.get());
            t = taa.run(*tools, color.get(), surfaces, nullptr, marked ? alive.get() : nullptr);
            next_frame();
        }
        const Image now = read(color.get()), got = read(t);
        float worst = 0;
        for (uint32_t x = 60; x < 260; ++x) worst = std::max(worst, std::abs(now.color(x, 100)[0] - got.color(x, 100)[0]));
        if (marked) EXPECT_LT(worst, 0.01f); else EXPECT_GT(worst, 0.03f) << "then this test shows nothing";
    }
}

TEST_P(AntiAliasing, WhatWasHiddenLeavesNoTrail) {
    targets();
    TemporalAa taa;
    gpu::Texture* t = nullptr;
    const View view = [&] { return make_view(scene.input(color.get(), depth.get())); }();
    for (int n = 0; n < 2; ++n) {
        if (n) scene.quads.pop_back();             // the plate is gone
        scene.draw(dev(), color.get(), depth.get());
        tools->frame(make_frame(scene.input(color.get(), depth.get()), view, n ? view : View{}, {}));
        surfaces.find_distance(*tools, depth.get());
        t = taa.run(*tools, color.get(), surfaces, nullptr);
    }
    EXPECT_NEAR(read(t).color(160, 100)[0], 26 / 255.f, 0.01f);
}

TEST_P(AntiAliasing, SharpeningRaisesContrastWithinLimits) {
    // A soft step from 0.3 to 0.7 over four pixels.
    std::vector<uint8_t> v(size_t(kWidth) * kHeight * 4, 255);
    for (uint32_t y = 0; y < kHeight; ++y)
        for (uint32_t x = 0; x < kWidth; ++x)
            for (int c = 0; c < 3; ++c) v[(y * kWidth + x) * 4 + c] = uint8_t(255 * (0.3f + 0.4f * std::clamp((float(x) - 100) / 4, 0.f, 1.f)));
    const Ref<Texture> soft = make_texture(kWidth, kHeight, Format::RGBA8, std::as_bytes(std::span(v)));
    block = {.size = {float(kWidth), float(kHeight), 1.f / kWidth, 1.f / kHeight}};
    tools->frame(block);
    const Image was = read(soft.get());
    float last = 0;
    Sharpening s;
    for (const int percent : {15, 60, 100}) {
        const Image got = read(s.run(*tools, soft.get(), percent));
        const float step = got.color(104, 50)[0] - got.color(100, 50)[0];
        EXPECT_GT(step, was.color(104, 50)[0] - was.color(100, 50)[0]);
        EXPECT_GT(step, last);
        last = step;
        EXPECT_COLOR(got.color(20, 50), was.color(20, 50));
        EXPECT_COLOR(got.color(200, 50), was.color(200, 50));
    }
    EXPECT_LT(last, 0.7f);
}
XMN_GPU_TESTS(AntiAliasing);
} // namespace
} // namespace xmn::render::enhanced::test
