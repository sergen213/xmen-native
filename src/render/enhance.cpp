#include "render/enhance.h"
#include "render/clock.h"
#include <algorithm>

namespace xmn::render {
void Enhancer::frame_begins(const ScenePoint& p) {
    if (!pipeline_) pipeline_ = std::make_unique<enhanced::Pipeline>(executor_.device());
    if (std::exchange(changed_, false)) pipeline_->configure(graphics_);
    pipeline_->begin_picture();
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
    if (describe(p, in)) pipeline_->opaque_done(in);
}

void Enhancer::scene_done(const ScenePoint& p) {
    enhanced::SceneInput in;
    if (describe(p, in)) pipeline_->scene_done(in);
    cut_ = false;
}
} // namespace xmn::render
