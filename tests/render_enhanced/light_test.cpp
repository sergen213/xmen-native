// Bounced light, reflections, light in the air, and how all of it gets into the picture.
#include "fixture.h"

namespace xmn::render::enhanced::test {
namespace {
class Lights : public EnhancedTest {
protected:
    Radiance radiance;
    void TearDown() override { radiance = {}; EnhancedTest::TearDown(); }
};

TEST_P(Lights, RadianceIsTheSceneAsLight) {
    scene.quad({-20, -10, 10}, {20, -10, 10}, {20, 10, 10}, {-20, 10, 10}, {0.5f, 1, 0, 1});
    scene.look({0, 0, 0}, {0, 0, 10}, kWidth, kHeight);
    show();
    radiance.run(*tools, color.get());
    for (const uint32_t level : {0u, 4u}) EXPECT_COLOR(read(radiance.texture.get(), level).color(5, 5), Color{to_light(128 / 255.f), 1, 0, 1}, 0.01f);
}

TEST_P(Lights, ARedWallColoursTheFloorBesideIt) {
    scene.floor(0, 20, {0.6f, 0.6f, 0.6f, 1});
    scene.quad({-2, 0, 0}, {-2, 0, 8}, {-2, 4, 8}, {-2, 4, 0}, {1, 0.1f, 0.1f, 1});
    scene.look({2, 3, -3}, {-1, 0.5f, 4}, kWidth, kHeight);
    show();
    radiance.run(*tools, color.get());
    Bounce b;
    gpu::Texture* t = nullptr;
    for (int n = 0; n < 12; ++n) {                 // the noise of one picture is large
        tools->frame(block);
        t = b.run(*tools, surfaces, radiance, nullptr, 1);
        next_frame();
        ++block.counts[0];
        std::copy_n(make_frame(scene.input(color.get(), depth.get()), make_view(scene.input(color.get(), depth.get())), make_view(scene.input(color.get(), depth.get())), {}).previous_pixel, 16, block.previous_pixel);
        block.counts[3] = 1;
    }
    save_picture(dev(), t, "bounce");
    const Image light = read(t);
    const Color near = at(light, scene.pixel({-1.6f, 0, 4}), 2), far = at(light, scene.pixel({3.4f, 0, 4}), 2);
    // At the foot of a wall about half of what arrives comes from the wall. It is not seen in full height, and light fades with the
    // distance the pass looks at, so less than 0.5 and clearly more than nothing.
    EXPECT_GT(near[0], 0.15f);
    EXPECT_LT(near[0], 0.6f);
    EXPECT_LT(near[1], near[0] * 0.2f) << "the light has the colour of the wall";
    EXPECT_LT(far[0], 0.02f);
}

TEST_P(Lights, TheFloorMirrorsWhatStandsOnIt) {
    scene.floor(0, 30, {0.2f, 0.2f, 0.2f, 1});
    scene.box({-1, 0, 5}, {1, 2, 6}, {0.1f, 0.9f, 0.1f, 1});
    const Vec3 eye{0, 1.5f, -1};
    scene.look(eye, {0, 0.5f, 5}, kWidth, kHeight);
    show();
    radiance.run(*tools, color.get());
    ScreenReflections r;
    gpu::Texture* t = r.run(*tools, surfaces, radiance, nullptr, nullptr, 1);
    save_picture(dev(), t, "reflections");
    const Image mirrored = read(t);
    // The place on the floor where the eye sees the point (0, 0.6, 5) of the box: by equal angles.
    const float share = eye[1] / (eye[1] + 0.6f);
    const Vec3 hit{0, 0, eye[2] + (5 - eye[2]) * share};
    const Color c = at(mirrored, scene.pixel(hit), 2);
    EXPECT_GT(c[3], 0.6f);
    EXPECT_NEAR(c[1] / c[3], to_light(0.9f), 0.08f);
    EXPECT_NEAR(c[0] / c[3], to_light(0.1f), 0.08f);
    // Beside the box the ray meets nothing.
    EXPECT_LT(at(mirrored, scene.pixel({-2.5f, 0, hit[2]}), 2)[3], 0.05f);
    // The box itself is upright, and nothing says that it is polished.
    EXPECT_EQ(at(mirrored, scene.pixel({0, 1, 5}), 2)[3], 0);

    // A material picture is believed instead of the guess.
    const std::vector<uint8_t> rough(size_t(kWidth) * kHeight * 4, 255);
    std::vector<uint8_t> dull = rough;
    for (size_t n = 0; n < dull.size(); n += 4) dull[n] = 0;
    const Ref<Texture> material = make_texture(kWidth, kHeight, Format::RGBA8, std::as_bytes(std::span(dull)));
    block.up[3] = 1;
    tools->frame(block);
    r.reset();
    EXPECT_EQ(at(read(r.run(*tools, surfaces, radiance, material.get(), nullptr, 1)), scene.pixel(hit), 2)[3], 0);
}

TEST_P(Lights, LampsGlowInTheAir) {
    scene.quad({-60, -40, 30}, {60, -40, 30}, {60, 40, 30}, {-60, 40, 30}, {0.1f, 0.1f, 0.1f, 1});
    scene.look({0, 0, 0}, {0, 0, 10}, kWidth, kHeight);
    scene.lights = {{.kind = Light::Kind::Point, .position = {2, 0, 10}, .color = {4, 2, 1}, .range = 8}};
    show();
    LightInAir air;
    // The same integral along the view, in small steps.
    const auto wanted = [&](float x, float y) {
        const Vec3 v = unit(scene.to_view(scene.cast(x, y)->place)), lamp = scene.to_view({2, 0, 10});
        double sum = 0;
        for (float t = 0.01f; t < 30; t += 0.02f) {
            const Vec3 d = lamp - v * t;
            const float away = std::sqrt(dot(d, d)), part = away / 8, window = std::max(1 - part * part * part * part, 0.f), cosine = dot(v, d) / away;
            sum += window * window / (away * away + 0.01f) * 0.8775f / std::pow(1.1225f - 0.7f * cosine, 1.5f) * 0.02f;
        }
        return float(sum * 4 * 0.12 / (4 * 3.14159265));
    };
    for (const auto quality : {Volumetrics::Low, Volumetrics::High}) {
        gpu::Texture* t = air.run(*tools, surfaces, quality, 1);
        save_picture(dev(), t, "air");
        const Image light = read(t);
        for (const Vec3 place : {Vec3{2.5f, 0.5f, 10}, Vec3{4, 0, 10}, Vec3{0, 2, 10}}) {
            const auto p = scene.pixel(place);
            const float want = wanted(p[0], p[1]);
            const Color got = at(light, p, 4);
            EXPECT_NEAR(got[0], want, want * 0.12f + 0.001f);
            EXPECT_NEAR(got[1], got[0] / 2, 0.01f);
        }
        EXPECT_LT(light.color(0, 0)[0], 0.0002f) << "nearly beyond its range";
    }
    // Hidden behind a wall that is nearer than the lamp's reach.
    scene.quad({-20, -10, 1.5f}, {20, -10, 1.5f}, {20, 10, 1.5f}, {-20, 10, 1.5f}, {0.5f, 0.5f, 0.5f, 1});
    show();
    EXPECT_EQ(at(read(air.run(*tools, surfaces, Volumetrics::Low, 1)), scene.pixel({2, 0, 10}), 4)[0], 0);
}

TEST_P(Lights, LightingKeepsTheSamplesOfEdges) {
    if (dev().info().max_samples < 4) GTEST_SKIP() << "no multisampling";
    // Half of the light goes from the front of a white plate; its edge against black must stay as smooth as it was.
    scene.quad({-20, -10, 30}, {20, -10, 30}, {20, 10, 30}, {-20, 10, 30}, {0, 0, 0, 1});
    scene.quad({-1, -1, 5}, {1, -1.3f, 5}, {1.3f, 1, 5}, {-0.7f, 1.3f, 5}, {0.8f, 0.8f, 0.8f, 1});
    scene.look({0, 0, 0}, {0, 0, 5}, kWidth, kHeight);
    show(0, 4);
    const Image before = read(color.get());
    // A picture of open shares that is 0.5 everywhere.
    const uint16_t half_and_far[2] = {0x3800, 0};
    std::vector<uint16_t> data;
    for (uint32_t n = 0; n < kWidth / 2 * (kHeight / 2); ++n) data.insert(data.end(), half_and_far, half_and_far + 2);
    const Ref<Texture> half = make_texture(kWidth / 2, kHeight / 2, Format::RG16F, std::as_bytes(std::span(data)));
    Ref<Texture> copy;
    apply_lighting(*tools, surfaces, {.occlusion = half.get()}, tools->single(color.get(), copy, true), nullptr, color.get());
    const Image after = read(color.get());
    const float full = before.color(160, 100)[0], now = after.color(160, 100)[0];
    // Bright pixels keep more: the share of the pass itself.
    const float bright = std::clamp((0.8f - 0.35f) / 0.55f, 0.f, 1.f), share = 1 - 0.6f * bright * bright * (3 - 2 * bright);
    EXPECT_NEAR(now, full * std::pow(1 - share * (1 - 0.51f), 1 / 2.2f), 0.012f);
    int edges = 0;
    for (uint32_t y = 0; y < kHeight; ++y)
        for (uint32_t x = 0; x < kWidth; ++x) {
            const float a = before.color(x, y)[0] / full, b = after.color(x, y)[0];
            if (a < 0.2f || a > 0.8f) continue;
            ++edges;
            EXPECT_GT(b, 0.05f);
            EXPECT_LT(b, full * a + 0.01f) << "never brighter than before";
        }
    EXPECT_GT(edges, 100);
}

TEST_P(Lights, NothingToAddChangesNothing) {
    scene.floor(0, 20, {0.3f, 0.55f, 0.8f, 1});
    scene.look({0, 2, 0}, {0, 0, 5}, kWidth, kHeight);
    for (const uint32_t curve : {0u, 1u, 2u}) {
        show(curve);
        const Image before = read(color.get());
        std::vector<uint16_t> open, none(size_t(kWidth / 2) * (kHeight / 2) * 4);
        for (uint32_t n = 0; n < kWidth / 2 * (kHeight / 2); ++n) { open.push_back(0x3c00); open.push_back(0); }
        const Ref<Texture> share = make_texture(kWidth / 2, kHeight / 2, Format::RG16F, std::as_bytes(std::span(open)));
        const Ref<Texture> dark = make_texture(kWidth / 2, kHeight / 2, Format::RGBA16F, std::as_bytes(std::span(none)));
        Ref<Texture> copy;
        apply_lighting(*tools, surfaces, {.occlusion = share.get(), .bounce = dark.get(), .reflections = dark.get()}, tools->single(color.get(), copy, true), nullptr, color.get());
        EXPECT_EQ(read(color.get()).bytes, before.bytes) << "curve " << curve;
    }
}
XMN_GPU_TESTS(Lights);
} // namespace
} // namespace xmn::render::enhanced::test
