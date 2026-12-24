#include "render/enhanced/passes.h"

namespace xmn::render::enhanced {
gpu::Texture* Occlusion::run(Toolbox& t, const Surfaces& s, AmbientOcclusion kind, float metre) {
    const Toolbox::Scope scope(t, "fx ambient occlusion");
    const uint32_t width = s.distance->desc().width / 2, height = s.distance->desc().height / 2;
    t.shape(rough_, "occlusion with pattern", gpu::Format::RG16F, width, height);
    t.shape(smooth_, "occlusion", gpu::Format::RG16F, width, height);
    t.read(0, s.distance.get());
    t.read(1, s.normals.get());
    t.write(0, rough_);
    if (kind == AmbientOcclusion::Ssao) {
        const struct alignas(16) { float radius; int samples; } p{0.9f * metre, 10};
        t.parameters(p);
        t.run(t.compute("ssao.comp"), rough_.get());
    } else if (kind == AmbientOcclusion::RayTraced) {
        const struct alignas(16) { float radius; int rays; } p{2.5f * metre, 4};
        t.parameters(p);
        t.run(t.compute("ray_occlusion.comp"), rough_.get());
    } else {
        const struct alignas(16) { float radius; int slices, steps; } p{1.6f * metre, 2, 4};
        t.parameters(p);
        t.run(t.compute("gtao.comp"), rough_.get());
    }
    t.read(0, rough_.get());
    t.write(0, smooth_);
    t.run(t.compute("smooth.comp"), smooth_.get());
    return smooth_.get();
}

gpu::Texture* ContactShadows::run(Toolbox& t, const Surfaces& s, uint32_t lights, float metre) {
    const Toolbox::Scope scope(t, "fx contact shadows");
    const uint32_t width = s.distance->desc().width / 2, height = s.distance->desc().height / 2;
    t.shape(rough_, "contact shadows with pattern", gpu::Format::RG16F, width, height);
    t.shape(smooth_, "contact shadows", gpu::Format::RG16F, width, height);
    // ambient: what the game's fixed ambient light is worth next to a lamp of brightness 1 at one metre
    const struct alignas(16) { float reach, ambient; int steps, lights; } p{0.35f * metre, 0.15f, 12, int(std::min(lights, 4u))};
    t.parameters(p);
    t.read(0, s.distance.get());
    t.read(1, s.normals.get());
    t.write(0, rough_);
    t.run(t.compute("contact.comp"), rough_.get());
    t.read(0, rough_.get());
    t.write(0, smooth_);
    t.run(t.compute("smooth.comp"), smooth_.get());
    return smooth_.get();
}
} // namespace xmn::render::enhanced
