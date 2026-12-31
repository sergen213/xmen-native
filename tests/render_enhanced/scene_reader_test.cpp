// What render::SceneReader finds in a frame made by hand. The shaders are small ones of our own that fetch their constants the way
// the game's do.
#include <gtest/gtest.h>
#include <array>
#include <cmath>
#include <cstring>
#include "../shader/asm.h"
#include "render/ray_scene.h"

namespace xmn::render {
namespace {
using enhanced::Light, enhanced::Vec3;

std::vector<uint32_t> code(std::string_view text) {
    std::string error;
    auto out = shader::test::assemble(text, error);
    EXPECT_TRUE(error.empty()) << error;
    return out;
}
const char* const kLamp = R"(vs_1_1
dcl_position v0
dcl_normal v2
mov r11, v0
dp4 r5.x, r11, c10
dp4 r5.y, r11, c11
dp4 r5.z, r11, c12
dp4 r5.w, r11, c13
add r0, c30, -r11
dp3 r0.w, r0, r0
rsq r1.w, r0.w
mul r1.xyz, r0.xyz, r1.w
dst r4, r0.w, r1.w
dp3 r4.w, r4.xyz, c31.xyz
rcp r0.y, r4.w
dp3 r0.x, v2, r1
mul r0.x, r0.y, r0.x
mul r6.xyz, r0.xxx, c29
dp3 r0.x, v2, -c32
mad r6.xyz, r0.xxx, c33, r6
mov oD0, r6
mov oPos, r5
)";
const char* const kMirror = R"(vs_1_1
dcl_position v0
dcl_texcoord v9
mov r11, v0
dp4 r5.x, r11, c10
dp4 r5.y, r11, c11
dp4 r5.z, r11, c12
dp4 r5.w, r11, c13
m4x4 r0, r11, c18
mov oT0, v9
mad oT1.xy, r0.xy, c4.y, c4.y
mov oPos, r5
)";
const char* const kVolume = R"(vs_1_1
dcl_position v0
dcl_blendindices v13
mov a0.x, v13.x
dp4 r11.x, v0, c[a0.x]
dp4 r11.y, v0, c[a0.x + 1]
dp4 r11.z, v0, c[a0.x + 2]
mov r11.w, c2.z
add r2.xyz, r11.xyz, -c0.xyz
slt r3.x, r2.x, c1.w
mad r1, r2, r3.x, r11
m4x4 r5, r1, c3
mov oPos, r5
)";
const char* const kSkin = R"(vs_1_1
dcl_position v0
dcl_blendindices v13
mov a0.x, v13.x
dp4 r11.x, v0, c[a0.x]
dp4 r11.y, v0, c[a0.x + 1]
dp4 r11.z, v0, c[a0.x + 2]
mov r11.w, c2.z
dp4 r5.x, r11, c5
dp4 r5.y, r11, c6
dp4 r5.z, r11, c7
dp4 r5.w, r11, c8
mov oPos, r5
)";

constexpr const char* kSky = R"(vs_1_1
dcl_position v0
m4x4 r0, v0, c10
mov r5, r0
mov r0, c4
mov oPos, r5
)";

TEST(VertexFacts, FollowsThePositionThroughTemporaries) { EXPECT_EQ(read_vertex_shader(code(kSky)).clip, 10); }
TEST(VertexFacts, FindsConstantsByWhatTheShaderDoesWithThem) {
    const VertexFacts lamp = read_vertex_shader(code(kLamp));
    EXPECT_EQ(lamp.clip, 10);
    ASSERT_EQ(lamp.lights.size(), 2u);
    EXPECT_EQ(lamp.lights[0].kind, Light::Kind::Point);
    EXPECT_EQ(lamp.lights[0].position, 30);
    EXPECT_EQ(lamp.lights[0].attenuation, 31);
    EXPECT_EQ(lamp.lights[0].color, 29);
    EXPECT_EQ(lamp.lights[1].kind, Light::Kind::Directional);
    EXPECT_EQ(lamp.lights[1].direction, 32);
    EXPECT_EQ(lamp.lights[1].color, 33);
    EXPECT_FALSE(lamp.mirrors);
    const VertexFacts mirror = read_vertex_shader(code(kMirror));
    EXPECT_EQ(mirror.clip, 10) << "the matrix that reaches oPos, not the later one";
    EXPECT_TRUE(mirror.mirrors);
    const VertexFacts volume = read_vertex_shader(code(kVolume));
    EXPECT_EQ(volume.clip, 3);
    EXPECT_EQ(volume.volume_light, 0);
    EXPECT_EQ(volume.volume_limit, 1 * 4 + 3);
    const VertexFacts skin = read_vertex_shader(code(kSkin));
    EXPECT_EQ(skin.clip, 5);
    EXPECT_TRUE(skin.skinned);
    EXPECT_EQ(skin.volume_light, -1);
    EXPECT_EQ(read_vertex_shader(std::vector<uint32_t>{1, 2, 3}).clip, -1) << "garbage";
}

// A camera somewhere in a level, looking askew; the world's y axis points down.
struct Built {
    d3d9::Frame frame;
    d3d9::TextureResource color, depth;
    std::vector<std::unique_ptr<d3d9::ShaderResource>> shaders;
    std::vector<std::unique_ptr<d3d9::PipelineState>> pipelines;
    enhanced::Camera camera;

    Built() {
        frame.targets.push_back({});
        frame.targets[0].color[0] = &color;
        frame.targets[0].depth = &depth;
        const float a = 0.7f, b = 0.3f, eye[3]{-70, -20, 5};
        const float right[3]{std::cos(a), 0, -std::sin(a)}, forward[3]{std::sin(a) * std::cos(b), std::sin(b), std::cos(a) * std::cos(b)};
        const float up[3]{forward[1] * right[2] - forward[2] * right[1], forward[2] * right[0] - forward[0] * right[2], forward[0] * right[1] - forward[1] * right[0]};
        for (int n = 0; n < 3; ++n) { camera.view[n * 4] = right[n]; camera.view[n * 4 + 1] = up[n]; camera.view[n * 4 + 2] = -forward[n]; }
        for (int c = 0; c < 3; ++c) for (int n = 0; n < 3; ++n) camera.view[12 + c] -= eye[n] * camera.view[n * 4 + c];
        camera.view[15] = 1;
        camera.projection = {1.24f, 0, 0, 0, 0, 2.2f, 0, 0, 0, 0, -1.0002f, -1, 0, 0, -0.1f, 0};
    }
    // Object to world: turned by `angle` around y, then moved. Rows of the matrix to clip space, as the game stores them.
    std::array<float, 16> clip(float angle, Vec3 at) const {
        const float c = std::cos(angle), s = std::sin(angle);
        const float world[16]{c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, at[0], at[1], at[2], 1};
        std::array<float, 16> out{};
        for (int r = 0; r < 4; ++r) for (int k = 0; k < 4; ++k)
            for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) out[size_t(k * 4 + r)] += world[r * 4 + i] * camera.view[size_t(i * 4 + j)] * camera.projection[size_t(j * 4 + k)];
        return out;
    }
    uint32_t store(const void* p, size_t n) {
        const uint32_t at = uint32_t(frame.data.size());
        frame.data.resize((at + n + 255) / 256 * 256);
        std::memcpy(frame.data.data() + at, p, n);
        return at;
    }
    d3d9::Draw& draw(const char* text, uint32_t caller, const std::vector<std::array<float, 4>>& constants) {
        auto& s = shaders.emplace_back(std::make_unique<d3d9::ShaderResource>());
        s->vertex = true;
        s->code = code(text);
        s->hash = std::hash<std::string_view>{}(text);
        auto& p = pipelines.emplace_back(std::make_unique<d3d9::PipelineState>());
        p->vs = s.get();
        p->desc.depth_test = p->desc.depth_write = true;
        d3d9::Draw& d = frame.draws.emplace_back();
        d.vs = s.get();
        d.pipeline = p.get();
        d.caller = caller;
        d.count = 3;
        d.viewport = {0.5f, 0.5f, 1280, 720, 0, 1};
        d.vs_float = store(constants.data(), constants.size() * 16);
        d.vs_float_bytes = uint32_t(constants.size() * 16);
        return d;
    }
    static void put(std::vector<std::array<float, 4>>& c, size_t at, const std::array<float, 16>& rows) { std::memcpy(&c[at], rows.data(), 64); }
    const SceneFacts& read(SceneReader& r) { return r.read(frame, frame.targets[0], {frame.data.data(), frame.data.size()}, camera); }
};
void expect_near(const Vec3& got, const Vec3& want, float by = 0.02f) { for (int n = 0; n < 3; ++n) EXPECT_NEAR(got[size_t(n)], want[size_t(n)], by) << n; }

TEST(SceneReader, LightsComeBackToTheWorldOnceEach) {
    Built b;
    const Vec3 lamp{-60, -22, 14};
    for (const auto& [angle, at] : {std::pair{0.4f, Vec3{-62, -19, 12}}, {2.0f, Vec3{-58, -19, 16}}}) {
        std::vector<std::array<float, 4>> c(40);
        Built::put(c, 10, b.clip(angle, at));
        // World to object space, as the game does it on the processor.
        const float s = std::sin(angle), k = std::cos(angle), x = lamp[0] - at[0], z = lamp[2] - at[2];
        c[29] = {1, 0.5f, 0.25f, 1};
        c[30] = {x * k - z * s, lamp[1] - at[1], x * s + z * k, 0};
        c[31] = {0.01f, 2.5f, 1.25f, 2};
        c[32] = {-s * 0.6f, 0.8f, k * 0.6f, 0};     // (0, 0.8, 0.6) in the world
        c[33] = {0.9f, 0.9f, 0.8f, 1};
        b.draw(kLamp, caller::kWorld, c);
    }
    SceneReader r;
    const SceneFacts& f = b.read(r);
    ASSERT_EQ(f.lights.size(), 2u);
    expect_near(f.lights[0].position, lamp);
    EXPECT_EQ(f.lights[0].core, 2);
    // 1 / (0.01 + 2.5 d + 1.25 d^2) = 0.02 at d = 5.4, after the core of 2
    EXPECT_NEAR(f.lights[0].range, 7.4f, 0.05f);
    EXPECT_EQ(f.lights[1].kind, Light::Kind::Directional);
    expect_near(f.lights[1].direction, {0, 0.8f, 0.6f});
}

TEST(SceneReader, ShadowsFindTheirCharacterAndItsSize) {
    Built b;
    const Vec3 at{-60, -19, 14};
    const auto clip = b.clip(1.1f, at);
    std::vector<std::array<float, 4>> skin(64), volume(64);
    Built::put(skin, 5, clip);
    Built::put(volume, 3, clip);
    volume[0] = {0, -5, 0, 0};                     // the light, 5 above
    volume[1] = {0.01f, 30, 0, -0.01f};
    volume[20] = {1, 0, 0, 0}; volume[21] = {0, 1, 0, 0}; volume[22] = {0, 0, 1, 0.5f}; // a bone half a metre away
    b.draw(kSkin, caller::kCharacter, skin);
    b.draw(kSkin, caller::kCharacter2, skin);
    std::vector<std::array<float, 4>> other = skin;
    Built::put(other, 5, b.clip(1.1f, {-55, -19, 14}));
    b.draw(kSkin, caller::kCharacter, other);      // somebody without a shadow
    struct V { float p[3]; int16_t bone[4]; };
    const V vertices[3]{{{-1, -1, -0.5f}, {20, 0, 0, 0}}, {{1, 1, -0.5f}, {20, 0, 0, 0}}, {{0, 0, -0.5f}, {20, 0, 0, 0}}};
    const uint32_t data = b.store(vertices, sizeof vertices);
    for (int n = 0; n < 2; ++n) {                  // back and front sides, one shadow
        d3d9::Draw& d = b.draw(kVolume, caller::kShadowVolume, volume);
        auto& p = d.pipeline->desc;
        p.attributes[0] = {0, 0, gpu::VertexFormat::Float3, 0};
        p.attributes[1] = {13, 0, gpu::VertexFormat::Short4, 12};
        p.attribute_count = 2;
        p.strides[0] = sizeof(V);
        p.depth_write = false;
        d.streams[0].offset = data;
        d.stream_count = 1;
    }
    SceneReader r;
    const SceneFacts& f = b.read(r);
    ASSERT_EQ(f.shadows.size(), 1u);
    EXPECT_TRUE(f.shadows_complete);
    EXPECT_EQ(f.shadows[0].casters, (std::vector<uint32_t>{0, 1}));
    expect_near(f.shadows[0].light, {-60, -24, 14});
    expect_near(f.shadows[0].center, at);
    // Corners (-1, -1) to (1, 1), turned by 1.1: sideways 2 cos and 2 sin, upright 2; half the diagonal and a tenth more, in steps of an eighth.
    EXPECT_FLOAT_EQ(f.shadows[0].radius, std::ceil(std::sqrt(2.f) * 1.1f * 8) / 8);

    b.frame.draws[1].caller = b.frame.draws[0].caller = caller::kWorld; // the character is not drawn
    const SceneFacts& alone = b.read(r);
    ASSERT_EQ(alone.shadows.size(), 1u);
    EXPECT_TRUE(alone.shadows_complete);
    EXPECT_TRUE(alone.shadows[0].casters.empty());
    EXPECT_EQ(alone.shadows[0].volume, 3u) << "its own shape casts the shadow";
}

TEST(LampMemory, OneDarkPictureIsNotAFlicker) {
    // As recorded in the first mission: a lamp in use again is reported at 0.08 for one picture.
    const auto lamp = [](float bright, float x = 0) { return Light{.kind = Light::Kind::Point, .position = {x, 0, 0}, .color = {bright, bright / 2, 0}, .range = 6}; };
    constexpr double step = 1 / 30.;
    LampMemory m;
    for (int n = 0; n < 10; ++n) m.follow(std::array{lamp(0.93f)}, step, false);
    ASSERT_EQ(m.lights().size(), 1u);
    EXPECT_FLOAT_EQ(m.lights()[0].color[0], 0.93f);
    m.follow(std::array{lamp(0.08f)}, step, false);
    EXPECT_GT(m.lights()[0].color[0], 0.89f);
    m.follow(std::array{lamp(1.f)}, step, false);
    EXPECT_GT(m.lights()[0].color[0], 0.93f);
    // A lamp that really goes dark does so within a second, one that is no longer named as well.
    for (int n = 0; n < 31; ++n) m.follow(std::array{lamp(0.08f)}, step, false);
    EXPECT_NEAR(m.lights()[0].color[0], 0.08f, 0.001f);
    for (int n = 0; n < 31; ++n) m.follow({}, step, false);
    EXPECT_TRUE(m.lights().empty());
    // New lamps come up slowly; after a cut everything is there at once.
    m.follow(std::array{lamp(1.f), lamp(1.f, 5)}, step, false);
    EXPECT_LT(m.lights()[0].color[0], 0.2f);
    m.follow(std::array{lamp(0.5f), lamp(1.f, 5)}, step, true);
    ASSERT_EQ(m.lights().size(), 2u);
    EXPECT_FLOAT_EQ(m.lights()[0].color[0], 0.5f);
    EXPECT_FLOAT_EQ(m.lights()[1].color[0], 1.f);
}

TEST(ReadMesh, BendsVerticesAndUnrollsStrips) {
    Built b;
    std::vector<std::array<float, 4>> c(64);
    c[20] = {1, 0, 0, 10}; c[21] = {0, 1, 0, 0}; c[22] = {0, 0, 1, 0};  // moved by 10 along x
    c[30] = {1, 0, 0, 20}; c[31] = {0, 1, 0, 0}; c[32] = {0, 0, 1, 0};
    d3d9::Draw& d = b.draw(kSkin, caller::kCharacter, c);
    struct V { float p[3]; uint8_t weight[4]; uint8_t color[4]; int16_t bone[4]; }; // weights and colours: blue, green, red, alpha
    const V v[5]{{{9, 9, 9}, {}, {}, {}}, {{0, 0, 0}, {0, 0, 255, 0}, {0, 0, 255, 255}, {20, 0, 0, 0}}, {{1, 0, 0}, {0, 0, 255, 0}, {0, 0, 255, 255}, {20, 0, 0, 0}},
                 {{0, 1, 0}, {0, 51, 204, 0}, {0, 0, 0, 255}, {20, 30, 0, 0}}, {{1, 1, 0}, {0, 255, 0, 0}, {0, 0, 0, 255}, {20, 30, 0, 0}}};
    const uint16_t strip[]{1, 2, 3, 3, 4, 2}; // with a doubled vertex, as between two strips
    d.indexed = true;
    d.streams[0].offset = b.store(v, sizeof v);
    d.stream_count = 1;
    d.indices.offset = b.store(strip, sizeof strip);
    d.count = 6;
    d.min_vertex = 1;
    d.vertex_count = 4;
    auto& p = d.pipeline->desc;
    p.topology = gpu::Topology::TriangleStrip;
    p.attributes[0] = {0, 0, gpu::VertexFormat::Float3, 0};
    p.attributes[1] = {1, 0, gpu::VertexFormat::Color, 12};
    p.attributes[2] = {3, 0, gpu::VertexFormat::Color, 16};
    p.attributes[3] = {13, 0, gpu::VertexFormat::Short4, 20};
    p.attribute_count = 4;
    p.strides[0] = sizeof(V);
    RayMesh m;
    ASSERT_TRUE(read_mesh(b.frame, d, {b.frame.data.data(), b.frame.data.size()}, 4, nullptr, m));
    EXPECT_EQ(m.indices, (std::vector<uint32_t>{0, 1, 2, 2, 3, 1}));
    const std::vector<float> want{10, 0, 0, 11, 0, 0, 12, 1, 0, 21, 1, 0};
    ASSERT_EQ(m.positions.size(), want.size());
    for (size_t n = 0; n < want.size(); ++n) EXPECT_NEAR(m.positions[n], want[n], 1e-4f) << n;
    EXPECT_NEAR(m.color[0], 0.5f, 0.01f);
    EXPECT_EQ(m.color[2], 0);
    // Shadow volumes: no indices, one bone, whatever the weights say.
    d3d9::Draw volume = d;
    volume.indexed = false;
    volume.first = 1;
    volume.count = 4;
    volume.vertex_count = 0;
    RayMesh n;
    ASSERT_TRUE(read_mesh(b.frame, volume, {b.frame.data.data(), b.frame.data.size()}, 1, nullptr, n));
    EXPECT_EQ(n.indices, (std::vector<uint32_t>{0, 1, 2, 1, 2, 3}));
    EXPECT_EQ(n.positions, (std::vector<float>{10, 0, 0, 11, 0, 0, 10, 1, 0, 11, 1, 0}));
    d.vertex_count = 2; // indices outside of the vertices
    EXPECT_FALSE(read_mesh(b.frame, d, {b.frame.data.data(), b.frame.data.size()}, 4, nullptr, m));
}

TEST(SceneReader, TakesTheViewportOfTheWorldNotOfTheSky) {
    Built b;
    std::vector<std::array<float, 4>> c(40);
    Built::put(c, 10, b.clip(0, {0, 0, 0}));
    b.draw(kMirror, caller::kWorld, c).viewport.min_depth = 0.997f;
    b.draw(kMirror, caller::kWorld, c);
    b.draw(kMirror, caller::kWorld, c);
    SceneReader r;
    EXPECT_EQ(b.read(r).viewport.min_depth, 0);
}

TEST(SceneReader, RecognisesIceAndFog) {
    Built b;
    std::vector<std::array<float, 4>> c(40);
    Built::put(c, 10, b.clip(0, {-60, -19, 14}));
    d3d9::TextureResource plain, shine, frozen;
    plain.content_hash = 1;
    shine.content_hash = 2;
    frozen.content_hash = 0xbdb3cb91f31104e6;
    shader::DrawParams params;
    params.fog_enable = params.fog_mode = 3;
    params.fog_start = 10; params.fog_end = 40;
    params.fog_color[0] = 0.5f;
    for (d3d9::TextureResource* around : {&shine, &frozen}) {
        d3d9::Draw& d = b.draw(kMirror, caller::kWorld, c);
        d.texture_count = 2;
        d.textures[0].texture = &plain;
        d.textures[1].texture = around;
        d.params = b.store(&params, sizeof params);
    }
    SceneReader r;
    const SceneFacts& f = b.read(r);
    EXPECT_EQ(f.mirrors.size(), 2u);
    ASSERT_EQ(f.ice.size(), 1u);
    EXPECT_EQ(f.ice[0], &b.frame.draws[1]);
    EXPECT_TRUE(f.fog.enabled);
    EXPECT_EQ(f.fog.start, 10);
    EXPECT_EQ(f.fog.color[0], 0.5f);
}
} // namespace
} // namespace xmn::render
