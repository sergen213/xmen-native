#include "render/enhance.h"
#include "render/clock.h"
#include <algorithm>

namespace xmn::render {
void Enhancer::frame_begins(const ScenePoint& p) {
    if (!pipeline_) pipeline_ = std::make_unique<enhanced::Pipeline>(executor_.device());
    if (std::exchange(changed_, false)) pipeline_->configure(graphics_);
    pipeline_->begin_picture();
    soft_ = false;
    // Moved draws are only of use when scene_done() puts the pictures together again.
    shift_ = p.targets && p.has_camera ? pipeline_->jitter() : std::array<float, 2>{};
    const int64_t now = now_ns();
    if (last_ns_) seconds_ = std::clamp(double(now - last_ns_) / 1e9, 1e-4, 0.25);
    last_ns_ = now;
}

bool Enhancer::describe(const ScenePoint& p, enhanced::SceneInput& in) {
    if (!p.targets || !p.has_camera || !p.targets->color[0] || !p.targets->depth) return false;
    in.color = executor_.lend(*p.targets->color[0]);
    in.depth = executor_.lend(*p.targets->depth);
    in.camera = {p.view, p.projection};
    in.viewport = p.viewport;
    in.jittered = shift_ != std::array<float, 2>{};
    in.cut = cut_;
    in.seconds = seconds_;
    return in.color && in.depth;
}

void Enhancer::opaque_done(const ScenePoint& p) {
    enhanced::SceneInput in;
    if (!describe(p, in)) return;
    pipeline_->opaque_done(in);
    gpu::Texture* distance = graphics_.soft_particles ? pipeline_->scene_distance() : nullptr;
    if (!distance) return;
    // Slots that the game's draws leave alone, so they stay bound for all of them.
    gpu::Device& device = executor_.device();
    const enhanced::SoftBlock block = pipeline_->soft();
    device.set_uniforms(enhanced::kSoftUniforms, device.upload(std::as_bytes(std::span(&block, 1))));
    device.set_texture(enhanced::kSoftTexture, distance, {.min = gpu::Filter::Nearest, .mag = gpu::Filter::Nearest});
    soft_ = true;
}

const gpu::PipelineDesc* Enhancer::scene_pipeline(Pipeline& p, const d3d9::Draw& d) {
    // The world's own renderer also draws decals, which lie on a surface and would fade away completely.
    constexpr uint32_t kWorldRenderer = 0x4560d3;
    if (!soft_ || d.caller == kWorldRenderer || p.desc.depth_write) return nullptr;
    const auto how = enhanced::soft_blend(p.desc.blend[0]);
    return how ? cache_.variant(p, size_t(*how), enhanced::soft_declarations(), enhanced::soft_code(*how)) : nullptr;
}

void Enhancer::scene_done(const ScenePoint& p) {
    enhanced::SceneInput in;
    if (describe(p, in)) pipeline_->scene_done(in);
    cut_ = soft_ = false;
}
} // namespace xmn::render
