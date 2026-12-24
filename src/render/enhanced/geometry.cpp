#include "render/enhanced/geometry.h"
#include <algorithm>
#include <cmath>

namespace xmn::render::enhanced {
namespace {
using M = std::array<double, 16>;
M multiply(const M& a, const M& b) {
    M out{};
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            for (int k = 0; k < 4; ++k) out[r * 4 + c] += a[r * 4 + k] * b[k * 4 + c];
    return out;
}
void store(float (&to)[16], const M& from) { for (int n = 0; n < 16; ++n) to[n] = float(from[n]); }
} // namespace

bool invert_affine(const std::array<double, 16>& m, std::array<double, 16>& out) {
    const double a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9], i = m[10];
    const double det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
    if (!(std::abs(det) > 1e-12)) return false;
    out = {(e * i - f * h) / det, (c * h - b * i) / det, (b * f - c * e) / det, 0,
           (f * g - d * i) / det, (a * i - c * g) / det, (c * d - a * f) / det, 0,
           (d * h - e * g) / det, (b * g - a * h) / det, (a * e - b * d) / det, 0, 0, 0, 0, 1};
    for (int n = 0; n < 3; ++n) out[12 + n] = -(m[12] * out[n] + m[13] * out[4 + n] + m[14] * out[8 + n]);
    return true;
}

View make_view(const SceneInput& in) {
    View out;
    std::copy(in.camera.view.begin(), in.camera.view.end(), out.view.begin());
    std::copy(in.camera.projection.begin(), in.camera.projection.end(), out.projection.begin());
    const M& p = out.projection;
    M inverse;
    if (!in.color || p[0] == 0 || p[5] == 0 || std::abs(p[11]) < 1e-6 || p[14] == 0 || !invert_affine(out.view, inverse)) return out;
    const double sign = p[11] > 0 ? 1 : -1;
    for (int n = 0; n < 3; ++n) { out.eye[n] = inverse[12 + n]; out.forward[n] = inverse[8 + n] * sign; }
    if (in.viewport.width > 0 && in.viewport.height > 0) {
        out.viewport[0] = in.viewport.x; out.viewport[1] = in.viewport.y; out.viewport[2] = in.viewport.width; out.viewport[3] = in.viewport.height;
    } else { out.viewport[2] = in.color->desc().width; out.viewport[3] = in.color->desc().height; }
    out.valid = true;
    return out;
}

FrameBlock make_frame(const SceneInput& in, const View& now, const View& before, std::array<float, 2> jitter) {
    FrameBlock f;
    const double width = in.color->desc().width, height = in.color->desc().height;
    f.size[0] = float(width); f.size[1] = float(height); f.size[2] = float(1 / width); f.size[3] = float(1 / height);
    const M& p = now.projection;
    const double* v = now.viewport;
    const double sx = p[0] * 0.5 * v[2], sy = -p[5] * 0.5 * v[3];
    const double ox = v[0] + jitter[0] + (p[8] / p[11] * 0.5 + 0.5) * v[2], oy = v[1] + jitter[1] + (0.5 - p[9] / p[11] * 0.5) * v[3];
    f.project[0] = float(sx); f.project[1] = float(sy); f.project[2] = float(ox); f.project[3] = float(oy);
    f.unproject[0] = float(1 / sx); f.unproject[1] = float(1 / sy); f.unproject[2] = float(-ox / sx); f.unproject[3] = float(-oy / sy);
    // clip.z / clip.w = p[10] / p[11] + p[14] / w, then the depth range of the viewport.
    const double low = in.viewport.width > 0 ? in.viewport.min_depth : 0, high = in.viewport.width > 0 ? in.viewport.max_depth : 1;
    f.depth[0] = float(p[14] * (high - low));
    f.depth[1] = float(low + p[10] / p[11] * (high - low));
    f.depth[2] = in.metre;
    f.depth[3] = float(in.seconds);

    M world;
    invert_affine(now.view, world);
    for (int n = 0; n < 3; ++n) world[8 + n] /= p[11]; // from distance to the game's z
    M relative = world;                                // to the eye, which keeps precision far from the origin
    relative[12] = relative[13] = relative[14] = 0;
    store(f.world_from_view, relative);
    for (int n = 0; n < 3; ++n) {                      // the axes of the view are the rows of `world`
        const double length = std::sqrt(world[n * 4] * world[n * 4] + world[n * 4 + 1] * world[n * 4 + 1] + world[n * 4 + 2] * world[n * 4 + 2]);
        f.up[n] = float((world[n * 4] * in.up[0] + world[n * 4 + 1] * in.up[1] + world[n * 4 + 2] * in.up[2]) / length);
    }
    f.up[3] = in.material ? 1.f : 0.f;
    if (before.valid) {
        const double* w = before.viewport;
        const M to_pixels{0.5 * w[2], 0, 0, 0, 0, -0.5 * w[3], 0, 0, 0, 0, 1, 0, w[0] + 0.5 * w[2], w[1] + 0.5 * w[3], 0, 1};
        store(f.previous_pixel, multiply(multiply(multiply(world, before.view), before.projection), to_pixels));
        f.counts[3] = 1;
    }
    f.jitter[0] = jitter[0]; f.jitter[1] = jitter[1];
    if (in.fog.enabled && in.fog.end > in.fog.start) {
        f.fog[0] = in.fog.start;
        f.fog[1] = 1 / (in.fog.end - in.fog.start);
        std::copy(in.fog.color.begin(), in.fog.color.end(), f.fog_color);
    }
    return f;
}

ShadowTile make_shadow_tile(Vec3 light, Vec3 center, float radius, std::array<float, 4> area) {
    ShadowTile t;
    double axis[3], away = 0;
    for (int n = 0; n < 3; ++n) { axis[n] = center[n] - light[n]; away += axis[n] * axis[n]; }
    away = std::sqrt(away);
    if (!(away > 1e-4)) { axis[0] = axis[2] = 0; axis[1] = 1; away = 1; }
    for (double& a : axis) a /= away;
    // Too close, the light would stand inside; it moves back and keeps its direction.
    away = std::max(away, 2.0 * radius);
    for (int n = 0; n < 3; ++n) t.light[n] = float(center[n] - axis[n] * away);
    t.center = center;
    t.radius = radius;
    t.near = float(away - radius);
    t.far = float(away + radius);
    t.area = area;
    // Lights stand above; a fixed sideways axis keeps the texels from turning with the character.
    const double help[3]{std::abs(axis[2]) < 0.9 ? 0.0 : 1.0, 0.0, std::abs(axis[2]) < 0.9 ? 1.0 : 0.0};
    double right[3]{help[1] * axis[2] - help[2] * axis[1], help[2] * axis[0] - help[0] * axis[2], help[0] * axis[1] - help[1] * axis[0]};
    const double length = std::hypot(right[0], right[1], right[2]);
    for (double& a : right) a /= length;
    const double up[3]{axis[1] * right[2] - axis[2] * right[1], axis[2] * right[0] - axis[0] * right[2], axis[0] * right[1] - axis[1] * right[0]};
    const double scale = std::sqrt(away * away - radius * radius) / (radius * 1.08), q = double(t.far) / (t.far - t.near);
    M view{};
    for (int n = 0; n < 3; ++n) { view[n * 4] = right[n]; view[n * 4 + 1] = up[n]; view[n * 4 + 2] = axis[n]; }
    view[12] = view[13] = view[14] = 0;
    for (int n = 0; n < 3; ++n) { view[12] -= right[n] * t.light[n]; view[13] -= up[n] * t.light[n]; view[14] -= axis[n] * t.light[n]; }
    view[15] = 1;
    const M all = multiply(view, M{scale, 0, 0, 0, 0, scale, 0, 0, 0, 0, q, 1, 0, 0, -q * t.near, 0});
    for (int n = 0; n < 16; ++n) t.clip_from_world[n] = float(all[n]);
    return t;
}

bool is_cut(const View& now, const View& before, float metre) {
    if (!now.valid || !before.valid) return true;
    double turned = 0, moved = 0;
    for (int n = 0; n < 3; ++n) { turned += now.forward[n] * before.forward[n]; moved += (now.eye[n] - before.eye[n]) * (now.eye[n] - before.eye[n]); }
    double length = 0, length_before = 0;
    for (int n = 0; n < 3; ++n) { length += now.forward[n] * now.forward[n]; length_before += before.forward[n] * before.forward[n]; }
    turned /= std::sqrt(length * length_before);
    const double zoom = now.projection[0] / before.projection[0];
    return turned < 0.82 || moved > 25.0 * metre * metre || !(zoom > 0.8 && zoom < 1.25); // 35 degrees, 5 metres
}
} // namespace xmn::render::enhanced
