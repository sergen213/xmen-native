#include "zge/animation_player.h"
#include "zge/animation.h"
#include "zge/library_math.h"
#include "world/movement_tools.h"
#include "world/root_motion.h"
#include "world/game_state.h"
#include "zge/text.h"

namespace xmn::world {
namespace {
namespace old = original;
x87 dot_zyx(const Vec& a, const Vec& b) { return x87(a.z) * b.z + x87(a.y) * b.y + x87(a.x) * b.x; }
Vec between(const Vec& from, const Vec& to) { return {float(x87(to.x) - from.x), float(x87(to.y) - from.y), float(x87(to.z) - from.z), 0}; }
void copy_three(Vec& to, const Vec& from) { to.x = from.x, to.y = from.y, to.z = from.z; }
}
namespace moves {
// w y and w z stay unrounded.
void set_axes_of_rotation(Matrix& m, const Vec& q) {
    const x87 x2 = x87(q.x) + q.x, y2 = x87(q.y) + q.y;
    const float z2 = x87(q.z) + q.z;
    const float xx = q.x * x2, xy = q.x * y2, xz = q.x * x87(z2), yy = q.y * y2, yz = q.y * x87(z2), zz = q.z * x87(z2), wx = q.w * x2;
    const x87 wy = q.w * y2, wz = q.w * x87(z2);
    m.right.x = 1 - (x87(zz) + yy), m.right.y = xy + wz, m.right.z = xz - wy;
    m.up.x = xy - wz, m.up.y = 1 - (x87(zz) + xx), m.up.z = x87(wx) + yz;
    m.forward.x = wy + xz, m.forward.y = x87(yz) - wx, m.forward.z = 1 - (x87(yy) + xx);
}
}
void RootMotion::begin(MovingHero* hero, addr animation, RootMotion* r) {
    r->place = {};
    r->turn = {0, 0, 0, 1};
    r->way = {};
    if (animation) old::find_tracks(animation, r, zge::name_hash(0, "Root"));
    old::start_of_animation(port::virtual_call<addr>(hero, 6), &r->start);
    r->time = 0;
    Movement& m = *hero->movement;
    r->velocity = to_ptr(&m.velocity);
    r->place_of_hero = to_ptr(&m.place);
    copy_three(r->first_place, m.place);
    r->axes = to_ptr(&m.axes);
    r->in_real_time = 1;
}
void RootMotion::step(addr model, uint32_t, uint32_t run, float time, RootMotion* r) {
    if (run != xmn::zge::last_run(guest::ptr<zge::SceneObject>(model))) return;
    old::start_of_animation(model, &r->start);
    const auto now = [&] { return float(x87(time) - r->start); };
    if (time < r->time) {                                  // it begins again
        if (!(x87(time) - r->start > x87(1e-5f))) {
            r->turn = {0, 0, 0, 1};
            r->place = {};
        } else {
            if (r->turns) xmn::zge::sample_turn(reinterpret_cast<zge::BoneTracks*>(r), 0, reinterpret_cast<zge::Quaternion*>(&r->turn));
            if (r->places) xmn::zge::sample_place(reinterpret_cast<zge::BoneTracks*>(r), 0, reinterpret_cast<zge::Vector*>(&r->place));
        }
    }
    Local<Vec> sample;
    if (r->turns) {
        xmn::zge::sample_turn(reinterpret_cast<zge::BoneTracks*>(r), now(), reinterpret_cast<zge::Quaternion*>(&*sample));
        if (r->turn_is_there) {
            Local<Vec> before, change, axes;
            xmn::zge::invert(reinterpret_cast<zge::Quaternion*>(&*before), reinterpret_cast<const zge::Quaternion*>(&r->turn));
            old::multiply_rotations(&*change, &*before, &*sample);
            r->turn = *sample;
            old::rotation_of(&*axes, r->axes.get());
            old::multiply_rotations(&*axes, &*axes, &*change);
            moves::set_axes_of_rotation(*r->axes, *axes);
        }
    }
    if (r->places) {
        xmn::zge::sample_place(reinterpret_cast<zge::BoneTracks*>(r), now(), reinterpret_cast<zge::Vector*>(&*sample));
        if (r->place_is_there) {
            Vec& way = r->way;
            copy_three(way, between(r->place, *sample));
            copy_three(r->place, *sample);
            if (r->turns) {
                xmn::zge::sample_turn(reinterpret_cast<zge::BoneTracks*>(r), now(), reinterpret_cast<zge::Quaternion*>(&*sample));
                if (r->turn_is_there) {
                    xmn::zge::invert(reinterpret_cast<zge::Quaternion*>(&*sample), reinterpret_cast<const zge::Quaternion*>(&*sample));
                    old::rotate_by(&way, &*sample, &way);
                }
            }
            const Matrix& m = *r->axes;
            const Vec v = way;
            way.x = x87(v.z) * m.forward.x + x87(v.y) * m.up.x + x87(v.x) * m.right.x;
            way.y = x87(v.z) * m.forward.y + x87(v.y) * m.up.y + x87(v.x) * m.right.y;
            way.z = x87(v.z) * m.forward.z + x87(v.y) * m.up.z + x87(v.x) * m.right.z;
            x87 seconds = time_step();
            if (!r->in_real_time) seconds = time_speed() * float(seconds);
            const x87 factor = 1 / seconds;
            way.x = factor * way.x, way.y = factor * way.y, way.z = factor * way.z;
            copy_three(*r->velocity, way);
        }
    }
    r->time = time;
}

bool nearest_of_two(const Vec* a, const Vec* b, const Vec* c, const Vec* d, Vec* on_ab, Vec* on_cd, float* s, float* t) {
    const x87 wx = x87(a->x) - c->x, wy = x87(a->y) - c->y, wz = x87(a->z) - c->z, last = x87(d->z) - c->z;
    const Vec u = between(*a, *b), v = between(*c, *d);
    const float vv = last * v.z + v.y * x87(v.y) + v.x * x87(v.x);
    const float wv = wy * v.y + wx * v.x + wz * v.z, uv = dot_zyx(v, u), wu = wy * u.y + wx * u.x + wz * u.z;
    const float divisor = dot_zyx(u, u) * vv - x87(uv) * uv;
    if (near_zero(divisor)) return false;
    const x87 part = (x87(uv) * wv - x87(wu) * vv) / divisor;
    *s = part;
    *t = (part * uv + wv) / vv;
    const auto put = [](Vec* to, const Vec& from, const Vec& way, float p) {
        to->x = x87(way.x) * p + from.x, to->y = x87(way.y) * p + from.y, to->z = x87(way.z) * p + from.z;
    };
    if (*s > 1 || *s < 0) {
        const Vec* const end = *s > 1 ? b : a;
        copy_three(*on_ab, *end);
        if (on_cd) old::closest_on_segment(on_cd, c, d, end);
        return true;
    }
    put(on_ab, *a, u, *s);
    if (*t > 1 || *t < 0) {
        const Vec* const end = *t > 1 ? d : c;
        if (on_cd) copy_three(*on_cd, *end);
        old::closest_on_segment(on_ab, a, b, end);
        return true;
    }
    if (on_cd) put(on_cd, *c, v, *t);
    return true;
}
uint32_t side_of(const Vec* from, const Matrix* axes, const Vec* place, float most_ahead) {
    const Vec way = between(*from, *place);
    const x87 z = x87(place->z) - from->z;
    if (near_zero(float(root(z * way.z + way.y * x87(way.y) + way.x * x87(way.x))))) return uint32_t(Side::Here);
    Local<Vec> towards;
    if (const x87 length = root(dot_zyx(way, way)); length <= 0) {
        Local<Vec> ones;
        *ones = {1, 1, 1, 1};
        xmn::zge::normalize(reinterpret_cast<zge::Vector*>(&*towards), reinterpret_cast<const zge::Vector*>(&*ones));
    } else {
        const x87 factor = 1 / length;
        *towards = {float(factor * way.x), float(factor * way.y), float(factor * way.z), 0};
    }
    const float ahead = dot_zyx(*towards, axes->forward);
    if (absolute(ahead) > most_ahead) return uint32_t(ahead < 0 ? Side::Behind : Side::Front);
    return uint32_t(dot_zyx(*towards, axes->right) < 0 ? Side::Left : Side::Right);
}
} // namespace xmn::world
