#include "render/enhanced/passes.h"

namespace xmn::render::enhanced {
gpu::Texture* LightInAir::run(Toolbox& t, const Surfaces& s, gpu::Texture* scene, Volumetrics quality, uint32_t lights) {
    const Toolbox::Scope scope(t, "fx volumetric light");
    const uint32_t width = s.distance->desc().width / 4, height = s.distance->desc().height / 4;
    t.shape(rough_, "lit air with pattern", gpu::Format::RGBA16F, width, height);
    t.shape(smooth_, "lit air", gpu::Format::RGBA16F, width, height);
    const bool high = quality == Volumetrics::High;
    const struct alignas(16) { float density, farthest; int samples, shadow_steps, lights; } p{0.6f, 60.f, high ? 6 : 3, high ? 6 : 0, int(std::min(lights, high ? 16u : 8u))};
    t.parameters(p);
    t.read(0, s.distance.get());
    t.read(1, scene);
    t.write(0, rough_);
    t.run(t.compute("volumetrics.comp"), rough_.get());
    t.read(0, rough_.get());
    t.write(0, smooth_);
    t.run(t.compute("smooth.comp", "#define COLOR\n"), smooth_.get());
    return smooth_.get();
}
} // namespace xmn::render::enhanced
