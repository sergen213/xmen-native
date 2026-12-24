// CPU cost of the draw path and of making pipelines. No window, small targets, a few hundred milliseconds of GPU work:
//   scripts/gpu.sh build/.../vk_bench [vulkan|opengl] [frames]
#include <unistd.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <algorithm>
#include <vector>
#include "gpu/gpu.h"

using namespace xmn::gpu;
using Clock = std::chrono::steady_clock;

namespace {
constexpr uint32_t kDraws = 3000;
double ms(Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); }
template <class T> std::span<const std::byte> bytes(const T& v) { return std::as_bytes(std::span<const T, 1>(&v, 1)); }

const char* const kVertex = R"(
layout(location = 0) in vec3 position;
layout(location = 1) in vec2 uv;
layout(XMN_UBO(0), std140) uniform V { vec4 c[16]; };
layout(location = 0) out vec2 t;
void main() { t = uv; gl_Position = vec4(position * 0.001 + c[0].xyz, 1); })";
std::string fragment(int variant) {
    return "layout(XMN_UBO(2), std140) uniform P { vec4 k[8]; }; layout(XMN_TEX(0)) uniform sampler2D a; layout(XMN_TEX(1)) uniform sampler2D b;\n"
           "layout(location = 0) in vec2 t; layout(location = 0) out vec4 o;\n"
           "void main() { o = texture(a, t) * k[0] + texture(b, t) * " + std::to_string(variant + 1) + ".0; }";
}
void report(const char* name, std::vector<double>& v) {
    std::ranges::sort(v);
    std::printf("  %-58s best %.3f, median %.3f, worst %.3f ms\n", name, v[0], v[v.size() / 2], v.back());
}
} // namespace

int main(int argc, char** argv) {
    const Api api = argc > 1 && std::string(argv[1]) == "opengl" ? Api::OpenGL : Api::Vulkan;
    const int frames = argc > 2 ? std::atoi(argv[2]) : 100;
    const std::filesystem::path cache = std::filesystem::temp_directory_path() / ("xmn-gpu-bench-" + std::to_string(getpid()));
    std::string error;
    for (int run = 0; run < 2; ++run) {            // the second run has the caches of the first
        auto d = create_device(api, {.cache_dir = cache, .vsync = false}, error);
        if (!d) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }
        if (!run) std::printf("%s, %s\n", d->info().name.c_str(), d->info().driver.c_str());

        Ref<Texture> target = d->create_texture({.width = 64, .height = 64, .target = true}), depth = d->create_texture({.format = Format::D24S8, .width = 64, .height = 64, .target = true});
        std::vector<Ref<Texture>> textures;
        for (int i = 0; i < 16; ++i) { textures.push_back(d->create_texture({.width = 4, .height = 4})); d->clear_texture(textures.back().get(), {1, 1, 1, 1}); }
        const float vertices[3][5]{{0, 0, 0.5f, 0, 0}, {1, 0, 0.5f, 1, 0}, {0, 1, 0.5f, 0, 1}};
        const uint16_t indices[3]{0, 1, 2};
        Ref<Buffer> vb = d->create_buffer({.size = sizeof vertices, .vertex = true}), ib = d->create_buffer({.size = 8, .index = true});
        d->update_buffer(vb.get(), 0, bytes(vertices));
        d->update_buffer(ib.get(), 0, bytes(indices));

        // Programs, then the first draw with each: what a new material costs.
        constexpr int kPrograms = 24;
        std::vector<Ref<Program>> programs;
        std::vector<double> compile, first;
        for (int i = 0; i < kPrograms; ++i) {
            const auto a = Clock::now();
            const std::string f = fragment(i);
            programs.push_back(d->create_program({kVertex, f, "bench"}));
            compile.push_back(ms(a, Clock::now()));
            if (!programs.back()) { std::fprintf(stderr, "%s\n", d->last_error().c_str()); return 1; }
        }
        PipelineDesc desc;
        desc.attributes[0] = {0, 0, VertexFormat::Float3, 0};
        desc.attributes[1] = {1, 0, VertexFormat::Float2, 12};
        desc.attribute_count = 2;
        desc.strides[0] = 20;
        desc.depth_test = desc.depth_write = true;
        PassDesc pass;
        pass.color[0] = {.texture = target.get(), .load = Load::Clear};
        pass.depth = {.texture = depth.get(), .load = Load::Clear};
        const float constants[64]{};
        const auto constant_bytes = std::as_bytes(std::span(constants));
        const auto begin = [&] {
            d->begin_frame();
            d->begin_pass(pass);
            d->set_vertex_buffer(0, vb.get(), 0);
            d->set_index_buffer(ib.get(), 0, false);
        };
        begin();
        for (const auto& p : programs) {
            const auto a = Clock::now();
            desc.program = p.get();
            d->set_pipeline(desc);
            d->draw_indexed(0, 3, 0);
            first.push_back(ms(a, Clock::now()));
        }
        d->end_pass();
        d->end_frame();
        std::printf("run %d%s\n", run + 1, run ? " (with the caches of run 1)" : "");
        report("create_program", compile);
        report("first draw with a program", first);
        d->flush();

        // Every draw has new uniforms; what else changes from draw to draw:
        struct { const char* name; bool textures, blend, program; } const modes[]{
            {"3000 draws, new uniforms", false, false, false}, {"  and two textures", true, false, false}, {"  and blending on or off", false, true, false},
            {"  and another program", false, false, true}, {"  and all of these", true, true, true}};
        for (const auto& mode : modes) {
            if (!run) break;
            std::vector<double> record, submit;
            for (int n = 0; n < frames; ++n) {
                begin();
                desc.program = programs[0].get();
                desc.blend[0].enable = false;
                const auto a = Clock::now();
                for (uint32_t i = 0; i < kDraws; ++i) {
                    if (mode.textures) {
                        d->set_texture(0, textures[i % 16].get(), {});
                        d->set_texture(1, textures[(i / 3) % 16].get(), {});
                    }
                    if (mode.blend) desc.blend[0].enable = i & 1;
                    if (mode.program) desc.program = programs[i % kPrograms].get();
                    d->set_pipeline(desc);
                    d->set_uniforms(0, d->upload(constant_bytes));
                    d->set_uniforms(2, d->upload(constant_bytes.first(128)));
                    d->draw_indexed(0, 3, 0);
                }
                const auto b = Clock::now();
                d->end_pass();
                d->end_frame();
                record.push_back(ms(a, b));
                submit.push_back(ms(b, Clock::now()));
            }
            report(mode.name, record);
            report("    end_pass and end_frame", submit);
        }
        if (d->lost()) { std::fprintf(stderr, "device lost\n"); return 1; }
    }
    std::filesystem::remove_all(cache);
    return 0;
}
