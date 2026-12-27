#include "sounds/stream_voices.h"
#include <cmath>
#include <cstring>

namespace xmn::sounds {
namespace {
void limit_to_box(float* v, const zge::Vector& size) {     // outside it becomes the nearest side
    constexpr float kNearZero = 9.99999975e-06f;
    const float half[] = {size.x, size.y, size.z};
    for (uint32_t i = 0; i < 3; ++i) if (!(half[i] > std::fabs(v[i]))) v[i] = float(v[i] > kNearZero ? 1 : -kNearZero > v[i] ? -1 : 0) * half[i];
}
}
void Zone::construct(const zge::Vector* size_, const zge::Matrix* axes_, uint32_t kind_) {
    constexpr float kSame = 0.0199999996f;                 // smaller parts of an axis do not count
    std::memcpy(&size, size_, sizeof(size));
    std::memcpy(&axes, axes_, sizeof(axes));
    kind = kind_;
    if (kind != Box) return;
    const auto square = [](float v) { return x87(v) * v; };
    float length[3];
    uint32_t along[3] = {7, 7, 7};
    for (uint32_t i = 0; i < 3; ++i) {
        const zge::Vector& r = axes_->row[i];
        length[i] = float(std::sqrt(i ? square(r.x) + square(r.y) + square(r.z) : square(r.y) + square(r.z) + square(r.x)));
    }
    bool upright = true;
    for (uint32_t i = 0; upright && i < 3; ++i) {
        const float part[] = {axes_->row[i].x, axes_->row[i].y, axes_->row[i].z};
        for (uint32_t k = 0; k < 3; ++k) if (std::fabs(part[k]) > kSame) along[i] &= 1u << k;
        upright = along[i] != 0;
    }
    if (!upright || along[0] & along[1] & along[2]) {
        for (uint32_t i = 0; i < 3; ++i) { axes.row[i].x *= length[i]; axes.row[i].y *= length[i]; axes.row[i].z *= length[i]; }
        size.x *= length[0];
        size.y *= length[1];
        size.z *= length[2];
        return;
    }
    kind = UprightBox;
    const float half[] = {size_->x, size_->y, size_->z};
    for (uint32_t i = 0; i < 3; ++i) {
        if (along[i] & 1) size.x = length[i] * half[i];
        if (along[i] & 2) size.y = length[i] * half[i];
        if (along[i] & 4) size.z = length[i] * half[i];
    }
    for (uint32_t i = 0; i < 3; ++i) { axes.row[i].x = i == 0; axes.row[i].y = i == 1; axes.row[i].z = i == 2; }
}
void Zone::closest(Place* p) const {
    const zge::Vector& c = axes.row[3];
    switch (kind) {
    case Sphere: {
        const float x = p->x - c.x, y = p->y - c.y, z = p->z - c.z;
        const float distance = float(std::sqrt(x87(z) * z + x87(y) * y + x87(x) * x));
        if (!(distance > size.w)) return;
        const float k = size.w / distance;
        *p = {c.x + x * k, y * k + c.y, c.z + z * k};
        return;
    }
    case RoughSphere: {
        const float x = c.x - p->x, y = c.y - p->y, z = c.z - p->z; // sic: so it finds the point on the other side
        const float distance = fast_distance(x, y, z);
        if (!(distance > size.w)) return;
        const float k = size.w / distance;
        *p = {c.x + k * x, c.y + y * k, c.z + z * k};
        return;
    }
    case Box: {
        const float x = p->x - c.x, y = p->y - c.y, z = p->z - c.z;
        const auto& [r, u, f, w] = axes.row;
        float v[3] = {r.z * z + r.y * y + r.x * x, u.z * z + u.y * y + u.x * x, f.z * z + f.y * y + f.x * x};
        limit_to_box(v, size);
        *p = {f.x * v[2] + u.x * v[1] + r.x * v[0] + c.x, f.y * v[2] + u.y * v[1] + r.y * v[0] + c.y, f.z * v[2] + u.z * v[1] + r.z * v[0] + c.z};
        return;
    }
    case UprightBox: {
        float v[3] = {p->x - c.x, p->y - c.y, p->z - c.z};
        limit_to_box(v, size);
        *p = {c.x + v[0], v[1] + c.y, v[2] + c.z};
        return;
    }
    default: return;
    }
}
} // namespace xmn::sounds
