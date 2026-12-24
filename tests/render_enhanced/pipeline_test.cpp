// The passes together: order, options, sizes, history.
#include "fixture.h"
#include <set>

namespace xmn::render::enhanced::test {
namespace {
class PipelineTest : public EnhancedTest {
protected:
    void SetUp() override {
        EnhancedTest::SetUp();
        scene.floor(0, 20, {0.35f, 0.35f, 0.4f, 1});
        scene.quad({-20, 0, 9}, {20, 0, 9}, {20, 10, 9}, {-20, 10, 9}, {0.5f, 0.5f, 0.5f, 1});
        scene.box({-0.5f, 0, 4}, {0.5f, 1, 5}, {0.7f, 0.3f, 0.2f, 1});
        scene.box({1.2f, 0, 4}, {1.5f, 0.3f, 4.3f}, {1, 1, 0.9f, 1});
        scene.lights = {{.kind = Light::Kind::Directional, .direction = {1, -1, 0.3f}, .color = {0.8f, 0.8f, 0.8f}},
                        {.kind = Light::Kind::Point, .position = {-1.5f, 2, 5}, .color = {3, 2, 1}, .range = 6}};
        scene.box({-1.7f, 1.9f, 4.9f}, {-1.3f, 2.1f, 5.1f}, {1, 1, 1, 1}); // the lamp
        look(0);
    }
    void look(float x) { scene.look({x, 2, -1}, {x * 0.5f, 0.7f, 5}, kWidth, kHeight); }
    void TearDown() override { material = {}; EnhancedTest::TearDown(); }
    Ref<Texture> material;                         // everything mirrors a little
    void picture(Pipeline& p, bool cut = false) {
        if (!material || material->desc().width != color->desc().width) {
            material = make_target(color->desc().width, color->desc().height);
            begin(material.get(), gpu::Load::Clear, {0.3f, 0.3f, 0, 1});
            dev().end_pass();
        }
        p.begin_picture();
        scene.draw(dev(), color.get(), depth.get(), p.jitter());
        SceneInput in = scene.input(color.get(), depth.get());
        in.jittered = true;
        in.cut = cut;
        in.material = material.get();
        p.opaque_done(in);
        p.scene_done(in);
        EXPECT_EQ(dev().last_error(), "");
    }
    Image original() { scene.draw(dev(), color.get(), depth.get()); return read(color.get()); }
    static float difference(const Image& a, const Image& b) {
        double sum = 0;
        for (uint32_t y = 0; y < a.height; ++y) for (uint32_t x = 0; x < a.width; ++x) for (int c = 0; c < 3; ++c) sum += std::abs(a.color(x, y)[c] - b.color(x, y)[c]);
        return float(sum / (a.width * a.height * 3));
    }
};

TEST_P(PipelineTest, ClassicDoesNotTouchTheDevice) {
    targets();
    const Image before = original();
    Pipeline p(dev());
    for (const Preset preset : {Preset::Classic, Preset::ClassicPlus}) {
        p.configure(graphics_of(preset));
        EXPECT_FALSE(p.active());
        p.begin_picture();
        EXPECT_EQ(p.jitter(), (std::array<float, 2>{}));
        const gpu::Statistics s = dev().statistics();
        const SceneInput in = scene.input(color.get(), depth.get());
        p.opaque_done(in);
        p.scene_done(in);
        const gpu::Statistics now = dev().statistics();
        EXPECT_EQ(now.passes, s.passes);
        EXPECT_EQ(now.draws, s.draws);
        EXPECT_EQ(now.uploaded_bytes, s.uploaded_bytes);
        EXPECT_EQ(p.scene_distance(), nullptr);
        EXPECT_EQ(read(color.get()).bytes, before.bytes);
    }
}

TEST_P(PipelineTest, EachOptionWorksAlone) {
    struct Case { const char* name; Graphics g; bool changes = true; };
    const std::vector<Case> cases{
        {"ssao", {.ambient_occlusion = AmbientOcclusion::Ssao}}, {"gtao", {.ambient_occlusion = AmbientOcclusion::Gtao}},
        {"contact shadows", {.contact_shadows = true}}, {"reflections", {.reflections = Reflections::ScreenSpace}},
        {"bounced light", {.global_illumination = GlobalIllumination::ScreenSpace}}, {"light in air low", {.volumetrics = Volumetrics::Low}},
        {"light in air high", {.volumetrics = Volumetrics::High}}, {"bloom", {.bloom = 25}}, {"exposure", {.tone_map = ToneMap::Aces, .exposure = 0.5}},
        {"auto exposure", {.tone_map = ToneMap::Agx, .auto_exposure = true}}, {"fxaa", {.post_aa = PostAa::Fxaa}}, {"smaa", {.post_aa = PostAa::Smaa}},
        {"taa", {.post_aa = PostAa::Taa}}, {"sharpening", {.sharpening = 50}},
        {"tone curve", {.tone_map = ToneMap::Aces}, false}, {"exposure without a curve", {.exposure = 2, .auto_exposure = true}, false},
        {"soft particles", {.soft_particles = true}, false}, {"ice without ice", {.improved_ice = true}, false},
        {"shadows without characters", {.shadows = Shadows::High}, false}};
    for (const uint32_t samples : {1u, 4u}) {
        if (samples > dev().info().max_samples) continue;
        targets(samples);
        const Image before = original();
        for (const Case& c : cases) {
            SCOPED_TRACE(std::string(c.name) + (samples > 1 ? ", multisampled" : ""));
            Pipeline p(dev());
            p.configure(c.g);
            for (int n = 0; n < 2; ++n) picture(p);
            const Image after = read(color.get());
            const float d = difference(before, after);
            if (c.changes) {
                EXPECT_GT(d, 1e-5f);
                EXPECT_LT(d, 0.12f) << "still the same picture";
            } else EXPECT_EQ(after.bytes, before.bytes);
            if (samples == 1) save_picture(dev(), color.get(), (std::string("one-") + c.name).c_str());
            EXPECT_EQ(p.scene_distance() != nullptr, c.g.soft_particles || c.g.improved_ice || c.g.shadows != Shadows::Original || c.g.ambient_occlusion != AmbientOcclusion::Off || c.g.contact_shadows ||
                      c.g.reflections != Reflections::Off || c.g.global_illumination != GlobalIllumination::Off || c.g.volumetrics != Volumetrics::Off || c.g.post_aa == PostAa::Taa);
        }
    }
}

TEST_P(PipelineTest, PresetsRunWithMovingCameraAndNewSizes) {
    Pipeline p(dev());
    for (const Preset preset : {Preset::Low, Preset::Medium, Preset::High, Preset::Ultra, Preset::Cinematic}) {
        SCOPED_TRACE(name_of(preset));
        p.configure(graphics_of(preset));
        EXPECT_EQ(p.notes().empty(), preset != Preset::Cinematic || dev().ray_tracing() != nullptr);
        targets(graphics_of(preset).msaa > 1 ? std::min(4u, dev().info().max_samples) : 1); // software drivers know 1 and 4 only
        for (int n = 0; n < 3; ++n) { look(float(n) * 0.05f); picture(p); next_frame(); }
        save_picture(dev(), color.get(), std::string(name_of(preset)).c_str());
        look(0.1f);
        const Image after = read(color.get());
        const float d = difference(original(), after);
        EXPECT_GT(d, preset == Preset::Low ? 0.0002f : 0.0005f); // Low only smooths edges
        EXPECT_LT(d, 0.12f);
        for (const float v : {after.color(160, 100)[0], after.color(10, 190)[0]}) EXPECT_TRUE(std::isfinite(v));
    }
    // An odd size, and one with nothing to work on.
    scene.look({0, 2, -1}, {0, 0.7f, 5}, 243, 137);
    targets(1, 243, 137);
    picture(p);
    targets(1, 32, 32);
    scene.look({0, 2, -1}, {0, 0.7f, 5}, 32, 32);
    const Image tiny = original();
    p.configure(graphics_of(Preset::Medium));
    picture(p);
    EXPECT_EQ(read(color.get()).bytes, tiny.bytes);
}

TEST_P(PipelineTest, ACutStartsAnew) {
    targets();
    Pipeline p(dev());
    p.configure({.post_aa = PostAa::Taa});
    for (int n = 0; n < 4; ++n) { picture(p); next_frame(); }
    // From the other side: whatever the filter kept would show through as a ghost.
    scene.look({6, 3, 8}, {0, 0.5f, 4}, kWidth, kHeight);
    p.begin_picture();
    scene.draw(dev(), color.get(), depth.get(), p.jitter());
    const Image fresh = read(color.get());
    SceneInput in = scene.input(color.get(), depth.get());
    in.jittered = true;
    p.opaque_done(in);
    p.scene_done(in);
    EXPECT_LT(difference(fresh, read(color.get())), 0.0005f);
}

TEST_P(PipelineTest, WorksWithoutACamera) {
    targets();
    Pipeline p(dev());
    Graphics g = graphics_of(Preset::Ultra);
    p.configure(g);
    const Image before = original();
    p.begin_picture();
    SceneInput in = scene.input(color.get(), depth.get());
    in.camera = {};
    p.opaque_done(in);
    EXPECT_EQ(p.scene_distance(), nullptr);
    EXPECT_EQ(read(color.get()).bytes, before.bytes);
    p.scene_done(in);
    EXPECT_LT(difference(before, read(color.get())), 0.15f);
}

TEST_P(PipelineTest, ReportsTheTimeOfEachPass) {
    targets();
    Pipeline p(dev());
    p.configure({.ambient_occlusion = AmbientOcclusion::Gtao, .bloom = 20});
    for (int n = 0; n < 6; ++n) { picture(p); next_frame(); }
    std::set<std::string> names;
    for (const gpu::Timing& t : p.timings()) { names.insert(t.name); EXPECT_GE(t.milliseconds, 0); }
    for (const char* name : {"depth", "normals", "ambient occlusion", "lighting", "bloom", "grading", "store"}) EXPECT_TRUE(names.contains(name)) << name;
    EXPECT_FALSE(names.contains("reflections"));
}
XMN_GPU_TESTS(PipelineTest);
} // namespace
} // namespace xmn::render::enhanced::test
