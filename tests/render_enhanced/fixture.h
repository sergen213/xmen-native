#pragma once
#include "harness.h"
#include "render/enhanced/pipeline.h"
#include "scene.h"
#include <cmath>
#include <memory>

namespace xmn::render::enhanced::test {
using gpu::Format, gpu::Ref, gpu::Texture;
using gpu::test::Color, gpu::test::Image;

inline float luma(const Color& c) { return c[0] * 0.2126f + c[1] * 0.7152f + c[2] * 0.0722f; }
inline float to_light(float display) { return std::pow(display, 2.2f); }

class EnhancedTest : public gpu::test::GpuTest {
protected:
    static constexpr uint32_t kWidth = 320, kHeight = 200;
    Scene scene;
    Ref<Texture> color, depth;
    std::unique_ptr<Toolbox> tools;
    Surfaces surfaces;
    FrameBlock block;

    void SetUp() override {
        GpuTest::SetUp();
        if (IsSkipped() || HasFatalFailure()) return;
        tools = std::make_unique<Toolbox>(dev());
    }
    void TearDown() override {
        surfaces = {};
        tools.reset();
        color = depth = {};
        GpuTest::TearDown();
    }
    void targets(uint32_t samples = 1, uint32_t width = kWidth, uint32_t height = kHeight) {
        color = make_target(width, height, Format::BGRA8, samples);
        depth = make_target(width, height, Format::D24S8, samples);
    }
    // Draws the scene and does what Pipeline does before the passes.
    void show(uint32_t curve = 0, uint32_t samples = 1) {
        targets(samples);
        scene.draw(dev(), color.get(), depth.get());
        const SceneInput in = scene.input(color.get(), depth.get());
        const View view = make_view(in);
        ASSERT_TRUE(view.valid);
        block = make_frame(in, view, {}, {});
        block.counts[2] = curve;
        const auto lights = sort_lights(in, view);
        block.counts[1] = uint32_t(lights.size());
        tools->frame(block);
        bind_lights(*tools, lights);
        surfaces.find_distance(*tools, depth.get());
        surfaces.find_normals(*tools);
    }
    void next_frame() { dev().end_frame(); dev().begin_frame(); }
    Color at(const Image& i, std::array<float, 2> pixel, int divide = 1) {
        const long x = std::lround(pixel[0]), y = std::lround(pixel[1]);
        if (x < 0 || y < 0 || x / divide >= long(i.width) || y / divide >= long(i.height)) {
            ADD_FAILURE() << "pixel " << x << ", " << y << " is outside of the picture";
            return {};
        }
        return i.color(uint32_t(x / divide), uint32_t(y / divide));
    }
};
} // namespace xmn::render::enhanced::test
