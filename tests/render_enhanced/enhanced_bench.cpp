// GPU time of the presets: enhanced_bench vulkan|opengl [width height]. A few hundred pictures of a small scene.
#include "render/enhanced/pipeline.h"
#include "scene.h"
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string_view>

using namespace xmn;
using namespace xmn::render::enhanced;
int main(int argc, char** argv) {
    const gpu::Api api = argc > 1 && std::string_view(argv[1]) == "opengl" ? gpu::Api::OpenGL : gpu::Api::Vulkan;
    const uint32_t width = argc > 3 ? uint32_t(std::atoi(argv[2])) : 2560, height = argc > 3 ? uint32_t(std::atoi(argv[3])) : 1440;
    std::string error;
    gpu::DeviceDesc desc;
    desc.vsync = false;
    const auto device = gpu::create_device(api, desc, error);
    if (!device) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }
    std::printf("%s, %s, %ux%u\n", device->info().name.c_str(), device->info().api_version.c_str(), width, height);
    test::Scene scene;
    scene.floor(0, 40, {0.35f, 0.35f, 0.4f, 1});
    scene.quad({-20, 0, 12}, {20, 0, 12}, {20, 10, 12}, {-20, 10, 12}, {0.5f, 0.5f, 0.5f, 1});
    for (int n = 0; n < 60; ++n) {
        const float x = float(n % 10) * 1.4f - 6.5f, z = float(n / 10) * 1.6f + 2, h = 0.4f + float(n * 7 % 5) * 0.3f;
        scene.box({x, 0, z}, {x + 0.6f, h, z + 0.6f}, {0.3f + float(n % 3) * 0.3f, 0.4f, 0.2f + float(n % 4) * 0.25f, 1});
    }
    scene.lights = {{.kind = Light::Kind::Directional, .direction = {1, -1, 0.3f}, .color = {0.8f, 0.8f, 0.8f}}};
    for (int n = 0; n < 8; ++n) scene.lights.push_back({.kind = Light::Kind::Point, .position = {float(n) * 2 - 8, 2, 4 + float(n % 3) * 2}, .color = {3, 2, 1}, .range = 6});
    for (const Preset preset : {Preset::Low, Preset::Medium, Preset::High, Preset::Ultra}) {
        const Graphics& g = graphics_of(preset);
        const uint32_t samples = uint32_t(g.msaa > 1 ? g.msaa : 1);
        const auto color = device->create_texture({.format = gpu::Format::BGRA8, .width = width, .height = height, .samples = samples, .target = true});
        const auto depth = device->create_texture({.format = gpu::Format::D24S8, .width = width, .height = height, .samples = samples, .target = true});
        Pipeline p(*device);
        p.configure(g);
        std::map<std::string, double> sums;
        int counted = 0;
        for (int n = 0; n < 90; ++n) {
            device->begin_frame();
            scene.look({float(n) * 0.01f, 2, -1}, {0, 0.7f, 5}, float(width), float(height));
            p.begin_picture();
            scene.draw(*device, color.get(), depth.get(), p.jitter());
            SceneInput in = scene.input(color.get(), depth.get());
            in.jittered = true;
            p.opaque_done(in);
            p.scene_done(in);
            device->end_frame();
            if (n < 30) continue;
            ++counted;
            for (const gpu::Timing& t : p.timings()) sums[t.name] += t.milliseconds;
        }
        double all = 0;
        for (const auto& [name, sum] : sums) all += sum / counted;
        std::printf("\n%-8s %6.2f ms\n", std::string(name_of(preset)).c_str(), all);
        for (const auto& [name, sum] : sums) std::printf("    %-24s %6.3f\n", name.c_str(), sum / counted);
        device->flush();
    }
    return 0;
}
