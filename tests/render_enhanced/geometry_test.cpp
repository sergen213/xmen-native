// Distance, normals, occlusion, contact shadows, soft particles.
#include "fixture.h"

namespace xmn::render::enhanced::test {
namespace {
class Geometry : public EnhancedTest {};

Vec3 decode(const Color& c) {
    Vec3 n{c[0], c[1], 1 - std::abs(c[0]) - std::abs(c[1])};
    if (n[2] < 0) n = {(1 - std::abs(c[1])) * (c[0] >= 0 ? 1.f : -1.f), (1 - std::abs(c[0])) * (c[1] >= 0 ? 1.f : -1.f), n[2]};
    return unit(n);
}
void room(Scene& s) {
    s.floor(0, 20, {0.6f, 0.6f, 0.6f, 1});
    s.quad({-20, 0, 6}, {20, 0, 6}, {20, 10, 6}, {-20, 10, 6}, {0.5f, 0.5f, 0.5f, 1});
    s.box({-0.5f, 0, 2}, {0.5f, 1, 3}, {0.7f, 0.4f, 0.3f, 1});
}

TEST_P(Geometry, DistanceAndNormalsAreThoseOfTheScene) {
    for (const bool left : {true, false})
        for (const uint32_t samples : {1u, 4u}) {
            SCOPED_TRACE(testing::Message() << "left-handed " << left << ", samples " << samples);
            if (samples > dev().info().max_samples) continue;
            scene.quads.clear();
            room(scene);
            // Far from the origin, as in a large level.
            for (Quad& q : scene.quads) for (Vec3& c : q.corners) c = c + Vec3{900, 30, -2000};
            scene.look({902, 32, -2003}, {900, 30.5f, -1997}, kWidth, kHeight, 45, left);
            show(0, samples);
            const Image distance = read(surfaces.distance.get()), normals = read(surfaces.normals.get()), coarse = read(surfaces.distance.get(), 2);
            int looked = 0, close_normals = 0;
            for (uint32_t y = 3; y < kHeight; y += 7)
                for (uint32_t x = 3; x < kWidth; x += 7) {
                    const auto hit = scene.cast(float(x), float(y));
                    ASSERT_TRUE(hit);
                    const auto beside = scene.cast(float(x) + 1, float(y) + 1), before = scene.cast(float(x) - 1, float(y) - 1);
                    if (!beside || !before || dot(beside->normal, hit->normal) < 0.99f || dot(before->normal, hit->normal) < 0.99f) continue; // on an edge
                    ++looked;
                    // With several samples the first one lies up to half a pixel away.
                    ASSERT_NEAR(distance.color(x, y)[0], hit->distance, hit->distance * (samples > 1 ? 0.02f : 0.002f)) << x << ", " << y;
                    const Vec3 want = scene.to_view(hit->normal, true);
                    close_normals += dot(decode(normals.color(x, y)), want) > 0.995f;
                }
            EXPECT_GT(looked, 900);
            EXPECT_GE(close_normals, looked * 98 / 100);
            EXPECT_EQ(coarse.color(10, 12)[0], distance.color(40, 48)[0]) << "coarse levels hold real samples";
        }
}

TEST_P(Geometry, NothingDrawnIsBackground) {
    scene.box({-1, -1, 4}, {1, 1, 5}, {1, 1, 1, 1});
    scene.look({0, 0, -4}, {0, 0, 0}, kWidth, kHeight);
    show();
    EXPECT_GT(read(surfaces.distance.get()).color(3, 3)[0], 50000);
    Occlusion o;
    for (const auto kind : {AmbientOcclusion::Ssao, AmbientOcclusion::Gtao}) EXPECT_FLOAT_EQ(read(o.run(*tools, surfaces, kind, 1)).color(2, 2)[0], 1);
}

TEST_P(Geometry, OcclusionDarkensCornersOnly) {
    room(scene);
    scene.look({3, 3, -3}, {0, 0.5f, 5}, kWidth, kHeight);
    show();
    save_picture(dev(), color.get(), "room");
    for (const auto kind : {AmbientOcclusion::Ssao, AmbientOcclusion::Gtao}) {
        SCOPED_TRACE(kind == AmbientOcclusion::Ssao ? "SSAO" : "GTAO");
        Occlusion o;
        gpu::Texture* t = o.run(*tools, surfaces, kind, 1);
        save_picture(dev(), t, kind == AmbientOcclusion::Ssao ? "ssao" : "gtao");
        const Image share = read(t);
        const auto seen = [&](Vec3 p) { return at(share, scene.pixel(p), 2)[0]; };
        EXPECT_GT(seen({2, 0, 1}), 0.95f) << "open floor";
        EXPECT_GT(seen({-2.5f, 3, 6}), 0.95f) << "open wall";
        const float corner = seen({-2.5f, 0, 5.85f}), further = seen({-2.5f, 0, 5.2f});
        EXPECT_LT(corner, kind == AmbientOcclusion::Ssao ? 0.85f : 0.75f) << "a wall hides half of the sky over the floor at its foot";
        EXPECT_GT(corner, 0.35f);
        EXPECT_LT(corner, further - 0.05f);
        EXPECT_LT(further, seen({-2.5f, 0, 3.5f}) + 0.01f);
        EXPECT_LT(seen({0.6f, 0, 2.5f}), 0.8f) << "beside the box";
    }
}

TEST_P(Geometry, OcclusionDoesNotLeakOverEdges) {
    // A plate high in front of a wall: too far away to darken it.
    scene.quad({-20, -10, 30}, {20, -10, 30}, {20, 10, 30}, {-20, 10, 30}, {0.5f, 0.5f, 0.5f, 1});
    scene.quad({-1, -1, 5}, {1, -1, 5}, {1, 1, 5}, {-1, 1, 5}, {0.8f, 0.8f, 0.8f, 1});
    scene.look({0, 0, 0}, {0, 0, 5}, kWidth, kHeight);
    show();
    Occlusion o;
    for (const auto kind : {AmbientOcclusion::Ssao, AmbientOcclusion::Gtao}) {
        const Image share = read(o.run(*tools, surfaces, kind, 1));
        float lowest = 1;
        for (uint32_t y = 0; y < kHeight / 2; ++y) for (uint32_t x = 0; x < kWidth / 2; ++x) lowest = std::min(lowest, share.color(x, y)[0]);
        EXPECT_GT(lowest, 0.9f);
    }
}

TEST_P(Geometry, ContactShadowsFallAwayFromTheLight) {
    scene.floor(0, 20, {0.6f, 0.6f, 0.6f, 1});
    scene.box({-0.1f, 0, 2}, {0.1f, 0.2f, 2.2f}, {0.7f, 0.4f, 0.3f, 1});
    scene.look({0, 1.5f, 0}, {0, 0, 2.2f}, kWidth, kHeight);
    scene.lights = {{.kind = Light::Kind::Directional, .direction = {1, -1, 0}, .color = {1, 1, 1}}};
    show();
    ContactShadows c;
    gpu::Texture* t = c.run(*tools, surfaces, 1, 1);
    save_picture(dev(), t, "contact");
    const Image left = read(t);
    EXPECT_LT(at(left, scene.pixel({0.17f, 0, 2.1f}), 2)[0], 0.35f) << "in the shadow";
    EXPECT_GT(at(left, scene.pixel({-0.2f, 0, 2.1f}), 2)[0], 0.98f) << "on the side of the light";
    EXPECT_GT(at(left, scene.pixel({0.5f, 0, 2.1f}), 2)[0], 0.98f) << "beyond the shadow";
    // A weak lamp far away hardly matters next to the ambient light.
    scene.lights = {{.kind = Light::Kind::Point, .position = {-3, 3, 2.1f}, .color = {0.1f, 0.1f, 0.1f}, .range = 10}};
    show();
    EXPECT_GT(at(read(c.run(*tools, surfaces, 1, 1)), scene.pixel({0.17f, 0, 2.1f}), 2)[0], 0.9f);
}

TEST_P(Geometry, SoftParticlesFadeWhereTheyTouch) {
    scene.quad({-20, -10, 10}, {20, -10, 10}, {20, 10, 10}, {-20, 10, 10}, {0, 0, 0, 1});
    scene.look({0, 0, 0}, {0, 0, 10}, kWidth, kHeight);
    show();
    // The end of the game's own pixel shader, as shader::inject_epilogue puts it together.
    const std::string fragment = "layout(location = 0) in vec4 v_color; layout(location = 0) out vec4 oC0;\n" + std::string(soft_declarations()) +
                                 "void main() { oC0 = v_color;\n" + soft_code(SoftBlend::Alpha) + "}";
    const std::string vertex = R"(
        layout(XMN_UBO(0), std140) uniform Transform { mat4 view, projection; };
        layout(location = 0) in vec3 position; layout(location = 1) in vec4 color; layout(location = 0) out vec4 v_color;
        void main() { v_color = color; gl_Position = projection * (view * vec4(position, 1.0)); })";
    gpu::PipelineDesc p = scene.pipeline(dev());
    p.program = program(vertex, fragment).get();
    p.depth_write = false;
    p.blend[0] = {.enable = true, .src = gpu::Blend::SrcAlpha, .dst = gpu::Blend::InvSrcAlpha};
    ASSERT_EQ(soft_blend(p.blend[0]), SoftBlend::Alpha);
    begin(color.get(), gpu::Load::Load, {}, depth.get(), gpu::Load::Load);
    dev().set_viewport({0.5f, 0.5f, float(kWidth), float(kHeight), 0, 1});
    dev().set_texture(kSoftTexture, surfaces.distance.get(), kPoint);
    const SoftBlock soft = soft_block(block, 0.5f);
    dev().set_uniforms(kSoftUniforms, dev().upload(gpu::test::bytes_of(soft)));
    // A sheet that leans into the wall: 1 m in front of it at the left, on it at the right.
    const float x = 3;
    scene.draw_quads(dev(), {{{{-x, -2, 9}, {x, -2, 10}, {x, 2, 10}, {-x, 2, 9}}, {1, 1, 1, 1}}}, p);
    dev().end_pass();
    dev().set_texture(kSoftTexture, nullptr, {});
    const Image got = read(color.get());
    for (const float part : {0.2f, 0.45f, 0.6f, 0.75f, 0.9f}) {
        const float z = 9 + part, before = 1 - part;
        EXPECT_NEAR(at(got, scene.pixel({-x + 2 * x * part, 0, z}))[0], std::min(before / 0.5f, 1.f), 0.03f) << part;
    }
    EXPECT_EQ(soft_blend({}), std::nullopt);
    EXPECT_EQ(soft_blend({.enable = true, .src = gpu::Blend::One, .dst = gpu::Blend::One}), SoftBlend::Add);
    EXPECT_EQ(soft_blend({.enable = true, .src = gpu::Blend::DstColor, .dst = gpu::Blend::Zero}), SoftBlend::Multiply);
}
XMN_GPU_TESTS(Geometry);
} // namespace
} // namespace xmn::render::enhanced::test
