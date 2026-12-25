#include "render/present.h"
#include "core/log.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace xmn::render {
namespace {
constexpr const char* kVertex = R"(
layout(location = 0) out vec2 uv;
void main() {
    vec2 p = vec2((VERTEX_INDEX << 1) & 2, VERTEX_INDEX & 2);
    uv = p;
    gl_Position = vec4(p.x * 2.0 - 1.0, 1.0 - p.y * 2.0, 0.0, 1.0);
}
)";
constexpr const char* kFragment = R"(
layout(XMN_UBO(0), std140) uniform Present { vec4 size; ivec4 mode; }; // picture w, h, texels per pixel x, y; mode.y: ramp, mode.z: space of the window
layout(XMN_TEX(0)) uniform sampler2D picture;
layout(XMN_TEX(1)) uniform sampler2D ramp;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
vec3 scaled() {
    vec2 at = uv * size.xy;
    if (mode.x == 0) return texelFetch(picture, ivec2(at), 0).rgb;
    if (mode.x == 1) return textureLod(picture, uv, 0.0).rgb;
    vec2 low = max(at - 0.5 * size.zw, vec2(0.0)), high = min(at + 0.5 * size.zw, size.xy);
    ivec2 first = ivec2(floor(low)), last = min(ivec2(ceil(high)) - 1, first + 15);
    vec3 sum = vec3(0.0);
    float weights = 0.0;
    for (int y = first.y; y <= last.y; ++y)
        for (int x = first.x; x <= last.x; ++x) {
            vec2 part = min(high, vec2(x + 1, y + 1)) - max(low, vec2(x, y));
            float w = max(part.x, 0.0) * max(part.y, 0.0);
            vec3 c = texelFetch(picture, ivec2(x, y), 0).rgb;
            sum += w * (mode.z != 0 ? c : pow(c, vec3(2.2)));
            weights += w;
        }
    sum /= max(weights, 1e-6);
    return mode.z != 0 ? sum : pow(sum, vec3(1.0 / 2.2));
}
void main() {
    vec3 c = scaled();
    if (mode.y != 0) {
        vec3 u = (clamp(c, 0.0, 1.0) * 255.0 + 0.5) / 256.0; // entry n lies at the centre of texel n
        c = vec3(textureLod(ramp, vec2(u.r, 0.5), 0.0).r, textureLod(ramp, vec2(u.g, 0.5), 0.0).g, textureLod(ramp, vec2(u.b, 0.5), 0.0).b);
    }
    if (mode.z != 0) c = to_window(c, mode.z);
    color = vec4(c, 1.0);
}
)";
} // namespace

PictureRect fit_picture(int window_width, int window_height, int width, int height) {
    PictureRect r{0, 0, float(window_width), float(window_height), width, height};
    if (window_width <= 0 || window_height <= 0 || width <= 0 || height <= 0) return r;
    const double scale = std::min(double(window_width) / width, double(window_height) / height);
    const int w = int(std::lround(width * scale)), h = int(std::lround(height * scale));
    const int left = (window_width - w) / 2, top = (window_height - h) / 2; // whole pixels
    if (window_width - w > 2) { r.width = float(w); r.x = float(left); }
    if (window_height - h > 2) { r.height = float(h); r.y = float(top); }
    return r;
}

void Presenter::draw(gpu::Device& device, gpu::Texture* picture, gpu::Texture* window, const PictureRect& r, const Ramp* ramp, gpu::ColorSpace space) {
    if (!program_) {
        const std::string fragment = std::string(kToWindow) + kFragment;
        program_ = device.create_program({kVertex, fragment, "present"});
    }
    if (ramp && (!table_ || ramp_ != *ramp)) {
        if (!table_) table_ = device.create_texture({.format = gpu::Format::RGBA16, .width = 256, .name = "gamma ramp"});
        ramp_ = *ramp;
        std::array<std::array<uint16_t, 4>, 256> texels;
        for (size_t n = 0; n < texels.size(); ++n) texels[n] = {ramp_[n], ramp_[256 + n], ramp_[512 + n], 65535};
        if (table_) device.update_texture(table_.get(), {.width = 256, .height = 1}, std::as_bytes(std::span(texels)), sizeof texels);
    }
    if (!table_) ramp = nullptr;
    gpu::PassDesc pass;
    pass.name = "present";
    pass.color[0] = {.texture = window, .load = gpu::Load::Clear};
    pass.clear_color[0] = {0, 0, 0, 1};
    if (program_ && picture && r.width >= 1 && r.height >= 1) {
        const float w = float(picture->desc().width), h = float(picture->desc().height);
        struct { float size[4]; int32_t mode[4]; } block{{w, h, w / r.width, h / r.height}, {}};
        block.mode[0] = w == r.width && h == r.height ? 0 : w > r.width || h > r.height ? 2 : 1;
        block.mode[1] = ramp != nullptr;
        block.mode[2] = int32_t(space);
        device.set_uniforms(0, device.upload(std::as_bytes(std::span(&block, 1))));
        device.set_texture(0, picture, {});
        device.set_texture(1, ramp ? table_.get() : nullptr, {});
        device.begin_pass(pass);
        device.set_viewport({r.x, r.y, r.width, r.height, 0, 1});
        device.set_scissor({int(r.x), int(r.y), int(r.width), int(r.height)});
        gpu::PipelineDesc p;
        p.program = program_.get();
        device.set_pipeline(p);
        device.draw(0, 3);
    } else device.begin_pass(pass);
    device.end_pass();
}
} // namespace xmn::render
