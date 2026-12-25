#include "frames.h"
#include "render/interpolate.h"
#include <cstring>
#include <gtest/gtest.h>

using namespace xmn;
using namespace xmn::render;
using namespace xmn::render::test;

namespace {
struct Object { float x, y, z; };
class InterpolateTest : public ::testing::Test {
protected:
    // One draw per object with the same mesh, and a HUD rectangle.
    std::unique_ptr<d3d9::Frame> frame(uint64_t step, const std::vector<Object>& objects, float hud_x = 0) {
        FrameBuilder b(step, step);
        b.targets(back);
        for (const Object& o : objects) b.square(solid, mesh, placed(o.x, o.y, o.z), {1, 0, 0, 1});
        b.rectangle(flat, hud_x, 0, hud_x + 10, 10, ~0u);
        return b.finish(back);
    }
    float x_of(std::span<const std::byte> data, const d3d9::Frame& f, size_t draw) {
        const std::byte* base = data.empty() ? f.data.data() : data.data();
        return reinterpret_cast<const float*>(base + f.draws[draw].vs_float)[40 + 3];
    }
    Scene scene;
    std::unique_ptr<d3d9::TextureResource> back_{scene.target(64, 64)};
    d3d9::TextureResource* back = back_.get();
    std::unique_ptr<d3d9::BufferResource> mesh_{scene.buffer(72)};
    d3d9::BufferResource* mesh = mesh_.get();
    d3d9::PipelineState *solid = scene.solid(), *flat = scene.flat(false);
    const std::vector<float> square = square_vertices();
    Interpolator interpolator;
};

TEST_F(InterpolateTest, MovesHalfWay) {
    const auto a = frame(1, {{0, 0, 10}, {2, 0, 10}, {4, 0, 10}, {-3, 0, 10}}), b = frame(2, {{0, 0, 10}, {2, 0, 10}, {4, 0, 10}, {-2, 0, 10}});
    interpolator.prepare(*a, *b);
    EXPECT_FALSE(interpolator.report().cut);
    EXPECT_EQ(interpolator.report().blended, 4u);
    EXPECT_FLOAT_EQ(x_of(interpolator.blend(0.5f), *b, 3), -2.5f);
    EXPECT_FLOAT_EQ(x_of(interpolator.blend(0.25f), *b, 3), -2.75f);
    EXPECT_FLOAT_EQ(x_of(interpolator.blend(0.5f), *b, 1), 2);
    EXPECT_TRUE(interpolator.blend(1).empty());    // the step itself is the recorded data, bit for bit
}

TEST_F(InterpolateTest, LeavesTwoDimensionalDrawsAlone) {
    const auto a = frame(1, {{0, 0, 10}, {1, 0, 10}, {2, 0, 10}}, 0), b = frame(2, {{0.1f, 0, 10}, {1.1f, 0, 10}, {2.1f, 0, 10}}, 30);
    interpolator.prepare(*a, *b);
    const auto data = interpolator.blend(0.5f);
    ASSERT_FALSE(data.empty());
    const auto* v = reinterpret_cast<const Vertex*>(data.data() + b->draws.back().streams[0].offset);
    EXPECT_EQ(v[0].x, 30);
}

TEST_F(InterpolateTest, TeleportedObjectJumpsWhileTheRestMoves) {
    const auto a = frame(1, {{0, 0, 10}, {1, 0, 10}, {2, 0, 10}, {3, 0, 10}, {-8, 0, 10}}), b = frame(2, {{0, 0, 10}, {1, 0, 10}, {2, 0, 10}, {3.5f, 0, 10}, {8, 0, 10}});
    interpolator.prepare(*a, *b);
    EXPECT_FALSE(interpolator.report().cut);
    EXPECT_EQ(interpolator.report().teleported, 1u);
    const auto data = interpolator.blend(0.5f);
    EXPECT_FLOAT_EQ(x_of(data, *b, 3), 3.25f);
    EXPECT_FLOAT_EQ(x_of(data, *b, 4), 8);
}

TEST_F(InterpolateTest, CameraCutIsNotBlended) {
    const auto a = frame(1, {{0, 0, 10}, {1, 0, 10}, {2, 0, 10}}), b = frame(2, {{9, 0, 10}, {10, 0, 10}, {11, 0, 10}});
    interpolator.prepare(*a, *b);
    EXPECT_TRUE(interpolator.report().cut);
    EXPECT_TRUE(interpolator.blend(0.5f).empty());
}

TEST_F(InterpolateTest, NewScene) {
    const auto a = frame(1, {}), b = frame(2, {{9, 0, 10}});
    interpolator.prepare(*a, *b);
    EXPECT_TRUE(interpolator.report().cut);
}

TEST_F(InterpolateTest, VanishedCopyDoesNotShiftTheOthers) {
    const auto a = frame(1, {{0, 0, 10}, {2, 0, 10}, {4, 0, 10}, {6, 0, 10}}), b = frame(2, {{0, 0, 10}, {4.2f, 0, 10}, {6, 0, 10}}); // the second one is gone
    interpolator.prepare(*a, *b);
    const auto data = interpolator.blend(0.5f);
    EXPECT_NEAR(x_of(data, *b, 0), 0, 1e-5);
    EXPECT_NEAR(x_of(data, *b, 1), 4.1f, 1e-5);
    EXPECT_NEAR(x_of(data, *b, 2), 6, 1e-5);
}

TEST_F(InterpolateTest, SmokeKeepsItsOwnColour) {
    // As recorded: clouds at one place, drawn in another order and with other numbers of particles in the next step.
    d3d9::PipelineState* smoke = scene.copy(*solid);
    smoke->desc.blend[0].enable = true;
    smoke->desc.depth_write = false;
    using Colour = std::array<float, 4>;
    struct Cloud { Colour colour; int particles; float x = 1; };
    const auto clouds = [&](uint64_t step, const std::vector<Cloud>& all) {
        FrameBuilder b(step, step);
        b.targets(back);
        for (float x : {0.f, 2.f, 4.f, 6.f}) b.square(solid, mesh, placed(x, 0, 10), {1, 0, 0, 1});
        for (const Cloud& c : all) {
            d3d9::Draw& d = b.square(smoke, mesh, placed(c.x, 0, 10), c.colour);
            std::vector<float> v;
            for (int n = 0; n < c.particles; ++n) v.insert(v.end(), square.begin(), square.end());
            d.streams[0] = {nullptr, b.data(v)};
            // Constants as particle shaders have them: colours and times over the whole life of a particle.
            std::vector<std::array<float, 4>> constants(48, c.colour);
            const auto matrix = placed(c.x, 0, 10);
            std::memcpy(&constants[10], matrix.data(), sizeof matrix);
            d.vs_float = b.data(constants);
            d.vs_float_bytes = uint32_t(constants.size() * 16);
            d.first = 0;
            d.count = uint32_t(c.particles) * 6;
        }
        return b.finish(back);
    };
    const Colour white{1, 1, 1, 0.8f}, grey{0.5f, 0.4f, 0.3f, 0.5f}, gone{0.1f, 0.2f, 0.05f, 0}, fresh{0.7f, 0.1f, 0.9f, 0.3f};
    const auto a = clouds(1, {{gone, 5}, {white, 4}, {grey, 6}});
    const auto b = clouds(2, {{white, 5, 1.2f}, {grey, 4}, {gone, 6}, {fresh, 4}}); // white has as many now as the invisible one had
    interpolator.prepare(*a, *b);
    EXPECT_FALSE(interpolator.report().cut);
    const auto data = interpolator.blend(0.25f);
    ASSERT_FALSE(data.empty());
    const Colour* want[]{&white, &grey, &gone, &fresh};
    for (size_t n = 0; n < 4; ++n) {
        const float* c = reinterpret_cast<const float*>(data.data() + b->draws[4 + n].vs_float);
        for (size_t k = 0; k < 4; ++k) EXPECT_FLOAT_EQ(c[k], (*want[n])[k]) << n;
    }
    EXPECT_NEAR(x_of(data, *b, 4), 1.05f, 1e-5f) << "and still moves smoothly";
}

TEST(StepClock, FollowsJitteringStepsEvenly) {
    StepClock clock;
    const double period = StepClock::kPeriod;
    float worst = 0;
    for (int step = 1; step <= 60; ++step) {
        const double exact = 1e12 + step * period, jitter = (step * 7 % 5) * 1.5e6;
        clock.arrived(uint64_t(step), int64_t(exact + jitter));
        if (step < 20) continue;
        const float half = clock.position(int64_t(exact + 3e6 + period / 2));
        worst = std::max(worst, std::abs(half - 0.5f));
    }
    EXPECT_LT(worst, 0.06f);                       // the raw jitter of 6 ms would be 0.18
    EXPECT_EQ(clock.position(int64_t(1e12 + 62 * period)), 1);
}
} // namespace
