#include "render/enhanced/passes.h"
#include <algorithm>

namespace xmn::render::enhanced {
gpu::Texture* Bloom::run(Toolbox& t, gpu::Texture* scene) {
    const Toolbox::Scope scope(t, "fx bloom");
    uint32_t width = scene->desc().width / 2, height = scene->desc().height / 2, levels = 1;
    while (levels < 6 && std::min(width, height) >> levels >= 8) ++levels;
    down_.resize(levels);
    up_.resize(levels - 1);
    for (uint32_t n = 0; n < levels; ++n) {
        t.shape(down_[n], "bloom, smaller", gpu::Format::RGBA16F, width >> n, height >> n);
        if (n + 1 < levels) t.shape(up_[n], "bloom, larger", gpu::Format::RGBA16F, width >> n, height >> n);
        t.read(0, n ? down_[n - 1].get() : scene, kLinear);
        t.write(0, down_[n]);
        t.run(t.compute("bloom_down.comp", n ? "" : "#define FIRST\n"), down_[n].get());
    }
    for (uint32_t n = levels - 1; n-- > 0;) {
        t.read(0, down_[n].get());
        t.read(1, n + 2 < levels ? up_[n + 1].get() : down_[n + 1].get(), kLinear);
        t.write(0, up_[n]);
        t.run(t.compute("bloom_up.comp"), up_[n].get());
    }
    return levels > 1 ? up_[0].get() : down_[0].get();
}

void ExposureMeter::run(Toolbox& t, gpu::Texture* scene) {
    const Toolbox::Scope scope(t, "fx exposure");
    if (!state_) {
        state_ = t.device.create_buffer({.size = 16, .storage = true, .name = "exposure"});
        restart_ = true;
        if (!state_) return;
    }
    const struct alignas(16) { float part, most_stops, speed; int restart; } p{0.25f, 0.35f, 1.2f, restart_};
    restart_ = false;
    t.parameters(p);
    t.read(0, scene, kLinear);
    bind(t);
    if (gpu::Program* program = t.compute("meter.comp")) t.device.dispatch(program, 1, 1, 1);
}
void ExposureMeter::bind(Toolbox& t) { t.device.set_storage(1, {state_.get(), 0, 16}); }

gpu::Texture* Grading::run(Toolbox& t, const Surfaces& s, const GradeInput& in) {
    const Toolbox::Scope scope(t, "fx grading");
    const uint32_t width = in.scene->desc().width, height = in.scene->desc().height;
    t.shape(result_, "graded picture", gpu::Format::RGBA8, width, height);
    const bool hdr = in.headroom > 1;
    if (hdr) t.shape(gain_, "highlights", gpu::Format::R16F, width, height);
    else gain_ = {};
    const bool adapts = in.meter && in.meter->buffer();
    const struct alignas(16) { float bloom, fog, stops, headroom; int adapt; } p{in.bloom ? in.bloom_strength : 0, in.fog ? 1.f : 0.f, in.stops, in.headroom, adapts};
    t.parameters(p);
    t.read(0, in.scene);
    t.read(1, s.distance.get());
    t.read(2, in.fog);
    t.read(3, in.bloom, kLinear);
    if (adapts) in.meter->bind(t);
    else {
        static constexpr float neutral[4]{};
        t.device.set_storage(1, t.device.upload(std::as_bytes(std::span(neutral))));
    }
    t.write(0, result_);
    if (hdr) t.write(1, gain_);
    t.run(t.compute("grade.comp", hdr ? "#define GAIN\n" : ""), result_.get());
    return result_.get();
}
} // namespace xmn::render::enhanced
