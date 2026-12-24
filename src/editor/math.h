#pragma once
// Vectors and matrices for viewing. Matrices are column-major and multiply column vectors, as in GLSL.
#include "editor/write.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace xmn::editor {
inline Vec3 operator+(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(const Vec3& a, float f) { return {a.x * f, a.y * f, a.z * f}; }
inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(const Vec3& v) { return std::sqrt(dot(v, v)); }
inline Vec3 unit(const Vec3& v) {
    const float l = length(v);
    return l > 0 ? v * (1 / l) : Vec3{};
}
inline Vec3 center(const Box& b) { return (b.min + b.max) * 0.5f; }
inline Quat turn(const Vec3& axis, float angle) {
    const float s = std::sin(angle / 2);
    return {axis.x * s, axis.y * s, axis.z * s, std::cos(angle / 2)};
}
inline Quat conjugate(const Quat& q) { return {-q.x, -q.y, -q.z, q.w}; }

struct Matrix {
    std::array<float, 16> m{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

    static Matrix place(const Vec3& p, const Quat& q, const Vec3& scale = {1, 1, 1}) {
        const Vec3 x = rotate(q, {scale.x, 0, 0}), y = rotate(q, {0, scale.y, 0}), z = rotate(q, {0, 0, scale.z});
        return {{x.x, x.y, x.z, 0, y.x, y.y, y.z, 0, z.x, z.y, z.z, 0, p.x, p.y, p.z, 1}};
    }
    friend Matrix operator*(const Matrix& a, const Matrix& b) {
        Matrix out;
        for (std::size_t c = 0; c < 4; ++c)
            for (std::size_t r = 0; r < 4; ++r) out.m[c * 4 + r] = a.m[r] * b.m[c * 4] + a.m[4 + r] * b.m[c * 4 + 1] + a.m[8 + r] * b.m[c * 4 + 2] + a.m[12 + r] * b.m[c * 4 + 3];
        return out;
    }
    Vec3 point(const Vec3& v) const { return {m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12], m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13], m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14]}; }
    Vec3 direction(const Vec3& v) const { return {m[0] * v.x + m[4] * v.y + m[8] * v.z, m[1] * v.x + m[5] * v.y + m[9] * v.z, m[2] * v.x + m[6] * v.y + m[10] * v.z}; }
};

struct Ray { Vec3 origin, direction; }; // the direction has length 1

// Looks into the world of the game: x right, y down, z forward with both angles 0.
struct Camera {
    Vec3 position;
    float yaw = 0, pitch = 0;   // radians; a positive pitch looks up
    float field = 1.0f;         // vertical, radians
    float near_plane = 0.08f, far_plane = 20000;
    float distance = 5;         // to the point that the orbit turns around

    Vec3 forward() const { return {std::sin(yaw) * std::cos(pitch), -std::sin(pitch), std::cos(yaw) * std::cos(pitch)}; }
    Vec3 right() const { return {std::cos(yaw), 0, -std::sin(yaw)}; }
    Vec3 up() const { return cross(right(), forward()); }
    Vec3 pivot() const { return position + forward() * distance; }

    Matrix view_projection(float aspect) const {
        const Vec3 f = forward(), r = right(), u = up();
        const float h = 1 / std::tan(field / 2), w = h / aspect, a = far_plane / (far_plane - near_plane);
        const Matrix view{{r.x, u.x, f.x, 0, r.y, u.y, f.y, 0, r.z, u.z, f.z, 0, -dot(r, position), -dot(u, position), -dot(f, position), 1}};
        const Matrix projection{{w, 0, 0, 0, 0, h, 0, 0, 0, 0, a, 1, 0, 0, -near_plane * a, 0}};
        return projection * view;
    }
    // x and y from 0 to 1 over the view, from the top left.
    Ray ray(float x, float y, float aspect) const {
        const float h = std::tan(field / 2);
        return {position, unit(forward() + right() * ((2 * x - 1) * h * aspect) + up() * ((1 - 2 * y) * h))};
    }
    // Place on the view from 0 to 1, and the distance in front of the camera; false when behind it.
    bool project(const Vec3& p, float aspect, float& x, float& y, float& depth) const {
        const Vec3 v = p - position;
        depth = dot(v, forward());
        if (depth < near_plane) return false;
        const float h = std::tan(field / 2);
        x = 0.5f + dot(v, right()) / (depth * h * aspect) / 2;
        y = 0.5f - dot(v, up()) / (depth * h) / 2;
        return true;
    }
    void look(const Vec3& target) {
        const Vec3 d = target - position;
        distance = std::max(0.01f, length(d));
        yaw = std::atan2(d.x, d.z);
        pitch = std::atan2(-d.y, std::sqrt(d.x * d.x + d.z * d.z));
    }
    // Moves back along the line of sight until the box fits.
    void frame(const Box& box, float aspect = 1.5f) {
        const float radius = std::max(0.05f, length(box.max - box.min) / 2), narrow = std::min(field, 2 * std::atan(std::tan(field / 2) * aspect));
        distance = radius / std::sin(narrow / 2);
        position = center(box) - forward() * distance;
    }
};

// Distance along the ray, or a negative number.
inline float hit_triangle(const Ray& ray, const Vec3& a, const Vec3& b, const Vec3& c) {
    const Vec3 u = b - a, v = c - a, p = cross(ray.direction, v);
    const float det = dot(u, p);
    if (std::abs(det) < 1e-12f) return -1;
    const Vec3 t = ray.origin - a;
    const float x = dot(t, p) / det;
    if (x < 0 || x > 1) return -1;
    const Vec3 q = cross(t, u);
    const float y = dot(ray.direction, q) / det;
    return y < 0 || x + y > 1 ? -1 : dot(v, q) / det;
}
inline bool hit_box(const Ray& ray, const Box& box, float limit) {
    float from = 0, to = limit;
    for (int axis = 0; axis < 3; ++axis) {
        const float o = (&ray.origin.x)[axis], d = (&ray.direction.x)[axis], low = (&box.min.x)[axis], high = (&box.max.x)[axis];
        if (std::abs(d) < 1e-9f) {
            if (o < low || o > high) return false;
            continue;
        }
        const float a = (low - o) / d, b = (high - o) / d;
        from = std::max(from, std::min(a, b)), to = std::min(to, std::max(a, b));
    }
    return from <= to;
}
inline float hit_sphere(const Ray& ray, const Vec3& at, float radius) {
    const Vec3 v = at - ray.origin;
    const float along = dot(v, ray.direction), square = dot(v, v) - along * along;
    return along < 0 || square > radius * radius ? -1 : along;
}
} // namespace xmn::editor
