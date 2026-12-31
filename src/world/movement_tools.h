#pragma once
// Arithmetic that the states of the movement share.
#include "world/animation_names.h"
#include "world/movement.h"

namespace xmn::world::moves {
constexpr Vec kDownwards{0, -1, 0, 0};                     // y points down
inline zge::Vector* engine(Vec* v) { return reinterpret_cast<zge::Vector*>(v); }
inline zge::Matrix* engine(Matrix* m) { return reinterpret_cast<zge::Matrix*>(m); }
inline void put(Vec& to, const Vec& v) { to.x = v.x, to.y = v.y, to.z = v.z; }
Matrix axes_of_rotation(const Vec& quaternion);    // the three rows; defined in mobile.cpp
inline void scale(Vec& v, x87 by) { v.x = v.x * by, v.y = v.y * by, v.z = v.z * by; }
inline x87 dot_zyx(const Vec& a, const Vec& b) { return a.z * x87(b.z) + a.y * x87(b.y) + a.x * x87(b.x); }
inline void normalize_xyz(Vec& v) { normalize(v, root(squared_xyz(v.x, v.y, v.z))); }
inline float speed_xyz(const Vec& v) { return root(squared_xyz(v.x, v.y, v.z)); }
inline bool is_small(x87 v) { return near_zero(float(v)); }
inline Vec cross(const Vec& a, const Vec& b) {
    return {float(x87(a.y) * b.z - x87(b.y) * a.z), float(x87(a.z) * b.x - x87(b.z) * a.x), float(x87(a.x) * b.y - x87(b.x) * a.y), 0};
}
inline float setting(MovingHero* h, original::HeroSetting which) { return original::hero_setting(which, original::index_of_hero(h)); }
inline float angle_between(float cosine) { return absolute(float(int16_t(zge::angle_of_cosine(cosine)) * x87(kDegreesPerStep))); }
inline float cosine_of(x87 v) { return v < 1 ? v > -1 ? v : x87(-1) : x87(1); }
// Turns towards a direction, by so many degrees at most.
inline void turn_to(Movement* m, const Vec& way, x87 cosine, float most) {
    Vec& ahead = m->axes.forward;
    if (!(angle_between(cosine_of(cosine)) > most)) {
        Local<Vec> to;
        *to = way;
        return Movement::face(m, &*to);
    }
    const x87 side = dot_zyx(way, m->axes.right);
    const x87 sign = side > 1e-5f ? 1 : side < -1e-5f ? -1 : 1;
    zge::rotate_y(engine(&ahead), engine(&ahead), angle_steps(sign * most * kStepsPerDegree));
    Movement::face(m, &ahead);
}
inline void play(MovingHero* h, uint32_t number, float blend) { h->call<void>(27, numbered_animation(number), blend, 1, 0, 0, 0xcc2d324, 0); }
inline void set_animation_speed(MovingHero* h, float speed) { original::set_animation_speed(h->call<addr>(6), speed); }
// Where he moves, or looks when he stands.
inline Vec direction_of(const Movement& m, float speed) {
    if (near_zero(speed)) return {m.axes.forward.x, m.axes.forward.y, m.axes.forward.z, 0};
    Vec v{m.velocity.x, m.velocity.y, m.velocity.z, 0};
    normalize_xyz(v);
    return v;
}
// The three axes of `m` from a rotation; its place and the fourth column stay. Defined with the root motion.
void set_axes_of_rotation(Matrix& m, const Vec& quaternion);
} // namespace xmn::world::moves
