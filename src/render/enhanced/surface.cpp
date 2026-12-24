#include "render/enhanced/passes.h"
#include <algorithm>
#include <cmath>

namespace xmn::render::enhanced {
void Surfaces::find_distance(Toolbox& t, gpu::Texture* depth) {
    const Toolbox::Scope scope(t, "fx depth");
    t.shape(distance, "distance", gpu::Format::R32F, depth->desc().width, depth->desc().height, Toolbox::Use::Storage, 5);
    if (!distance) return;
    gpu::Program* p = t.compute("distance.comp", depth->desc().samples > 1 ? "#define MULTISAMPLED\n" : "");
    t.read(0, depth);
    for (uint32_t n = 0; n < 5; ++n) t.write(n, distance, n);
    t.run(p, distance.get());
}
void Surfaces::find_normals(Toolbox& t) {
    const Toolbox::Scope scope(t, "fx normals");
    t.shape(normals, "normals", gpu::Format::RG16F, distance->desc().width, distance->desc().height);
    t.read(0, distance.get());
    t.write(0, normals);
    t.run(t.compute("normals.comp"), normals.get());
}

std::vector<GpuLight> sort_lights(const SceneInput& in, const View& view) {
    struct Rated { GpuLight light; double weight; };
    std::vector<Rated> all;
    all.reserve(in.lights.size());
    const auto& v = view.view;
    const double sign = view.projection[11];
    const auto turn = [&](const Vec3& d, float (&out)[4], bool place) {
        for (int c = 0; c < 3; ++c) out[c] = float((d[0] * v[c] + d[1] * v[4 + c] + d[2] * v[8 + c] + (place ? v[12 + c] : 0)) * (c == 2 ? sign : 1));
    };
    for (const Light& l : in.lights) {
        const float bright = std::max({l.color[0], l.color[1], l.color[2]});
        if (!(bright > 0) || (l.kind != Light::Kind::Directional && !(l.range > 0))) continue;
        Rated r{};
        for (int c = 0; c < 3; ++c) r.light.color[c] = l.color[c];
        r.light.color[3] = l.inner;
        r.light.direction[3] = l.kind == Light::Kind::Spot ? l.outer : -2.f;
        if (l.kind != Light::Kind::Point) {
            turn(l.direction, r.light.direction, false);
            const float length = std::hypot(r.light.direction[0], r.light.direction[1], r.light.direction[2]);
            if (!(length > 0)) continue;
            for (int c = 0; c < 3; ++c) r.light.direction[c] /= length;
        }
        if (l.kind == Light::Kind::Directional) r.weight = 1e6 * bright;
        else {
            turn(l.position, r.light.position, true);
            r.light.position[3] = l.range;
            for (int c = 0; c < 3; ++c) r.light.falloff[c] = l.falloff[c];
            r.light.falloff[3] = l.core;
            const float* p = r.light.position;
            if (p[2] < -l.range) continue;         // lights nothing in front of the camera
            // Measured a little ahead of the camera, where the player's character is.
            const double away = std::hypot(p[0], p[1], p[2] - 6.0 * in.metre) / in.metre;
            r.weight = bright / (1 + away * away);
        }
        all.push_back(r);
    }
    std::ranges::stable_sort(all, std::greater{}, &Rated::weight);
    std::vector<GpuLight> out;
    for (size_t n = 0; n < all.size() && n < kMostLights; ++n) out.push_back(all[n].light);
    return out;
}
void bind_rays(Toolbox& t, const RayWorld& w) {
    t.device.ray_tracing()->set_scene(w.scene);
    t.device.set_storage(3, w.colors);
}
gpu::Slice bind_lights(Toolbox& t, std::span<const GpuLight> lights) {
    static constexpr GpuLight nothing{};
    const gpu::Slice s = t.device.upload(std::as_bytes(lights.empty() ? std::span(&nothing, 1) : lights));
    t.device.set_storage(0, s);
    return s;
}
} // namespace xmn::render::enhanced
