// Ladders, ropes and poles; lines to slide on; poles to walk along.
#include "world/movement_tools.h"

namespace xmn::world {
using namespace moves;
namespace {
constexpr Vec kWorldUp{0, 1, 0, 0}, kWorldAhead{0, 0, 1, 0};
void turn_round(Rail& r) {
    r.direction.x = -r.direction.x, r.direction.y = -r.direction.y, r.direction.z = -r.direction.z;
    const Vec first = r.first;
    put(r.first, r.second);
    put(r.second, first);
}
bool is_at_second_end(const Rail& r) {
    return near_zero(float(r.place.x - x87(r.second.x))) && near_zero(float(r.place.y - x87(r.second.y))) && near_zero(float(r.place.z - x87(r.second.z)));
}
// The rail points where he goes. `least`: against it by more than this.
void point_along(Rail& r, const Vec& way, float least) {
    const x87 along = dot_zyx(way, r.direction);
    if (along < least) turn_round(r);
    else if (is_small(along) && is_at_second_end(r)) turn_round(r);
}
x87 along(const Rail& r, x87 x, x87 y, x87 z) { return z * r.direction.z + y * r.direction.y + x * r.direction.x; }
x87 along(const Rail& r, const Vec& end, const Vec& place) { return along(r, end.x - x87(place.x), end.y - x87(place.y), end.z - x87(place.z)); }
void project(Vec& v, const Rail& r, x87 length) { v.x = length * r.direction.x, v.y = length * r.direction.y, v.z = length * r.direction.z; }
bool looks_up_or_down(const Vec& ahead) { return absolute(float(kDownwards.y * x87(ahead.y) + kDownwards.x * x87(ahead.x) + kDownwards.z * x87(ahead.z))) > 0.970000029f; }
// Place after a step. Two of the sums stay on the stack of the coprocessor.
void step(Vec& place, const Vec& from, const Vec& velocity, float dt) {
    const float z = dt * x87(velocity.z);
    const x87 x = dt * x87(velocity.x), y = dt * x87(velocity.y);
    place.x = x + from.x, place.y = y + from.y, place.z = z + x87(from.z);
}
}
int is_past_end(const Rail* r, const Vec* place) { return along(*r, r->first, *place) > 0 || along(*r, r->second, *place) < 0; }
void nearest_on_rail(const Vec* place, Rail* r) {
    Vec& p = r->place;
    p.x = place->x - x87(r->first.x), p.y = place->y - x87(r->first.y), p.z = place->z - x87(r->first.z);
    project(p, *r, dot_zyx(p, r->direction));
    p.x = p.x + x87(r->first.x), p.y = p.y + x87(r->first.y), p.z = p.z + x87(r->first.z);
    if (along(*r, r->first, p) > 0) put(p, r->first);
    else if (along(*r, r->second, p) < 0) put(p, r->second);
}

// ---- up and down
int hold_ladder(MovingHero* h) {
    Movement* const m = h->movement.get();
    Rail& r = m->rail;
    point_along(r, direction_of(*m, m->speed), 0);
    m->velocity = {};
    Matrix& axes = m->axes;
    if (m->state == Move::Ladder) axes.forward.x = -r.normal.x, axes.forward.y = -r.normal.y, axes.forward.z = -r.normal.z;
    const float slope = kWorldUp.y * x87(axes.forward.y) + kWorldUp.z * x87(axes.forward.z) + kWorldUp.x * x87(axes.forward.x);
    put(axes.up, absolute(slope) > 0.970000029f ? kWorldAhead : kWorldUp);
    square_axes(&axes.right, &axes.up, &axes.forward);
    put(m->place, r.place);
    return 1;
}
void play_climb_still(MovingHero* h) {
    const Move state = h->movement->state;
    if (state != Move::Ladder && state != Move::Rope) return;
    play(h, state == Move::Ladder ? 3 : 6, 0.100000001f);
    set_animation_speed(h, 1);
}
static void play_climb(MovingHero* h, uint32_t on_ladder, uint32_t on_rope) {
    const Move state = h->movement->state;
    if (state == Move::Ladder) play(h, on_ladder, 0.100000001f);
    else if (state == Move::Rope) play(h, on_rope, 0.100000001f);
}
void play_climb_down(MovingHero* h) { play_climb(h, 5, 8); }
int start_climb(MovingHero* h) {
    Movement* const m = h->movement.get();
    original::climb_animation() = 0;
    m->speed = root(m->velocity.z * x87(m->velocity.z) + m->velocity.y * x87(m->velocity.y) + m->velocity.x * x87(m->velocity.x));
    hold_ladder(h);
    play_climb_still(h);
    h->flags &= ~8u;
    return 1;
}
void end_climb(MovingHero* h) {
    Movement* const m = h->movement.get();
    m->air_time = 0;
    m->place.y = m->place.y - x87(0.00999999978f);
    m->rail.first = m->rail.second = {};
    h->flags |= 8;
}
void climb(MovingHero* h, float dt) {
    Movement* const m = h->movement.get();
    Rail& r = m->rail;
    Vec& v = m->velocity;
    m->speed = root(v.z * x87(v.z) + v.y * x87(v.y) + v.x * x87(v.x));
    point_along(r, direction_of(*m, m->speed), -9.99999975e-06f);
    const float stick = h->commands->y;
    float speed;
    if (m->state != Move::VerticalPole) {
        speed = -(original::climb_speed() * x87(stick));
        project(v, r, kDownwards.y * x87(r.direction.y) + kDownwards.z * x87(r.direction.z) + kDownwards.x * x87(r.direction.x));
        v.x = speed * x87(v.x), v.y = speed * x87(v.y), v.z = speed * x87(v.z);
    } else {                                               // slides down, and faster if he wants to; upwards he only brakes
        x87 now;
        if (stick < -1e-5f) {
            now = v.y - dt * x87(12);
            const float most = original::climb_speed() * x87(stick);
            const x87 downwards = now < 0 ? now : x87(0);
            now = downwards > most ? now < 0 ? now : x87(0) : x87(most);
        } else if (stick > 1e-5f) {
            now = dt * x87(stick) * 15 + v.y;
            if (now > 9) now = 9;
        } else {
            now = v.y - dt * x87(15);
            if (now < 0) now = 0;
        }
        speed = now;
        v.x = 0, v.y = now, v.z = 0;
        project(v, r, dot_zyx(v, r.direction));
    }
    m->speed = root(v.z * x87(v.z) + v.x * x87(v.x) + v.y * x87(v.y));
    uint32_t& shown = original::climb_animation();
    if (near_zero(speed)) {
        if (shown) play_climb_still(h);
        shown = 0;
        return;
    }
    const uint32_t wanted = speed > 0 ? 1 : 2;
    if (shown != wanted) wanted == 1 ? play_climb(h, 4, 7) : play_climb_down(h);
    shown = wanted;
    if (m->state == Move::Ladder || m->state == Move::Rope) set_animation_speed(h, absolute(h->commands->y));
}
void climb_on(MovingHero* h, float dt) {
    Movement* const m = h->movement.get();
    put(m->last_place, m->place);
    step(m->place, m->place, m->velocity, dt);
    m->unknown_3f0 = {};
    const bool past = is_past_end(&m->rail, &m->place);
    measure_velocity(h, dt);
    if (!past) return;
    original::move_hero_phantom(h);
    if (original::find_rail(h, &m->rail, m->unknown_4c0, h->phantom, 0, 0, 0, 0x18, 0) == 1) {
        hold_ladder(h);
        return;
    }
    if (m->state != Move::VerticalPole) {
        Vec& v = m->velocity;
        if (dot_zyx(kDownwards, v) > 0) {                  // over the top: forwards and up
            Vec way{float(kDownwards.x + x87(m->axes.forward.x)), float(kDownwards.y + x87(m->axes.forward.y)), 0, 0};
            x87 z = kDownwards.z + x87(m->axes.forward.z);
            way.z = z;
            const x87 length = root(z * way.z + way.y * x87(way.y) + way.x * x87(way.x));
            if (length <= 0) {
                normalize(way, length);
                z = way.z;
            } else {
                const x87 factor = 1 / length;
                way.x = way.x * factor, way.y = way.y * factor;
                z = way.z * factor;
            }
            const x87 push = original::push_at_ladder_top();
            const float ahead = z * push;
            v.x = push * way.x + v.x, v.y = way.y * push + v.y, v.z = ahead + x87(v.z);
        }
        set_move(h, Move::Fall);
        return;
    }
    put(m->place, m->last_place);
    put(m->velocity, original::nowhere());
    m->speed = 0;
}

// ---- lines and poles
int hold_rail(MovingHero* h) {
    Movement* const m = h->movement.get();
    Rail& r = m->rail;
    Matrix& axes = m->axes;
    const Vec& now = m->velocity;
    Vec way;
    if (const float speed = speed_xyz(now); near_zero(speed)) put(way, axes.forward);
    else {
        const x87 factor = 1 / x87(speed);
        way.x = factor * now.x, way.y = factor * now.y;
        const x87 z = factor * now.z;
        way.z = z;
        const x87 slope = z * r.direction.z + way.y * x87(r.direction.y) + way.x * x87(r.direction.x);
        if (!(slope < original::least_slope_to_turn()) && dot_zyx(way, axes.forward) < -1e-5f) {
            axes.forward.x = -axes.forward.x, axes.forward.y = -axes.forward.y, axes.forward.z = -axes.forward.z;
            axes.right.x = -axes.right.x, axes.right.y = -axes.right.y, axes.right.z = -axes.right.z;
        }
    }
    point_along(r, way, 0);
    const float cosine = absolute(float(dot_zyx(way, r.direction)));
    const float most = angle_steps(original::slow_rail_angle() * x87(kStepsPerDegree)) * x87(kRadiansPerStep);
    x87 speed = zge::cosine(most) > cosine ? original::slow_rail_factor() * x87(m->speed) : x87(m->speed);
    if (speed < 0.5f) speed = 0.5f;
    project(m->velocity, r, speed);
    m->speed = speed;
    const float slope = dot_zyx(kDownwards, axes.forward);
    if (absolute(slope) > 0.970000029f) axes.up = cross(m->velocity, axes.right);
    else put(axes.up, kWorldUp);
    square_axes(&axes.right, &axes.up, &axes.forward);
    nearest_on_rail(&m->place, &r);
    put(m->place, r.place);
    m->air_time = 0;
    return 1;
}
int start_rail(MovingHero* h) {
    Movement* const m = h->movement.get();
    Matrix& axes = m->axes;
    m->unknown_438 = 0;
    hold_rail(h);
    if (!near_zero(m->speed)) {
        if (const Vec way = direction_of(*m, m->speed); dot_zyx(way, axes.forward) < 0) {
            put(axes.forward, way);
            square_axes(&axes.right, &axes.up, &axes.forward);
            put(axes.up, kWorldUp);
            square_axes(&axes.forward, &axes.right, &axes.up);
        }
    }
    switch (m->state) {
    case Move::ZipLineZip: play(h, 13, 0.100000001f); break;
    case Move::ZipLineHang: play(h, 0x16, 0.300000012f); break;
    case Move::PoleWalk: break;
    default: play(h, 14, 0.300000012f); break;
    }
    h->flags &= ~8u;
    return 1;
}
void end_rail(MovingHero* h) {
    Movement* const m = h->movement.get();
    m->unknown_438 = 0;
    m->air_time = 0;
    if (m->state == Move::Grind) m->place.y = m->place.y - x87(0.00999999978f);
    m->rail.first = m->rail.second = {};
    Vec& ahead = m->axes.forward;
    if (near_zero(ahead.x) && near_zero(ahead.z)) Movement::face(m, &kWorldAhead);
    else {
        ahead.y = 0;
        Movement::face(m, &ahead);
    }
    h->flags |= 8;
}
namespace {
struct Touched { float hurts = 0; bool blocks = false; };
// What is above his head: material that hurts, or something that stops him.
Touched look_above(MovingHero* h) {
    constexpr int kHurts = 2, kKills = 4;
    const Movement& m = *h->movement;
    Touched t;
    const addr proxy = h->call<addr>(59);
    for (int32_t i = 0; i < original::plane_count(proxy); ++i) {
        const original::PlaneOfProxy& p = original::planes_of_proxy(proxy)[i];
        const float x = p.place.x - x87(m.place.x);
        const x87 y = p.place.y - x87(m.place.y), z = p.place.z - x87(m.place.z);
        if (!(y * m.axes.up.y + z * m.axes.up.z + x * x87(m.axes.up.x) < -0.5f)) continue;
        float hurts = 0;
        if (p.part != ~0u) {
            const addr owner = original::material_owner(p.touched);
            if (const addr material = original::find_material(owner, original::material_number(p.touched, p.part))) {
                const uint8_t kind = original::byte_property(material, 2, 0x10);
                if (kind == kHurts) hurts = original::float_property(material, 5, 0x1c);
                else if (kind == kKills) original::respawn_hero_for(h, original::you_died());
            }
        }
        if (near_zero(hurts)) t.blocks = true;
        else if (hurts > t.hurts) t.hurts = hurts;
    }
    return t;
}
// At the end of one rail: goes on with the next one, or falls.
void leave_rail(MovingHero* h, float dt) {
    Movement* const m = h->movement.get();
    Local<Rail> other;                                     // the next one, looked for from this one
    *other = m->rail;
    const uint32_t kinds = m->state == Move::ZipLineZip ? 2 : m->state == Move::ZipLineHang ? 4 : m->state == Move::PoleWalk ? 0x100 : 1;
    original::move_hero_phantom(h);
    const bool found = original::find_rail(h, &*other, m->unknown_4c0, h->phantom, 0, 0, 0, kinds, 0) == 1;
    const auto stay = [&] { h->call<void>(23, &m->last_place); };
    if (!found) {
        if (m->state == Move::PoleWalk) stay();
        else set_move(h, Move::Fall);
        return;
    }
    const auto is_near = [](float a, float b) { return absolute(float(a - x87(b))) < 0.100000001f; };
    const Vec &a = m->rail.place, &b = other->place;
    if (m->state == Move::PoleWalk && is_near(a.x, b.x) && is_near(a.y, b.y) && is_near(a.z, b.z)) { // it is the same one
        Local<Vec> way, next;
        pole_velocity(h, dt, &*way, &*other);
        step(*next, b, *way, dt);
        if (is_past_end(&*other, &*next)) return stay();
    }
    m->rail = *other;
    hold_rail(h);
}
}
void go_on_rail(MovingHero* h, float dt) {
    Movement* const m = h->movement.get();
    put(m->last_place, m->place);
    step(m->place, m->place, m->velocity, dt);
    m->unknown_3f0 = {};
    const bool on_rail = m->state >= Move::Grind && m->state <= Move::PoleWalk;
    h->call<void>(23, &m->place);
    Local<original::PointCollector> support;
    support->proxy = h->call<addr>(59);
    support->table = original::kPointCollectorTable;
    support->early_out = 3.40282347e+38f;
    support->items = to_ptr(support->own);
    support->room = 0x80000008;
    original::collect_support(h->call<addr>(59), &*support);
    const Touched above = look_above(h);
    if (!near_zero(above.hurts)) h->call<void>(54, float(above.hurts * x87(dt)));
    if (on_rail && above.blocks) {
        h->call<void>(23, &m->last_place);
        if (m->state == Move::Grind) set_move(h, Move::Stand);
        else if (m->state == Move::ZipLineZip || m->state == Move::ZipLineHang) set_move(h, Move::Fall);
    } else if (is_past_end(&m->rail, &m->place)) leave_rail(h, dt);
    nearest_on_rail(&m->place, &m->rail);
    if (!(support->room & 0x80000000)) original::release_physics(support->items.value, (support->room & 0x3fffffff) * sizeof(original::PlaneOfProxy));
}
void pole_velocity(MovingHero* h, float, Vec* to, Rail* r) {
    const Movement& m = *h->movement;
    point_along(*r, direction_of(m, m.speed), -9.99999975e-06f);
    const float rate = original::pole_speed();
    const float x = rate * x87(h->commands->x), y = rate * x87(0), z = rate * -x87(h->commands->y);
    Local<Matrix> axes;
    copy_stick_axes(h, &*axes);
    Vec way;
    way.x = axes->up.x * x87(y) + axes->forward.x * x87(z) + axes->right.x * x87(x);
    way.y = axes->right.y * x87(x) + axes->up.y * x87(y) + axes->forward.y * x87(z);
    way.z = axes->up.z * x87(y) + axes->right.z * x87(x) + axes->forward.z * x87(z);
    const float length = root(way.y * x87(way.y) + way.z * x87(way.z) + way.x * x87(way.x));
    if (near_zero(length)) return put(*to, original::nowhere());
    const x87 factor = 1 / x87(length);
    const float slope = factor * way.z * r->direction.z + factor * way.y * r->direction.y + way.x * factor * r->direction.x;
    // Nearly along the pole he goes at full speed.
    const x87 part = absolute(slope) < 0.699999988f ? x87(slope) : slope > 1e-5f ? 1 : slope < -1e-5f ? -1 : 0;
    const x87 speed = part * length;
    to->x = speed * r->direction.x, to->y = speed * r->direction.y, to->z = speed * r->direction.z;
}
void move_on_pole(MovingHero* h, float dt) {
    Movement* const m = h->movement.get();
    pole_velocity(h, dt, &m->velocity, &m->rail);
    m->speed = speed_xyz(m->velocity);
}
void turn_on_pole(MovingHero* h, float) {
    Matrix& axes = h->movement->axes;
    if (looks_up_or_down(axes.forward)) axes.up = cross(axes.forward, axes.right);
    else put(axes.up, kWorldUp);
    square_axes(&axes.right, &axes.up, &axes.forward);
}
} // namespace xmn::world
