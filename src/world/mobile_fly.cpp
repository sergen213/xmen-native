// The flight of a mobile thing that follows no path, chases nobody and does not drift: it steers to its destination, looks ahead for walls and
// leans into its turns. And the other methods of its table that the missions of our autopilot do not call.
#include "effects/lines.h"
#include "world/aiming.h"
#include "world/character_proxy.h"
#include "world/mobile.h"
#include "world/movement_tools.h"
#include "world/original.h"
#include "world/physics_original.h"
#include "zge/math.h"
#include "zge/physics_world.h"

namespace xmn::world {
namespace {
namespace old = original;
using old::PointCollector, old::PlaneOfProxy;
constexpr addr kAllPointsTable = 0x7ab534;         // hkAllCdPointCollector
void begin_all_points(PointCollector* c) {
    c->table = kAllPointsTable;
    c->early_out = 3.40282347e+38f;
    c->items = to_ptr(c->own);
    c->count = 0;
    c->room = 0x80000008;
}
// Everything that the shape of the thing meets on the straight way from `from` over `way`, the nearest first. The collector has to be ended.
void cast_along(const Mobile* m, const Vec& from, const Vec& way, PointCollector* found) {
    constexpr float kTolerance = 1.1920929e-07f;
    Local<old::CastInput> input;
    input->to = {way.x + from.x, way.y + from.y, way.z + from.z, 0};
    input->most_overlap = kTolerance;
    input->start_distance = kTolerance;
    begin_all_points(found);
    old::cast_shape(zge::physics_world(), old::shape_place_of(m->phantom), &*input, found, 0);
    if (found->count > 0) old::sort_points(found);
}
// Turns `v` into the same way with the length 1; (1, 1, 1) of the engine when it has none.
void make_unit(Vec& v) { normalize(v, root(squared_xyz(v.x, v.y, v.z))); }
x87 within(x87 value, float most) { return value < x87(most) ? value : x87(most); }
x87 at_most(x87 change, float limit) {             // from -limit to limit
    const float least = -limit;
    return !(within(change, limit) > x87(least)) ? x87(least) : within(change, limit);
}
x87 clamp_unit(x87 v) { return !(v < 1) ? x87(1) : v > -1 ? v : x87(-1); }
// Each row of the turn times the three rows of the matrix, in all four numbers; its position moves with it.
void turn_by(const Matrix& turn, Matrix* m) {
    const Matrix was = *m;
    const auto row = [&](const Vec& r, const float* start) {
        float out[4];
        for (int k = 0; k < 4; ++k) {
            const float x = (&was.right.x)[k], y = (&was.up.x)[k], z = (&was.forward.x)[k];
            out[k] = start ? ((start[k] + r.x * x) + r.y * y) + r.z * z : (r.x * x + r.y * y) + r.z * z;
        }
        return Vec{out[0], out[1], out[2], out[3]};
    };
    m->right = row(turn.right, nullptr);
    m->up = row(turn.up, nullptr);
    m->forward = row(turn.forward, nullptr);
    m->position = row(turn.position, &was.position.x);
}
}

int Mobile::place_of_watched(addr watcher, Vec* to) { return guest::ptr<Mobile>(watcher - addr(offsetof(Mobile, watcher)))->call<int>(PlaceOf, to); }
void Mobile::delete_behavior(Mobile* m) {
    if (m->behavior) port::virtual_call<void>(guest::ptr(m->behavior), 4, 1u);
    m->behavior = 0;
}
Vec* Mobile::destination_of(Mobile* m, Vec* to) {
    moves::put(*to, m->destination);
    return to;
}
void Mobile::set_turn_speed(Mobile* m, float degrees) { m->turn_speed = !(degrees < 360.0f) ? 360.0f : degrees > 0 ? degrees : 0.0f; }
void Mobile::set_vision_angle(Mobile* m, float degrees) {
    const float clamped = !(degrees < 360.0f) ? 360.0f : degrees > 0 ? degrees : 0.0f;
    const int16_t steps = int16_t(zge::whole_towards_zero(clamped * x87(kStepsPerDegree)));
    m->sight_cosine = float(zge::float_cosine(float(x87(steps) * kRadiansPerStep)));
}
void Mobile::set_directors_model(Mobile* m, uint32_t model) {
    for (int32_t i = 0; i < m->definition->director_count; ++i)
        if (m->directors[i]) guest::ref<uint32_t>(m->directors[i] + 0x94) = model;
}
// cleared_5a8[0] is cleared when it is made and set by nothing that we know.
int Mobile::answers_to(Mobile* m, uint32_t what) { return !m->is_beaten() && what == m->cleared_5a8[0]; }
x87 Mobile::speed_to_stop_in(Mobile* m, float distance) {
    const x87 once = x87(distance) * m->definition->navigator.acceleration;
    const float twice = float(once + once);
    return root(x87(absolute(twice)));
}
x87 Mobile::wall_ahead(Mobile* m, const Vec* way) {
    Local<Vec> from;
    m->call<int>(PlaceOf, &*from);
    Local<PointCollector> found;
    cast_along(m, *from, *way, &*found);
    float distance = -1;
    const int32_t count = found->count;
    for (int32_t i = 0; i < count; ++i) {
        const PlaneOfProxy& hit = found->items.get()[i];
        const bool body = guest::ref<old::BodyPlace>(hit.touched).body() != 0;
        const bool entity = entity_of_place(hit.touched) != nullptr;
        if (!body && !entity) continue;
        // The fourth number of the normal is the part of the way up to the point.
        distance = float(root(squared_zyx(way->x, way->y, way->z)) * hit.normal.w);
        break;
    }
    end_collector(&*found);
    return distance;
}
int Mobile::place_of_body(Mobile* m, Vec* to) {
    if (!m->proxy) return 0;
    const Vec& place = *old::place_of_body(m->proxy);
    const Vec& offset = guest::ref<Vec>(m->proxy + 0xc0);
    to->x = place.x - offset.x, to->y = place.y - offset.y, to->z = place.z - offset.z;
    return 1;
}
int Mobile::velocity_of_body(Mobile* m, Vec* to) {
    moves::put(*to, *old::velocity_of_proxy(m->proxy));
    return 1;
}
// As it was when it was made.
void Mobile::revive(Mobile* m) {
    constexpr uint32_t kCreate = 0x4869685;        // name_hash("CREATE"): the effect of being made is not played again
    constexpr uint32_t kRestartSlot = 15;          // of an effect
    HealthPools* const pools = &m->pools;
    port::virtual_call<void>(pools, 3, m->definition->pools[0].now, 0);
    m->call<void>(MoveTo, &m->first_place);
    m->call<void>(SetDestination, &m->first_place);
    m->call<void>(SetAxes, &m->first_axes);
    m->call<int>(SetVelocity, &m->first_velocity);
    m->age = 0;
    for (int32_t i = 1; i < int32_t(HealthPools::kPools); ++i)
        if (m->definition->pools[i].used) {
            const HealthPool& p = m->definition->pools[i];
            HealthPools::set_pool(pools, uint32_t(i), p.most, p.now, p.change, p.health_change, uint32_t(p.inverted), uint32_t(p.clears), p.active_from);
        }
    m->call<void>(Enable, 1);
    m->falls = 0;
    m->always_moves = 0;
    m->avoids = 1;
    m->drag = 0;
    m->roll = m->pitch = 0;
    for (int32_t i = 0; i < m->definition->director_count; ++i)
        if (m->directors[i] && m->definition->directors[i].key != kCreate) port::virtual_call<void>(guest::ptr(m->directors[i]), kRestartSlot);
}

// ---- flight
void Mobile::fly(Mobile* m, float dt) {
    static const float kFar = 20, kAway = 10;
    Local<Vec> wanted;
    m->call<void>(Steer, dt, &*wanted);
    Vec& push = m->push;
    push.x = wanted->x + push.x, push.y = wanted->y + push.y, push.z = wanted->z + push.z;
    if (m->call<x87>(Distance) > x87(kFar) && m->avoids) {
        Local<Vec> away;
        m->call<void>(Avoid, dt, &*away);
        moves::scale(*away, x87(kAway));
        push.x = away->x + push.x, push.y = away->y + push.y, push.z = away->z + push.z;
    }
    const x87 most = m->acceleration;
    if (most * most < squared_xyz(push.x, push.y, push.z)) moves::scale(push, most / root(squared_xyz(push.x, push.y, push.z)));
    (void)m->call<x87>(Drag, dt);                  // what it says is not used here
    m->call<void>(Fall, dt);
    moves::scale(push, x87(dt));
    Vec& v = m->velocity;
    v.x = v.x + x87(push.x), v.y = v.y + x87(push.y), v.z = v.z + x87(push.z);
    m->speed = float(root(squared_xyz(v.x, v.y, v.z)));
    m->call<int>(SetVelocityOfBody, &v);
    // Hovering on one place it turns to what it is meant to face, and keeps its turn when there is nothing.
    if (near_zero(x87(v.x)) && near_zero(x87(v.z))) {
        if (!m->faced || !m->always_moves) return;
        Local<Vec> there;
        effects::read_place_of(guest::ptr(m->faced), reinterpret_cast<effects::Vector*>(&*there));
        Local<Vec> way;
        *way = {float(x87(there->x) - m->place.x), float(x87(there->y) - m->place.y), float(x87(there->z) - m->place.z), way->w};
        m->call<void>(Lean, &*way, dt);
    } else {
        m->call<void>(Lean, &v, dt);
    }
}
// The acceleration that turns the velocity to the destination, at cruise speed.
void Mobile::steer(Mobile* m, float, Vec* to) {
    Local<Vec> from;
    m->call<int>(PlaceOf, &*from);
    Local<Matrix> axes;
    m->call<int>(GetAxes, &*axes);
    Vec way{float(x87(m->destination.x) - from->x), float(x87(m->destination.y) - from->y), 0, 0};
    const x87 exact_z = x87(m->destination.z) - from->z;
    way.z = float(exact_z);
    const float length = float(root(exact_z * way.z + x87(way.y) * way.y + x87(way.x) * way.x));
    if (near_zero(x87(length))) moves::put(way, axes->forward);
    else moves::scale(way, x87(1) / length);
    if (near_zero(x87(length))) {
        *to = {};
        return;
    }
    const x87 cruise = m->cruise_speed;
    const x87 want_x = cruise * way.x;
    const float want_y = float(cruise * way.y), want_z = float(cruise * way.z);
    const Vec& v = m->velocity;
    to->x = float(want_x - v.x);
    to->y = float(x87(want_y) - v.y);
    const x87 change_z = x87(want_z) - v.z;
    to->z = float(change_z);
    const float most = m->definition->navigator.acceleration;
    const x87 squared = x87(to->x) * to->x + x87(to->y) * to->y + change_z * change_z;
    if (squared > x87(most) * most) {
        const x87 part = most / root(squared);
        to->x = float(part * to->x), to->y = float(part * to->y), to->z = float(part * to->z);
    }
}
// The acceleration that keeps it from the wall that a look ahead, a little to some side, meets.
void Mobile::avoid(Mobile* m, float, Vec* to) {
    *to = {};
    Local<Vec> from, moving;
    m->call<int>(PlaceOf, &*from);
    m->call<int>(VelocityOfBody, &*moving);
    const float squared = float(squared_zyx(moving->x, moving->y, moving->z));
    if (near_zero(x87(squared))) return;
    const float length = float(root(squared_zyx(moving->x, moving->y, moving->z)));
    Local<Vec> ahead;
    if (near_zero(x87(length))) moves::put(*ahead, old::straight_ahead());
    else {
        const x87 part = x87(1) / length;
        ahead->x = float(part * moving->x), ahead->y = float(part * moving->y), ahead->z = float(part * moving->z);
    }
    const auto& how = m->definition->navigator;
    const x87 reach = x87(length) * how.look_ahead_time;
    const float stored = float(reach);
    float range = stored;
    if (!((reach < x87(how.look_ahead_most) ? stored : how.look_ahead_most) > how.look_ahead_least)) range = how.look_ahead_least;
    else if (!(stored < how.look_ahead_most)) range = how.look_ahead_most;
    // A little to some side: first about the upright axis, then about the one across (the two names of the file are the other way round).
    const auto some_angle = [](float spread) { return int16_t(zge::whole_towards_zero(random_between(-spread, spread) * kStepsPerDegree)); };
    Local<Vec> look;
    const int16_t first = some_angle(how.avoid_pitch);
    zge::rotate_y(moves::engine(&*look), moves::engine(&*ahead), first);
    const int16_t second = some_angle(how.avoid_yaw);
    zge::rotate_x(moves::engine(&*look), moves::engine(&*look), second);
    // The farther to the side, the shorter: the cosine of the angle to the 16th.
    x87 weight = x87(ahead->z) * look->z + x87(ahead->y) * look->y + x87(ahead->x) * look->x;
    for (int i = 0; i < 4; ++i) weight = weight * weight;
    weight = weight * range;
    moves::scale(*look, weight);
    Local<PointCollector> found;
    cast_along(m, *from, *look, &*found);
    const uint32_t count = uint32_t(found->count);
    for (uint32_t i = 0; found->count > 0 && i < count; ++i) {
        const PlaneOfProxy& hit = found->items.get()[i];
        const bool body = guest::ref<old::BodyPlace>(hit.touched).body() != 0;
        void* const entity = entity_of_place(hit.touched);
        const bool wall = body && !entity;
        if (!wall && !(entity && old::cast<void>(entity, old::kDestructibleType) && old::cast<void>(entity, old::kCharacterType))) continue;
        // Away from what was hit: the part of its normal that is across the way.
        const Vec& n = hit.normal;
        const x87 along = x87(n.x) * ahead->x + x87(n.z) * ahead->z + x87(n.y) * ahead->y;
        const x87 part_x = x87(ahead->x) * along;
        const float part_y = float(x87(ahead->y) * along), part_z = float(x87(ahead->z) * along);
        const x87 x = x87(n.x) - part_x, y = x87(n.y) - part_y, z = x87(n.z) - part_z;
        const float stored_x = float(x);
        to->x = stored_x;
        to->y = float(y);
        to->z = float(z);
        if (near_zero(x87(float(z * z + y * y + x87(stored_x) * stored_x)))) break;
        make_unit(*to);
        moves::scale(*to, x87(how.acceleration));
        break;
    }
    end_collector(&*found);
}
// Its axes turn part of the way to where it flies, and it leans with how fast it turns.
void Mobile::lean(Mobile* m, const Vec* way, float dt) {
    static const float kQuickness = 3, kPerHalfTurn = 0.0055555556900799274f, kPerQuarterTurn = 0.011111111380159855f, kSteps = 16384;
    Local<Matrix> axes, now;
    level_basis(&*axes, way);
    level_basis(&*now, &m->axes.forward);
    Local<zge::Quaternion> to, from;
    *to = zge::quaternion_of(*moves::engine(&*axes));
    *from = zge::quaternion_of(*moves::engine(&*now));
    zge::turn_part(&*to, &*from, &*to, float(x87(dt) * kQuickness));
    {
        const Matrix turned = moves::axes_of_rotation(reinterpret_cast<const Vec&>(*to));
        moves::put(axes->right, turned.right);
        moves::put(axes->up, turned.up);
        moves::put(axes->forward, turned.forward);
    }
    const float cosine = float(x87(now->forward.z) * axes->forward.z + x87(now->forward.y) * axes->forward.y + x87(now->forward.x) * axes->forward.x);
    const float per_second = float(x87(1) / dt);
    const int32_t turned = int16_t(zge::angle_of_cosine(cosine));
    x87 rate = x87(turned) * kDegreesPerStep * per_second;
    if (x87(axes->forward.x) * now->right.x + x87(now->right.z) * axes->forward.z + x87(now->right.y) * axes->forward.y < 0) rate = rate * x87(-1.0f);
    const x87 roll = clamp_unit(rate * kPerHalfTurn) - m->roll;
    m->roll = float(at_most(roll, float(x87(dt) * m->definition->navigator.most_yaw)) + m->roll);
    Local<Vec> unit;
    *unit = *way;
    make_unit(*unit);
    const int32_t climbs = int16_t(zge::angle_of_cosine(unit->y));
    const float climb_degrees = float(x87(climbs) * kDegreesPerStep);
    const int32_t climbed = int16_t(zge::angle_of_cosine(m->axes.forward.y));
    const x87 pitch = clamp_unit((x87(climb_degrees) - x87(climbed) * kDegreesPerStep) * per_second * kPerQuarterTurn) - m->pitch;
    m->pitch = float(at_most(pitch, float(x87(dt) * m->definition->navigator.most_pitch)) + m->pitch);
    Local<Matrix> about_z, about_x;
    *about_z = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
    *about_x = *about_z;
    zge::turn_axes_z(moves::engine(&*about_z), moves::engine(&*about_z), int16_t(zge::whole_towards_zero(x87(m->roll) * kSteps)));
    zge::turn_axes_x(moves::engine(&*about_x), moves::engine(&*about_x), int16_t(zge::whole_towards_zero(x87(m->pitch) * kSteps)));
    turn_by(*about_x, &*axes);
    turn_by(*about_z, &*axes);
    m->call<void>(SetAxes, &*axes);
}
} // namespace xmn::world
