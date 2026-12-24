#include "render/enhanced/passes.h"

namespace xmn::render::enhanced {
void Radiance::run(Toolbox& t, gpu::Texture* scene) {
    const Toolbox::Scope scope(t, "fx radiance");
    t.shape(texture, "radiance", gpu::Format::RGBA16F, scene->desc().width / 2, scene->desc().height / 2, Toolbox::Use::Storage, 5);
    t.read(0, scene);
    t.write(0, texture);
    t.run(t.compute("radiance.comp"), texture.get());
    if (texture) t.device.generate_mips(texture.get());
}

gpu::Texture* Denoiser::run(Toolbox& t, gpu::Texture* signal, const Surfaces& s, gpu::Texture* motion, const How& how) {
    const uint32_t width = signal->desc().width, height = signal->desc().height;
    bool fresh = false;
    for (int n = 0; n < 2; ++n) {
        fresh |= t.shape(joined_[n], "joined pictures", gpu::Format::RGBA16F, width, height);
        fresh |= t.shape(memory_[n], "age", gpu::Format::RG16F, width, height);
        t.shape(blurred_[n], "blur", gpu::Format::RGBA16F, width, height);
    }
    const int last = now_;
    now_ ^= 1;
    const struct alignas(16) { float longest, clamp_width; int valid, has_motion; } p{how.longest, how.clamp_width, valid_ && !fresh && t.frame().counts[3], motion != nullptr};
    valid_ = true;
    t.parameters(p);
    t.read(0, signal);
    t.read(1, joined_[last].get());
    t.read(2, memory_[last].get());
    t.read(3, s.distance.get());
    t.read(4, motion);
    t.write(0, joined_[now_]);
    t.write(1, memory_[now_]);
    t.run(t.compute("temporal.comp"), signal);
    gpu::Texture* result = joined_[now_].get();
    t.read(1, s.distance.get());
    t.read(2, s.normals.get());
    for (int n = 0; n < how.blurs; ++n) {
        const struct alignas(16) { int gap; } q{1 << n};
        t.parameters(q);
        t.read(0, result);
        t.write(0, blurred_[n & 1]);
        t.run(t.compute("spatial.comp"), signal);
        result = blurred_[n & 1].get();
    }
    return result;
}

gpu::Texture* Bounce::run(Toolbox& t, const Surfaces& s, const Radiance& light, gpu::Texture* motion, float metre, bool rays) {
    const Toolbox::Scope scope(t, "fx global illumination");
    t.shape(rough_, "bounced light with noise", gpu::Format::RGBA16F, s.distance->desc().width / 2, s.distance->desc().height / 2);
    const struct alignas(16) { float radius; int slices, steps; } p{5.f * metre, 2, 6};
    t.parameters(p);
    t.read(0, s.distance.get());
    t.read(1, s.normals.get());
    t.read(2, light.texture.get(), kLinearMips);
    t.write(0, rough_);
    if (rays) {
        const struct alignas(16) { float reach; } q{12.f * metre};
        t.parameters(q);
        t.run(t.compute("ray_light.comp"), rough_.get());
    } else t.run(t.compute("bounce.comp"), rough_.get());
    // One ray for each pixel is far noisier than a search with many steps.
    return rough_ ? denoiser_.run(t, rough_.get(), s, motion, rays ? Denoiser::How{32, 3.f, 5} : Denoiser::How{16, 1.5f, 3}) : nullptr;
}

gpu::Texture* ScreenReflections::run(Toolbox& t, const Surfaces& s, const Radiance& light, gpu::Texture* material, gpu::Texture* motion, float metre, bool rays) {
    const Toolbox::Scope scope(t, "fx reflections");
    t.shape(rough_, "reflections with noise", gpu::Format::RGBA16F, s.distance->desc().width / 2, s.distance->desc().height / 2);
    const struct alignas(16) { float reach, thickness; int steps; } p{12.f * metre, 0.4f * metre, 32};
    t.parameters(p);
    t.read(0, s.distance.get());
    t.read(1, s.normals.get());
    t.read(2, light.texture.get(), kLinearMips);
    t.read(3, material);
    t.write(0, rough_);
    if (rays) {
        const struct alignas(16) { float reach; } q{30.f * metre};
        t.parameters(q);
        t.run(t.compute("ray_light.comp", "#define MIRROR\n"), rough_.get());
    } else t.run(t.compute("reflect.comp"), rough_.get());
    // Reflections do not move with their surface, so the past is trusted for a short time only.
    return rough_ ? denoiser_.run(t, rough_.get(), s, motion, {6, 1.0f, 1}) : nullptr;
}

void apply_lighting(Toolbox& t, const Surfaces& s, const Lighting& l, gpu::Texture* scene, gpu::Texture* material, gpu::Texture* target) {
    if (!l.occlusion && !l.contact && !l.bounce && !l.reflections && !l.shadows) return;
    const Toolbox::Scope scope(t, "fx lighting");
    const struct alignas(16) { float occlusion, contact, bounce, reflections, shadows; } p{l.occlusion ? 1.f : 0.f, l.contact ? 0.8f : 0.f, l.bounce ? 1.f : 0.f, l.reflections ? 1.f : 0.f, l.shadows ? 1.f : 0.f};
    t.parameters(p);
    t.read(0, s.distance.get());
    t.read(1, s.normals.get());
    t.read(2, scene);
    t.read(3, material);
    t.read(4, l.occlusion);
    t.read(5, l.contact);
    t.read(6, l.bounce);
    t.read(7, l.reflections);
    t.read(8, l.shadows);
    const gpu::BlendTarget blend{.enable = true, .src = gpu::Blend::One, .dst = gpu::Blend::SrcAlpha, .write_mask = 7};
    t.draw(t.graphics("screen.vert", "light.frag"), target, &blend);
}
} // namespace xmn::render::enhanced
