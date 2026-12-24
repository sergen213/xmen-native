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
    const auto material_of = [&](uint8_t share) {
        std::vector<uint8_t> v(size_t(kWidth) * kHeight * 4, 255);
        for (size_t n = 0; n < v.size(); n += 4) { v[n] = share; v[n + 1] = 64; }
        return make_texture(kWidth, kHeight, Format::RGBA8, std::as_bytes(std::span(v)));
    };
    const Ref<Texture> shiny = material_of(80), dull = material_of(0);
    ScreenReflections r;
    gpu::Texture* t = r.run(*tools, surfaces, radiance, shiny.get(), nullptr, 1);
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
    // What nothing is known of does not mirror.
    r.reset();
    EXPECT_EQ(at(read(r.run(*tools, surfaces, radiance, dull.get(), nullptr, 1)), scene.pixel(hit), 2)[3], 0);
    r.reset();
    EXPECT_EQ(at(read(r.run(*tools, surfaces, radiance, nullptr, nullptr, 1)), scene.pixel(hit), 2)[3], 0);
}

TEST_P(Lights, AirGlowsAroundLampsThatAreSeen) {
    scene.quad({-60, -40, 30}, {60, -40, 30}, {60, 40, 30}, {-60, 40, 30}, {0.1f, 0.1f, 0.1f, 1});
    scene.look({0, 0, 0}, {0, 0, 10}, kWidth, kHeight);
    // The light stands half a metre above the lamp that the picture shows, as in the game's levels.
    scene.lights = {{.kind = Light::Kind::Point, .position = {2, 0.5f, 10}, .color = {4, 2, 1}, .range = 8}};
    show();
    LightInAir air;
    EXPECT_EQ(at(read(air.run(*tools, surfaces, color.get(), Volumetrics::High, 1)), scene.pixel({2.5f, 0.5f, 10}), 4)[0], 0) << "nothing shines there";
    scene.quad({1.7f, -0.3f, 10}, {2.3f, -0.3f, 10}, {2.3f, 0.3f, 10}, {1.7f, 0.3f, 10}, {1, 1, 1, 1});
    show();
    // The same integral along the view, in small steps.
    const auto wanted = [&](float x, float y) {
        const Vec3 v = unit(scene.to_view(scene.cast(x, y)->place)), lamp = scene.to_view({2, 0, 10});
        double sum = 0;
        for (float t = 0.01f; t < 30; t += 0.02f) {
            const Vec3 d = lamp - v * t;
            const float away = std::sqrt(dot(d, d)), part = away / 6, window = std::max(1 - part * part, 0.f), cosine = dot(v, d) / away;
            sum += window * window / (1 + away * away * 16) * 0.8775f / std::pow(1.1225f - 0.7f * cosine, 1.5f) * 0.02f;
        }
        return float(sum * 4 * 0.6 / (4 * 3.14159265));
    };
    for (const auto quality : {Volumetrics::Low, Volumetrics::High}) {
        gpu::Texture* t = air.run(*tools, surfaces, color.get(), quality, 1);
        save_picture(dev(), t, "air");
        const Image light = read(t);
        for (const Vec3 place : {Vec3{2.8f, 0.5f, 10}, Vec3{4, 0, 10}, Vec3{0, 1.5f, 10}}) {
            const auto p = scene.pixel(place);
            const float want = wanted(p[0], p[1]);
            const Color got = at(light, p, 4);
            EXPECT_NEAR(got[0], want, want * 0.2f + 0.001f);
            EXPECT_NEAR(got[1], got[0] / 2, 0.01f);
        }
        EXPECT_LT(light.color(0, 0)[0], 0.0005f);
    }
}

TEST_P(Lights, CharactersCastTheirShadowOnTheFloorBelow) {
    // A plate 1 m above the floor, a light 4 m above the plate. y points up here.
    const Vec3 lamp{0.5f, 5, 5}, center{0, 1, 5};
    scene.floor(0, 30, {0.6f, 0.6f, 0.6f, 1});
    const Quad plate{{{-0.5f, 1, 4.5f}, {0.5f, 1, 4.5f}, {0.5f, 1, 5.5f}, {-0.5f, 1, 5.5f}}, {0.7f, 0.4f, 0.3f, 1}};
    scene.quads.push_back(plate);
    scene.look({0, 3, -1}, {0, 0.3f, 5}, kWidth, kHeight);
    for (const Shadows quality : {Shadows::Medium, Shadows::High, Shadows::Ultra}) {
        SCOPED_TRACE(int(quality));
        show();
        const uint32_t size = CharacterShadows::tile_size(quality);
        const Ref<Texture> atlas = make_target(size * 2, size, Format::D32F);
        // The second tile of the atlas, drawn as the game's own draws are: with another matrix.
        const ShadowTile tile = make_shadow_tile(lamp, center, 0.8f, {float(size), 0, float(size), float(size)});
        gpu::PassDesc pass;
        pass.depth = {.texture = atlas.get(), .load = gpu::Load::Clear};
        const Camera eye = scene.camera;
        scene.camera.view = tile.clip_from_world;
        scene.camera.projection = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        dev().begin_pass(pass);
        dev().set_viewport({tile.area[0], tile.area[1], tile.area[2], tile.area[3], 0, 1});
        scene.draw_quads(dev(), {plate}, scene.pipeline(dev(), true));
        dev().end_pass();
        scene.camera = eye;
        tools->frame(block);                       // the draws above took its place
        SceneInput in = scene.input(color.get(), depth.get());
        in.shadows = {&tile, 1};
        in.shadow_atlas = atlas.get();
        CharacterShadows shadows;
        gpu::Texture* t = shadows.run(*tools, surfaces, in, make_view(in), quality);
        save_picture(dev(), t, "character-shadow");
        const Image left = read(t);
        // The light throws a point (x, 1, z) to lamp + (point - lamp) * 5 / 4.
        const auto thrown = [&](float x, float z) { return Vec3{lamp[0] + (x - lamp[0]) * 1.25f, 0, lamp[2] + (z - lamp[2]) * 1.25f}; };
        EXPECT_LT(at(left, scene.pixel(thrown(-0.3f, 5)))[0], 0.05f) << "in the middle";
        EXPECT_LT(at(left, scene.pixel(thrown(-0.1f, 4.75f)))[0], 0.05f);
        for (const Vec3 place : {thrown(-0.8f, 5), thrown(0.8f, 5), thrown(0, 5.85f), Vec3{2, 0, 5}, Vec3{0, 0, 9}}) EXPECT_GT(at(left, scene.pixel(place))[0], 0.95f);
        EXPECT_GT(at(left, scene.pixel({0.3f, 1, 5}))[0], 0.95f) << "no acne on the plate itself";
        // Half way at the edge.
        EXPECT_NEAR(at(left, scene.pixel(thrown(-0.5f, 5)))[0], 0.5f, 0.35f);
    }
}

TEST_P(Lights, RaysAgreeWithTheScene) {
    gpu::RayTracing* rays = dev().ray_tracing();
    if (!rays) GTEST_SKIP() << "no ray query";
    // A wall on a floor, a red one behind the camera that only rays can find, and a plate with a lamp above it.
    scene.floor(0, 30, {0.6f, 0.6f, 0.6f, 1});
    scene.quad({-20, 0, 9}, {20, 0, 9}, {20, 6, 9}, {-20, 6, 9}, {0.1f, 0.7f, 0.1f, 1});
    const Quad behind{{{-20, 0, -4}, {20, 0, -4}, {20, 6, -4}, {-20, 6, -4}}, {1, 0, 0, 1}}, plate{{{-0.5f, 1, 4.5f}, {0.5f, 1, 4.5f}, {0.5f, 1, 5.5f}, {-0.5f, 1, 5.5f}}, {0.7f, 0.4f, 0.3f, 1}};
    scene.quads.push_back(plate);
    scene.look({0, 3, -1}, {0, 0.3f, 6}, kWidth, kHeight);
    show();
    std::vector<Quad> all = scene.quads;
    all.push_back(behind);
    std::vector<Ref<gpu::AccelerationStructure>> parts;
    std::vector<gpu::RayInstance> instances;
    std::vector<Color> colors;
    for (const Quad& q : all) {
        float v[6][3];
        int k = 0;
        for (const int n : {0, 1, 2, 0, 2, 3}) { const Vec3 p = scene.to_view(q.corners[n]); std::copy(p.begin(), p.end(), v[k++]); }
        gpu::RayGeometry g;
        g.vertices = dev().upload(gpu::test::bytes_of(v));
        g.stride = 12;
        g.vertex_count = 6;
        parts.push_back(rays->build_geometry({&g, 1}, true));
        gpu::RayInstance i;
        i.geometry = parts.back().get();
        i.transform = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
        i.id = uint32_t(colors.size());
        i.mask = &q == &all[2] ? character_mask(0) : 1;
        instances.push_back(i);
        colors.push_back(q.color);
    }
    const Ref<gpu::AccelerationStructure> world = rays->build_scene(instances);
    ASSERT_TRUE(world);
    const RayWorld all_rays{world.get(), dev().upload(std::as_bytes(std::span(colors)))};
    radiance.run(*tools, color.get());
    bind_rays(*tools, all_rays);

    Occlusion o;
    const Image open = read(o.run(*tools, surfaces, AmbientOcclusion::RayTraced, 1));
    EXPECT_GT(at(open, scene.pixel({-2.8f, 0, 4}), 2)[0], 0.95f);
    EXPECT_NEAR(at(open, scene.pixel({-4, 0, 8.9f}), 2)[0], 0.55f, 0.12f) << "a wall hides half of the sky";

    const ShadowTile tile = make_shadow_tile({0.5f, 5, 5}, {0, 1, 5}, 0.8f, {});
    SceneInput in = scene.input(color.get(), depth.get());
    in.shadows = {&tile, 1};
    in.rays = all_rays;
    CharacterShadows shadows;
    const Image left = read(shadows.run(*tools, surfaces, in, make_view(in), Shadows::RayTraced));
    EXPECT_LT(at(left, scene.pixel({-0.5f, 0, 5}))[0], 0.05f);
    for (const Vec3 place : {Vec3{1.2f, 0, 5}, Vec3{-1.5f, 0, 5}, Vec3{0, 0, 8}}) EXPECT_GT(at(left, scene.pixel(place))[0], 0.95f);

    // A mirror on the floor right in front of the camera would show the green wall; one on the wall shows the red one behind the camera.
    std::vector<uint8_t> v(size_t(kWidth) * kHeight * 4, 255);
    for (size_t n = 0; n < v.size(); n += 4) v[n + 1] = 0;
    const Ref<Texture> shiny = make_texture(kWidth, kHeight, Format::RGBA8, std::as_bytes(std::span(v)));
    ScreenReflections r;
    const Image mirrored = read(r.run(*tools, surfaces, radiance, shiny.get(), nullptr, 1, true));
    const Color red = at(mirrored, scene.pixel({3, 2.5f, 9}), 2), green = at(mirrored, scene.pixel({3, 0, 5}), 2);
    EXPECT_GT(red[3], 0.9f);
    EXPECT_GT(red[0], 0.1f);
    EXPECT_LT(red[1], 0.01f);
    EXPECT_NEAR(green[1] / green[3], to_light(0.7f), 0.05f) << "the picture's own colour where the wall is on the screen";

    Bounce b;
    const Image bounced = read(b.run(*tools, surfaces, radiance, nullptr, 1, true));
    const Color foot = at(bounced, scene.pixel({-5, 0, 8.5f}), 2);
    EXPECT_GT(foot[1], foot[0] * 1.5f) << "green light at the foot of the green wall";
    dev().ray_tracing()->set_scene(nullptr);
}

TEST_P(Lights, LightingLeavesFogAlone) {
    // Two walls of equal colour, the far one deep in fog. Darkening the surface must not darken the fog.
    const float fog = 0.4f, wall = 0.6f;
    const auto mixed = [&](float z) { const float clear = std::clamp((20 - z) / 15, 0.f, 1.f); return wall * clear + fog * (1 - clear); };
    scene.quad({-20, -10, 17}, {0, -10, 17}, {0, 10, 17}, {-20, 10, 17}, {mixed(17), mixed(17), mixed(17), 1});
    scene.quad({0, -10, 4}, {20, -10, 4}, {20, 10, 4}, {0, 10, 4}, {wall, wall, wall, 1});
    scene.look({0, 0, 0}, {0, 0, 5}, kWidth, kHeight);
    show();
    SceneInput in = scene.input(color.get(), depth.get());
    in.fog = {true, 5, 20, {fog, fog, fog}};
    tools->frame(make_frame(in, make_view(in), {}, {}));
    std::vector<uint16_t> data;
    for (uint32_t n = 0; n < kWidth * kHeight; ++n) { data.push_back(0x3400); data.push_back(0x4000); } // a quarter of the light
    const Ref<Texture> dark = make_texture(kWidth, kHeight, Format::RG16F, std::as_bytes(std::span(data)));
    Ref<Texture> copy;
    apply_lighting(*tools, surfaces, {.shadows = dark.get()}, tools->single(color.get(), copy, true), nullptr, color.get());
    const Image got = read(color.get());
    const float darker = std::pow(1 - 0.92f * 0.75f, 1 / 2.2f);
    EXPECT_NEAR(got.color(240, 100)[0], wall * darker, 0.01f);
    EXPECT_NEAR(got.color(60, 100)[0], wall * darker * 0.2f + fog * 0.8f, 0.01f);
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
