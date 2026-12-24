// CPU cost of one frame with many draws, without driver (fake device): what the renderer itself needs.
//   xmn_render_bench [draws] [frames]
#include "fake_device.h"
#include "frames.h"
#include "render/clock.h"
#include "render/executor.h"
#include "render/interpolate.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>

using namespace xmn;
using namespace xmn::render;
using namespace xmn::render::test;

int main(int argc, char** argv) {
    const int draws = argc > 1 ? std::atoi(argv[1]) : 3000, frames = argc > 2 ? std::atoi(argv[2]) : 200;
    FakeDevice device;
    PipelineCache cache("", 1);
    Executor executor(cache);
    cache.set_device(&device);
    executor.set_device(&device);
    Scene scene;
    auto *back = scene.target(1920, 1080), *depth = scene.target(1920, 1080, gpu::Format::D24S8);
    std::vector<d3d9::PipelineState*> pipelines;
    for (int n = 0; n < 60; ++n) pipelines.push_back(scene.solid());
    std::vector<d3d9::BufferResource*> meshes;
    std::vector<d3d9::TextureResource*> textures;
    FrameBuilder first(0, 0);
    first.create(back).create(depth);
    for (int n = 0; n < 200; ++n) {
        first.create(meshes.emplace_back(scene.buffer(4096)));
        first.create(textures.emplace_back(scene.texture(4, 4)));
    }
    device.begin_frame();
    executor.execute(*first.finish(nullptr), {});
    device.end_frame();
    const auto build = [&](uint64_t step) {
        FrameBuilder b(step, step);
        b.targets(back, depth).clear(0);
        for (int n = 0; n < draws; ++n) {
            auto& d = b.square(pipelines[size_t(n / 8) % 60], meshes[size_t(n * 7) % 200], placed(float(n % 50) + float(step) * 0.1f, float(n / 50), 40), {1, 1, 1, 1});
            d.textures[0].texture = textures[size_t(n * 3) % 200];
            d.texture_count = 1;
            d.caller = uint32_t(n % 40);
        }
        return b.finish(back);
    };
    const auto a = build(1), b = build(2);
    const auto measure = [&](const char* name, auto run) {
        std::vector<double> ms;
        for (int n = 0; n < frames; ++n) {
            device.begin_frame();
            const int64_t begun = now_ns();
            run();
            ms.push_back(double(now_ns() - begun) / 1e6);
            device.end_frame();
        }
        std::ranges::sort(ms);
        const double median = ms[ms.size() / 2];
        std::printf("%-28s median %.3f ms, 99 %% %.3f ms, %.0f ns per draw\n", name, median, ms[ms.size() * 99 / 100], median * 1e6 / draws);
    };
    std::printf("%d draws, %.1f MB of constants, Draw is %zu bytes\n", draws, double(b->data.size()) / 1048576, sizeof(d3d9::Draw));
    measure("announce (guest thread)", [&] { cache.announce(*b); });
    measure("execute", [&] { executor.execute(*b, {}); });
    Interpolator i;
    measure("interpolation: match", [&] { i.prepare(*a, *b); });
    std::printf("  matched %u, blended %u, cut %d\n", i.report().matched, i.report().blended, i.report().cut);
    measure("interpolation: blend", [&] { i.blend(0.5f); });
    executor.set_device(nullptr);
    cache.set_device(nullptr);
    return device.violations != 0;
}
