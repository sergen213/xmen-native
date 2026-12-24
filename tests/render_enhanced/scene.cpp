#include "scene.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace xmn::render::enhanced::test {
Vec3 operator+(const Vec3& a, const Vec3& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
Vec3 operator-(const Vec3& a, const Vec3& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
Vec3 operator*(const Vec3& a, float s) { return {a[0] * s, a[1] * s, a[2] * s}; }
float dot(const Vec3& a, const Vec3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
Vec3 cross(const Vec3& a, const Vec3& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
Vec3 unit(const Vec3& a) { return a * (1 / std::sqrt(dot(a, a))); }

void Scene::box(Vec3 l, Vec3 h, std::array<float, 4> c) {
    const Vec3 v[8]{{l[0], l[1], l[2]}, {h[0], l[1], l[2]}, {h[0], h[1], l[2]}, {l[0], h[1], l[2]}, {l[0], l[1], h[2]}, {h[0], l[1], h[2]}, {h[0], h[1], h[2]}, {l[0], h[1], h[2]}};
    for (const auto& f : {std::array{0, 1, 2, 3}, {4, 5, 6, 7}, {0, 1, 5, 4}, {3, 2, 6, 7}, {0, 3, 7, 4}, {1, 2, 6, 5}}) quad(v[f[0]], v[f[1]], v[f[2]], v[f[3]], c);
}

void Scene::look(Vec3 eye, Vec3 at, float w, float h, float fov, bool left, float near, float far) {
    width = w; height = h; eye_ = eye;
    const Vec3 forward = unit(at - eye), z = left ? forward : forward * -1.f;
    const Vec3 right = unit(cross({0, 1, 0}, z)), up = cross(z, right);
    camera.view = {right[0], up[0], z[0], 0, right[1], up[1], z[1], 0, right[2], up[2], z[2], 0, -dot(right, eye), -dot(up, eye), -dot(z, eye), 1};
    const float scale = 1 / std::tan(fov * 3.14159265f / 360), q = left ? far / (far - near) : far / (near - far);
    camera.projection = {scale * h / w, 0, 0, 0, 0, scale, 0, 0, 0, 0, q, left ? 1.f : -1.f, 0, 0, left ? -q * near : q * near, 0};
}
Vec3 Scene::to_view(Vec3 p, bool direction) const {
    const auto& v = camera.view;
    Vec3 out;
    for (int c = 0; c < 3; ++c) out[c] = p[0] * v[c] + p[1] * v[4 + c] + p[2] * v[8 + c] + (direction ? 0 : v[12 + c]);
    out[2] *= camera.projection[11];
    return out;
}
std::array<float, 2> Scene::pixel(Vec3 world) const {
    const Vec3 v = to_view(world);
    const float shift = half_pixel ? 0 : -0.5f;
    return {(v[0] / v[2] * camera.projection[0] * 0.5f + 0.5f) * width + shift, (0.5f - v[1] / v[2] * camera.projection[5] * 0.5f) * height + shift};
}
std::optional<Hit> Scene::cast(float x, float y) const {
    if (!half_pixel) { x += 0.5f; y += 0.5f; }
    const Vec3 v{(x / width * 2 - 1) / camera.projection[0], (1 - y / height * 2) / camera.projection[5], camera.projection[11]};
    const auto& m = camera.view;
    Vec3 ray;                                      // length along the view axis: 1
    for (int c = 0; c < 3; ++c) ray[c] = v[0] * m[c * 4] + v[1] * m[c * 4 + 1] + v[2] * m[c * 4 + 2];
    std::optional<Hit> best;
    for (const Quad& q : quads) {
        const Vec3 a = q.corners[1] - q.corners[0], b = q.corners[3] - q.corners[0], n = cross(a, b);
        const float facing = dot(n, ray);
        if (std::abs(facing) < 1e-9f) continue;
        const float t = dot(n, q.corners[0] - eye_) / facing;
        if (t <= 0.1f || (best && best->distance <= t)) continue;
        const Vec3 at = eye_ + ray * t, off = at - q.corners[0];
        const float s = dot(off, a) / dot(a, a), u = dot(off, b) / dot(b, b);
        if (s < 0 || s > 1 || u < 0 || u > 1) continue;
        best = Hit{t, at, unit(n) * (facing > 0 ? -1.f : 1.f), q.color};
    }
    return best;
}

SceneInput Scene::input(gpu::Texture* color, gpu::Texture* depth) const {
    SceneInput in;
    in.color = color;
    in.depth = depth;
    in.camera = camera;
    const float shift = half_pixel ? 0.5f : 0;
    in.viewport = {shift, shift, width, height, 0, 1};
    in.lights = lights;
    return in;
}

gpu::PipelineDesc Scene::pipeline(gpu::Device& d, bool depth_only) {
    static const char* const vertex = R"(
        layout(XMN_UBO(0), std140) uniform Transform { mat4 view, projection; };
        layout(location = 0) in vec3 position;
        layout(location = 1) in vec4 color;
        layout(location = 0) out vec4 v_color;
        void main() { v_color = color; gl_Position = projection * (view * vec4(position, 1.0)); })";
    if (!program_) program_ = d.create_program({vertex, "layout(location = 0) in vec4 v_color; layout(location = 0) out vec4 oC0; void main() { oC0 = v_color; }", "test scene"});
    if (!depth_program_) depth_program_ = d.create_program({vertex, "", "test scene, depth"});
    gpu::PipelineDesc p;
    p.program = (depth_only ? depth_program_ : program_).get();
    p.attributes[0] = {0, 0, gpu::VertexFormat::Float3, 0};
    p.attributes[1] = {1, 0, gpu::VertexFormat::Float4, 12};
    p.attribute_count = 2;
    p.strides[0] = 28;
    p.depth_test = p.depth_write = true;
    return p;
}
void Scene::draw_quads(gpu::Device& d, const std::vector<Quad>& list, const gpu::PipelineDesc& p) {
    std::vector<float> data;
    for (const Quad& q : list)
        for (const int n : {0, 1, 2, 0, 2, 3}) {
            data.insert(data.end(), q.corners[n].begin(), q.corners[n].end());
            data.insert(data.end(), q.color.begin(), q.color.end());
        }
    if (data.empty()) return;
    const gpu::Slice vertices = d.upload(std::as_bytes(std::span(data))), matrices = d.upload(std::as_bytes(std::span(&camera, 1)));
    d.set_pipeline(p);
    d.set_uniforms(0, matrices);
    d.set_vertex_buffer(0, vertices.buffer, vertices.offset);
    d.draw(0, uint32_t(data.size() / 7));
}
void Scene::draw(gpu::Device& d, gpu::Texture* color, gpu::Texture* depth, std::array<float, 2> jitter) {
    gpu::PassDesc pass;
    pass.color[0] = {.texture = color, .load = gpu::Load::Clear};
    pass.clear_color[0] = sky;
    pass.depth = {.texture = depth, .load = gpu::Load::Clear};
    pass.stencil_load = gpu::Load::Clear;
    d.begin_pass(pass);
    const float shift = half_pixel ? 0.5f : 0;
    d.set_viewport({shift + jitter[0], shift + jitter[1], width, height, 0, 1});
    draw_quads(d, quads, pipeline(d));
    d.end_pass();
}

void save_picture(gpu::Device& d, gpu::Texture* t, const char* name) {
    const char* folder = std::getenv("XMN_FX_PICTURES");
    if (!folder || !t) return;
    const uint32_t w = t->desc().width, h = t->desc().height;
    const gpu::TextureDesc shape{.format = gpu::Format::RGBA8, .width = w, .height = h, .target = true, .name = "saved"};
    const gpu::Ref<gpu::Texture> copy = d.create_texture(shape);
    const gpu::Region all{.width = w, .height = h};
    gpu::Ref<gpu::Texture> single;
    if (t->desc().samples > 1) {
        gpu::TextureDesc one = t->desc();
        one.samples = 1;
        single = d.create_texture(one);
        d.resolve_texture(t, single.get());
        t = single.get();
    }
    d.blit_texture(t, all, copy.get(), all, gpu::Filter::Nearest);
    const auto bytes = d.read_texture(copy.get(), all);
    const std::string file = std::string(folder) + "/" + (d.info().api == gpu::Api::Vulkan ? "vk-" : "gl-") + name + ".ppm";
    if (std::FILE* f = std::fopen(file.c_str(), "wb")) {
        std::fprintf(f, "P6 %u %u 255\n", w, h);
        for (size_t n = 0; n + 3 < bytes.size(); n += 4) std::fwrite(&bytes[n], 1, 3, f);
        std::fclose(f);
    }
}
} // namespace xmn::render::enhanced::test
