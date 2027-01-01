// Running on a wall (also the way down of a slide) and Wolverine's pounce. Quirk of the original: a quarry without a place leaves what was
// on its stack as that place; here it is (0, 0, 0).
#include "world/movement_tools.h"
#include "zge/math.h"

namespace xmn::world {
using namespace moves;
namespace {
constexpr float kNearly = 1e-5f, kHalf = 0.5f;
// Along the wall, the way he runs: with `way` not against it.
Vec along_wall(const Movement& m, const Vec& way) {
    Vec side = cross(kDownwards, m.wall_normal);
    const x87 along = dot_zyx(side, way);
    if (!(along > x87(kNearly)) && along < x87(-kNearly)) side.x = -side.x, side.y = -side.y, side.z = -side.z;
    return side;
}
void face_along(Movement* m, const Vec& way) {
    Local<Vec> to;
    *to = way;
    Movement::face(m, &*to);
}
void run_ahead(Movement& m, float speed) {
    const x87 by = speed;
    m.velocity.x = by * m.axes.forward.x, m.velocity.y = by * m.axes.forward.y, m.velocity.z = by * m.axes.forward.z;
}
Vec place_of(addr quarry) {
    Vec place{};
    if (const Vec* const at = port::virtual_call<const Vec*>(guest::ptr(quarry), 13)) place = *at;
    return place;
}
}

int start_wall_run(MovingHero* h) {
    Movement& m = *h->movement;
    // Standing, he runs the way he looks, else the way he moves.
    const bool stands = zge::float_absolute(m.speed) < x87(kNearly);
    Vec side = cross(kDownwards, m.wall_normal);
    const x87 along = dot_zyx(side, stands ? m.axes.forward : m.velocity);
    if (!(along > x87(kNearly)) && along < x87(-kNearly)) side.x = -side.x, side.y = -side.y, side.z = -side.z;
    face_along(&m, side);
    run_ahead(m, original::wall_run_start_speed());
    m.speed = original::wall_run_start_speed();
    return 1;
}
void run_on_wall(MovingHero* h, float dt) {
    Movement& m = *h->movement;
    const float fall = m.velocity.y;
    face_along(&m, along_wall(m, m.axes.forward));
    run_ahead(m, original::wall_run_start_speed());
    m.velocity.y = fall;
    const x87 friction = h->movement->state == Move::WallSlide ? original::wall_slide_friction() : original::wall_run_friction();
    const x87 pull = (x87(1.0f) - friction) * x87(original::hero_fall()) * x87(dt);
    const x87 none = x87(0.0f) * pull;
    const float x = float(none), y = float(pull);
    m.velocity.x = x87(x) + m.velocity.x;
    m.velocity.y = x87(y) + m.velocity.y;
    m.velocity.z = none + x87(m.velocity.z);
    Vec& v = m.velocity;
    const x87 length = zge::square_root(dot_zyx(v, v));
    m.speed = float(length);
    if (!(length > x87(original::top_speed()))) return;
    // above a top speed of at least 0 the length is not 0
    const x87 by = x87(1.0f) / zge::square_root(x87(v.x) * v.x + x87(v.y) * v.y + x87(v.z) * v.z);
    v.x = by * x87(v.x), v.y = by * x87(v.y), v.z = by * x87(v.z);
    const x87 top = original::top_speed();
    v.x = top * x87(v.x), v.y = top * x87(v.y), v.z = top * x87(v.z);
    m.speed = original::top_speed();
}

int start_pounce(MovingHero* h) {
    Movement& m = *h->movement;
    Pounce& p = m.pounce;
    bool ahead = !p.quarry;
    if (p.quarry) {
        const Vec at = place_of(p.quarry);
        const x87 x = x87(at.x) - m.place.x, y = x87(at.y) - m.place.y, z = x87(at.z) - m.place.z;
        p.distance = float(zge::square_root(z * z + y * y + x * x));
        ahead = zge::float_absolute(p.distance) < x87(kNearly);
    }
    if (ahead) {
        const float down = -original::pounce_arc_height();
        const x87 exact = x87(original::pounce_reach()) * x87(kHalf);
        const float far = float(exact);
        Vec v{0, down, far, 0};
        const x87 length = zge::square_root(exact * far + x87(down) * down);
        x87 last;
        if (!(length > x87(0.0f)) && length == length) {
            Local<Vec> ones, to;
            *ones = {1, 1, 1, 1};
            zge::normalize(engine(&*to), engine(&*ones));
            put(v, *to);
            last = v.z;
        } else {
            const x87 by = x87(1.0f) / length;
            v.x = float(x87(0.0f) * by);
            v.y = float(x87(v.y) * by);
            last = by * x87(far);
        }
        const x87 speed = original::pounce_speed();
        v.x = speed * x87(v.x), v.y = speed * x87(v.y), v.z = speed * last;
        const Matrix& a = m.axes;
        const Vec out{float(x87(v.z) * a.forward.x + x87(v.y) * a.up.x + x87(v.x) * a.right.x),
                      float(x87(v.x) * a.right.y + x87(v.z) * a.forward.y + x87(v.y) * a.up.y),
                      float(x87(v.y) * a.up.z + x87(v.x) * a.right.z + x87(v.z) * a.forward.z), 0};
        put(m.velocity, out);
    }
    p.has_passed = 0;
    put(p.last_way, m.axes.forward);
    return 1;
}
void face_quarry(MovingHero* h) {
    Movement& m = *h->movement;
    if (!m.pounce.quarry) return;
    const Vec at = place_of(m.pounce.quarry);
    face_along(&m, {float(x87(at.x) - m.place.x), 0, float(x87(at.z) - m.place.z), 0});
}
void fly_at_quarry(MovingHero* h, float dt) {
    Movement& m = *h->movement;
    Pounce& p = m.pounce;
    Vec& v = m.velocity;
    if (!p.quarry || !port::virtual_call<int>(guest::ptr(p.quarry), 28)) {
        const x87 by = -(x87(original::pounce_gravity()) * x87(dt));
        const float gx = float(by * x87(kDownwards.x)), gy = float(by * x87(kDownwards.y)), gz = float(by * x87(kDownwards.z));
        const x87 x = x87(gx) + v.x;
        const float y = float(x87(gy) + v.y), z = float(x87(gz) + v.z);
        v.x = float(x), v.y = y, v.z = z;
    } else {
        const Vec at = place_of(p.quarry);
        const x87 x = x87(at.x) - m.place.x, y = x87(at.y) - m.place.y, z = x87(at.z) - m.place.z;
        const x87 f = zge::square_root(z * z + y * y + x * x) / x87(p.distance) * x87(original::pounce_arc_height()) - x87(original::pounce_arc_bottom());
        const x87 aim_x = f * x87(kDownwards.x) + x87(at.x);
        const float lift = float(f * x87(kDownwards.y)), side = float(f * x87(kDownwards.z));
        const x87 aim_y = x87(lift) + at.y;
        const float aim_z = float(x87(side) + at.z);
        Vec way{float(aim_x - x87(m.place.x)), float(aim_y - x87(m.place.y)), 0, 0};
        const x87 exact_z = x87(aim_z) - m.place.z;
        way.z = float(exact_z);
        const x87 length = zge::square_root(exact_z * way.z + x87(way.y) * way.y + x87(way.x) * way.x);
        x87 last;
        if (!(length > x87(0.0f)) && length == length) {
            Local<Vec> ones, to;
            *ones = {1, 1, 1, 1};
            zge::normalize(engine(&*to), engine(&*ones));
            put(way, *to);
            last = way.z;
        } else {
            const x87 by = x87(1.0f) / length;
            way.x = float(x87(way.x) * by);
            way.y = float(x87(way.y) * by);
            last = by * x87(way.z);
        }
        const x87 speed = original::pounce_speed();
        way.x = speed * x87(way.x), way.y = x87(way.y) * speed;
        const x87 z_part = last * speed;
        way.z = float(z_part);
        const x87 ahead = z_part * m.axes.forward.z + x87(way.y) * m.axes.forward.y + x87(way.x) * m.axes.forward.x;
        if (ahead < x87(0.0f)) p.has_passed = 1;
        else put(v, way);
    }
    const x87 turned = x87(v.z) * p.last_way.z + x87(v.y) * p.last_way.y + x87(p.last_way.x) * v.x;
    if (turned < x87(kHalf)) p.has_passed = 1;
    put(p.last_way, v);
}
} // namespace xmn::world
