#include "render/enhanced/passes.h"
#include "render/enhanced/smaa/AreaTex.h"
#include "render/enhanced/smaa/SearchTex.h"
#include <algorithm>

namespace xmn::render::enhanced {
std::array<float, 2> TemporalAa::jitter(uint64_t picture) {
    const auto halton = [](uint64_t n, uint64_t base) {
        float out = 0, part = 1;
        for (; n; n /= base) { part /= float(base); out += part * float(n % base); }
        return out - 0.5f;
    };
    return {halton(picture % 8 + 1, 2), halton(picture % 8 + 1, 3)};
}
gpu::Texture* TemporalAa::run(Toolbox& t, gpu::Texture* scene, const Surfaces& s, gpu::Texture* motion, gpu::Texture* material) {
    const Toolbox::Scope scope(t, "fx temporal anti-aliasing");
    bool fresh = false;
    for (auto& h : history_) fresh |= t.shape(h, "history", gpu::Format::RGBA16F, scene->desc().width, scene->desc().height);
    const int last = now_;
    now_ ^= 1;
    const struct alignas(16) { float steady; int valid, has_motion, has_material; } p{0.1f, valid_ && !fresh && t.frame().counts[3], motion != nullptr, material != nullptr};
    valid_ = true;
    t.parameters(p);
    t.read(0, scene, kLinear);
    t.read(1, history_[last].get(), kLinear);
    t.read(2, s.distance.get());
    t.read(3, motion);
    t.read(4, material);
    t.write(0, history_[now_]);
    t.run(t.compute("taa.comp"), scene);
    return history_[now_].get();
}

gpu::Texture* Fxaa::run(Toolbox& t, gpu::Texture* picture) {
    const Toolbox::Scope scope(t, "fx FXAA");
    t.shape(result_, "FXAA", gpu::Format::RGBA8, picture->desc().width, picture->desc().height);
    t.read(0, picture, kLinear);
    t.write(0, result_);
    t.run(t.compute("fxaa.comp"), result_.get());
    return result_.get();
}

gpu::Texture* Smaa::run(Toolbox& t, gpu::Texture* picture) {
    const Toolbox::Scope scope(t, "fx SMAA");
    using enum gpu::Format;
    if (!area_ || !search_) {
        area_ = t.device.create_texture({.format = RG8, .width = AREATEX_WIDTH, .height = AREATEX_HEIGHT, .name = "SMAA areas"});
        search_ = t.device.create_texture({.format = R8, .width = SEARCHTEX_WIDTH, .height = SEARCHTEX_HEIGHT, .name = "SMAA searches"});
        if (!area_ || !search_) return picture;
        t.device.update_texture(area_.get(), {.width = AREATEX_WIDTH, .height = AREATEX_HEIGHT}, std::as_bytes(std::span(areaTexBytes)), AREATEX_PITCH);
        t.device.update_texture(search_.get(), {.width = SEARCHTEX_WIDTH, .height = SEARCHTEX_HEIGHT}, std::as_bytes(std::span(searchTexBytes)), SEARCHTEX_PITCH);
    }
    const uint32_t width = picture->desc().width, height = picture->desc().height;
    t.shape(edges_, "SMAA edges", RG8, width, height, Toolbox::Use::Target);
    t.shape(weights_, "SMAA weights", RGBA8, width, height, Toolbox::Use::Target);
    t.shape(result_, "SMAA", RGBA8, width, height, Toolbox::Use::Target);
    static constexpr gpu::BlendTarget all;
    t.read(0, picture, kLinear);
    t.draw(t.graphics("smaa_edges.vert", "smaa_edges.frag"), edges_.get(), &all, gpu::Load::Clear);
    t.read(0, edges_.get(), kLinear);
    t.read(1, area_.get(), kLinear);
    t.read(2, search_.get(), kLinear);
    t.draw(t.graphics("smaa_weights.vert", "smaa_weights.frag"), weights_.get(), &all, gpu::Load::Clear);
    t.read(0, picture, kLinear);
    t.read(1, weights_.get(), kLinear);
    t.draw(t.graphics("smaa_blend.vert", "smaa_blend.frag"), result_.get(), &all, gpu::Load::Discard);
    return result_.get();
}

gpu::Texture* Sharpening::run(Toolbox& t, gpu::Texture* picture, int percent) {
    const Toolbox::Scope scope(t, "fx sharpening");
    t.shape(result_, "sharpened picture", gpu::Format::RGBA8, picture->desc().width, picture->desc().height);
    const struct alignas(16) { float sharpness; } p{float(std::clamp(percent, 0, 100)) / 100};
    t.parameters(p);
    t.read(0, picture);
    t.write(0, result_);
    t.run(t.compute("sharpen.comp"), result_.get());
    return result_.get();
}

void store_picture(Toolbox& t, gpu::Texture* picture, gpu::Texture* target) {
    const Toolbox::Scope scope(t, "fx store");
    t.read(0, picture);
    t.draw(t.graphics("screen.vert", "store.frag"), target);
}
} // namespace xmn::render::enhanced
