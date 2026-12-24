// CPU cost of a frame of many small draws, each with new vertex constants, a texture and now and then another pipeline.
// Usage: gl_bench [--vulkan] [draws] [frames]. Runs without a window; on hardware through scripts/gpu.sh.
#include "gpu/gpu.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

using namespace xmn::gpu;

namespace {
double cpu_milliseconds() { // of this thread, so waiting for the GPU does not count
    timespec t{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return double(t.tv_sec) * 1e3 + double(t.tv_nsec) * 1e-6;
}
double wall_milliseconds() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
} // namespace

int main(int argc, char** argv) {
    Api api = Api::OpenGL;
    int next = 1;
    if (next < argc && !std::strcmp(argv[next], "--vulkan")) { api = Api::Vulkan; ++next; }
    const uint32_t draws = next < argc ? uint32_t(std::atoi(argv[next++])) : 3000;
    const uint32_t frames = next < argc ? uint32_t(std::atoi(argv[next++])) : 300;
    std::string error;
    DeviceDesc wanted;
    wanted.vsync = false;
    const std::unique_ptr<Device> d = create_device(api, wanted, error);
    if (!d) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }

    const Ref<Program> program = d->create_program({.vertex = R"(
        layout(location = 0) in vec4 position;
        layout(XMN_UBO(0), std140) uniform VsFloat { vec4 vc[16]; };
        layout(location = 0) out vec2 uv;
        void main() { gl_Position = position * vc[0] + vc[1]; uv = position.xy; })", .fragment = R"(
        layout(XMN_UBO(2), std140) uniform PsFloat { vec4 pc[4]; };
        layout(XMN_TEX(0)) uniform sampler2D t;
        layout(location = 0) in vec2 uv;
        layout(location = 0) out vec4 color;
        void main() { color = texture(t, uv) * pc[0]; })", .name = "bench"});
    if (!program) { std::fprintf(stderr, "%s\n", d->last_error().c_str()); return 1; }
    const Ref<Texture> color = d->create_texture({.width = 256, .height = 256, .target = true});
    const Ref<Texture> depth = d->create_texture({.format = Format::D24S8, .width = 256, .height = 256, .target = true});
    std::array<Ref<Texture>, 16> textures;
    for (Ref<Texture>& t : textures) { t = d->create_texture({.width = 4, .height = 4}); d->clear_texture(t.get(), {1, 1, 1, 1}); }
    const Ref<Buffer> vertices = d->create_buffer({.size = 48, .vertex = true}), indices = d->create_buffer({.size = 6, .index = true});
    const std::array<float, 12> corners{0, 0, 0, 1, 1, 0, 0, 1, 0, 1, 0, 1};
    const std::array<uint16_t, 3> order{0, 1, 2};
    d->update_buffer(vertices.get(), 0, std::as_bytes(std::span(corners)));
    d->update_buffer(indices.get(), 0, std::as_bytes(std::span(order)));

    PipelineDesc opaque;
    opaque.program = program.get();
    opaque.attributes[0] = {.location = 0, .stream = 0, .format = VertexFormat::Float4, .offset = 0};
    opaque.attribute_count = 1;
    opaque.strides[0] = 16;
    opaque.depth_test = opaque.depth_write = true;
    PipelineDesc blended = opaque;
    blended.depth_write = false;
    blended.blend[0] = {.enable = true, .src = Blend::SrcAlpha, .dst = Blend::InvSrcAlpha, .src_alpha = Blend::One, .dst_alpha = Blend::InvSrcAlpha};

    std::vector<double> cpu, wall;
    std::array<float, 64> constants{};
    const std::array<float, 16> tint{1, 1, 1, 1};
    for (uint32_t frame = 0; frame < frames; ++frame) {
        d->begin_frame(); // may wait for the GPU, which is not what is measured
        const double c = cpu_milliseconds(), w = wall_milliseconds();
        PassDesc pass;
        pass.color[0] = {.texture = color.get(), .load = Load::Clear};
        pass.depth = {.texture = depth.get(), .load = Load::Clear};
        d->begin_pass(pass);
        d->set_index_buffer(indices.get(), 0, false);
        d->set_uniforms(2, d->upload(std::as_bytes(std::span(tint))));
        for (uint32_t n = 0; n < draws; ++n) {
            constants = {0.01f, 0.01f, 1, 1, float(n % 100) / 50 - 1, float(n / 100 % 100) / 50 - 1, 0.5f, 0};
            d->set_pipeline(n / 8 % 4 == 3 ? blended : opaque);
            d->set_vertex_buffer(0, vertices.get(), 0);
            d->set_uniforms(0, d->upload(std::as_bytes(std::span(constants))));
            d->set_texture(0, textures[n / 2 % textures.size()].get(), {});
            d->draw_indexed(0, 3, 0);
        }
        d->end_pass();
        d->end_frame();
        cpu.push_back(cpu_milliseconds() - c);
        wall.push_back(wall_milliseconds() - w);
    }
    const auto report = [&](const char* what, std::vector<double>& v) {
        v.erase(v.begin(), v.begin() + std::ptrdiff_t(std::min<size_t>(v.size() / 10, 30))); // warming up
        std::ranges::sort(v);
        std::printf("%s ms: median %.3f, 95%% %.3f, longest %.3f\n", what, v[v.size() / 2], v[v.size() * 95 / 100], v.back());
    };
    std::printf("%s (%s), %u draws, %u frames\n", d->info().name.c_str(), d->info().driver.c_str(), draws, frames);
    report("wall", wall);
    report("cpu ", cpu);
}
