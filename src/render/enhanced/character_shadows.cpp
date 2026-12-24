#include "render/enhanced/passes.h"
#include <algorithm>

namespace xmn::render::enhanced {
gpu::Texture* CharacterShadows::run(Toolbox& t, const Surfaces& s, const SceneInput& in, const View& view, Shadows quality) {
    const Toolbox::Scope scope(t, "fx character shadows");
    const uint32_t width = s.distance->desc().width, height = s.distance->desc().height;
    t.shape(rough_, "shadows with pattern", gpu::Format::RG16F, width, height);
    t.shape(smooth_, "shadows", gpu::Format::RG16F, width, height);
    // Mirrors shaders/shadow.comp.
    struct Tile { float atlas[16], light[4], center[4], area[4], radius[4]; };
    struct alignas(16) Block { int count, blockers, taps; float softness; Tile tiles[kMostShadows]; } b{};
    b.count = int(std::min<size_t>(in.shadows.size(), kMostShadows));
    b.blockers = quality == Shadows::Medium ? 0 : quality == Shadows::High ? 8 : 12;
    const bool rays = quality == Shadows::RayTraced;
    b.taps = quality == Shadows::Medium ? 8 : quality == Shadows::High ? 12 : rays ? 4 : 20;
    b.softness = 0.09f * in.metre;                 // half the size of the lamp
    const double sign = view.projection[11] > 0 ? 1 : -1;
    std::array<double, 16> world;
    if (!invert_affine(view.view, world)) return nullptr;
    for (int n = 0; n < b.count; ++n) {
        const ShadowTile& from = in.shadows[size_t(n)];
        Tile& to = b.tiles[n];
        for (int r = 0; r < 4; ++r)                // the shaders' view space to the clip space of the light
            for (int c = 0; c < 4; ++c) {
                double sum = 0;
                for (int k = 0; k < 4; ++k) sum += world[size_t(r * 4 + k)] * double(from.clip_from_world[size_t(k * 4 + c)]);
                to.atlas[r * 4 + c] = float(sum * (r == 2 ? sign : 1));
            }
        const auto turn = [&](const Vec3& p, float* out) {
            for (int c = 0; c < 3; ++c) out[c] = float((p[0] * view.view[size_t(c)] + p[1] * view.view[size_t(4 + c)] + p[2] * view.view[size_t(8 + c)] + view.view[size_t(12 + c)]) * (c == 2 ? sign : 1));
        };
        turn(from.light, to.light);
        turn(from.center, to.center);
        to.light[3] = from.near;
        to.center[3] = from.far;
        std::copy(from.area.begin(), from.area.end(), to.area);
        to.radius[0] = from.radius;
    }
    t.parameters(b);
    t.read(0, s.distance.get());
    t.read(1, s.normals.get());
    if (!rays) t.read(2, in.shadow_atlas);
    t.write(0, rough_);
    t.run(t.compute("shadow.comp", rays ? "#define RAYS\n" : ""), rough_.get());
    t.read(0, rough_.get());
    t.write(0, smooth_);
    t.run(t.compute("smooth.comp"), smooth_.get());
    return smooth_.get();
}
} // namespace xmn::render::enhanced
