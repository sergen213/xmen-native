#include "world/program.h"
#include "world/movement_tools.h"
#include "world/aiming.h"
#include "zge/entity.h"
#include <bit>
#include <cstring>

namespace xmn::world {
using namespace moves;
namespace {
enum Function : uint32_t { Start, End, Control, Accelerate, Go, After };
template <class... A> void run(Move state, Function f, A... args) {
    if (const addr at = original::movement_state(uint32_t(state), f)) port::Original<void(A...)>::call(at, port::Convention::Cdecl, args...);
}
}

// ---- the mover
void Movement::place_at(Movement* m, const Vec* place, const Matrix* axes) {
    if (place) m->place.x = place->x, m->place.y = place->y, m->place.z = place->z;
    if (axes) m->axes = *axes;
    m->velocity = m->last_velocity = {};
}
Movement* Movement::construct(Movement* m, addr) {
    m->teleport = {};
    m->flight = {};
    m->cleared_598 = 0;
    m->state = m->previous_state = Move::None;
    for (float& f : m->ones_410) f = 1;
    m->ground_normal = {};
    m->cleared_434 = m->cleared_438 = 0;
    m->axes = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
    m->place = m->velocity = m->last_place = m->last_velocity = {};
    m->turn_sideways = m->turn_down = m->cleared_3e8[0] = m->cleared_3e8[1] = 0;
    m->air_time = m->speed = 0;
    m->rail.first = m->rail.second = {};
    m->cleared_530 = 0;
    m->state_time = 0;
    m->starts_at_0_4 = 0.400000006f;
    std::memset(static_cast<void*>(&m->contacts), 0, sizeof m->contacts);
    m->turn_rate = 12;
    m->impulse = {};
    std::memset(static_cast<void*>(m), 0, 0xa0);
    return m;
}
void Movement::face_entity(Movement* m, void* entity, uint32_t level) {
    Vec there;
    if (const Vec* const p = port::virtual_call<const Vec*>(entity, 13)) put(there, *p);
    Local<Vec> way;
    way->x = there.x - x87(m->place.x), way->y = there.y - x87(m->place.y);
    const x87 z = there.z - x87(m->place.z);
    way->z = z;
    if (is_small(root(z * way->z + way->y * x87(way->y) + way->x * x87(way->x)))) return;
    if (level) level_basis(&m->axes, &*way);
    else basis_along(&m->axes, &*way);
}
void Movement::face(Movement* m, const Vec* direction) { basis_along(&m->axes, direction); }
x87 Movement::limit_speed(Movement* m, float most) {
    Vec& v = m->velocity;
    const float squared = squared_xyz(v.x, v.y, v.z);
    if (!(most * x87(most) < squared) || near_zero(squared)) return squared;
    normalize_xyz(v);
    v.x = most * x87(v.x), v.y = most * x87(v.y), v.z = most * x87(v.z);
    return most;
}
void Movement::set_axes(Movement* m, const Matrix* to) { m->axes = *to; }
void Movement::set_velocity(Movement* m, const Vec* v) { put(m->velocity, *v); }
void copy_stick_axes(MovingHero* h, Matrix* to) { *to = h->stick_axes; }
void set_flag_8(MovingHero* h, uint32_t on) { h->flags = (h->flags & ~8u) | (on << 3 & 8); }
void square_axes(Vec* right, Vec* up, Vec* forward) {
    *right = cross(*up, *forward);
    normalize_xyz(*right);
    *up = cross(*forward, *right);
    normalize(*up);
}

// ---- states
void set_move(MovingHero* h, Move state) {
    Movement* const m = h->movement.get();
    if (state == m->state) return;
    m->state_time = 0;
    run(m->state, End, h, state);
    m->previous_state = m->state;
    m->state = state;
    run(state, Start, h);
}
void end_move(MovingHero* h) { run(h->movement->state, End, h, ~0u); }
void step_move(MovingHero* h, float dt) {
    Movement* const m = h->movement.get();
    m->state_time = dt + x87(m->state_time);
    original::movement_step() = dt;
    run(m->state, Control, h, dt);
    run(m->state, Accelerate, h, dt);
    const x87 part = 1 / h->call<x87>(22);                 // by its mass
    const x87 x = part * m->impulse.x;
    m->impulse.x = x;
    m->impulse.y = part * m->impulse.y;
    m->impulse.z = part * m->impulse.z;
    m->velocity.x = x + m->velocity.x;
    m->velocity.y = m->velocity.y + x87(m->impulse.y);
    m->velocity.z = m->velocity.z + x87(m->impulse.z);
    m->impulse = {};
    run(m->state, Go, h, dt);
    run(m->state, After, h, dt);
    if (m->state != Move::GhostDebug && original::ghost_mode()) set_move(h, Move::GhostDebug);
    clear_contacts(h);
}
void measure_velocity(MovingHero* h, float dt) {
    Movement* const m = h->movement.get();
    const x87 x = m->place.x - x87(m->last_place.x), y = m->place.y - x87(m->last_place.y);
    const float z = m->place.z - x87(m->last_place.z);
    const x87 whole = 1 / x87(dt);
    const float part = whole;
    m->velocity.x = whole * x;
    m->velocity.y = y * part;
    m->velocity.z = z * x87(part);
    m->speed = speed_xyz(m->velocity);
}
void show_move(MovingHero* h, float dt, uint32_t smooth) {
    struct Level { uint8_t unknown_00[0xb0]; float bottom; uint32_t may_respawn; uint8_t kills_below; };
    Movement* const m = h->movement.get();
    h->call<void>(2, &m->place);
    Local<Matrix> to;
    *to = m->axes;
    to->position = {0, 0, 0, 1};
    auto* const entity = reinterpret_cast<zge::Entity*>(h);
    Local<zge::Quaternion> turn;
    if (smooth) {
        Local<Matrix> now;
        entity->matrix(engine(&*now));
        const x87 x0 = now->right.x - x87(to->right.x), y0 = now->right.y - x87(to->right.y), z0 = now->right.z - x87(to->right.z);
        const x87 x1 = now->up.x - x87(to->up.x), y1 = now->up.y - x87(to->up.y), z1 = now->up.z - x87(to->up.z);
        if (z1 * z1 + y1 * y1 + z0 * z0 + y0 * y0 + x1 * x1 + x0 * x0 > 0.00999999978f) {
            Local<zge::Quaternion> old;
            entity->turn(&*old);
            *turn = zge::quaternion_of(*engine(&*to));
            zge::turn_part(&*turn, &*old, &*turn, dt * x87(m->turn_rate));
            h->call<void>(4, &*turn);
        }
    } else {
        *turn = zge::quaternion_of(*engine(&*to));
        h->call<void>(4, &*turn);
    }
    const auto& level = guest::ref<Level>(guest::ref<addr>(xmn::world::objects_of_mode() + 0xc));
    if (m->place.y > level.bottom && level.kills_below && level.may_respawn) original::respawn_hero(h, original::fell_out_of_level());
}

// ---- contacts
int ground_kind(const original::PlaneOfProxy* plane) {
    constexpr uint32_t kEnemies = 5;                       // layer
    const auto& place = guest::ref<original::BodyPlace>(plane->touched);
    if (!place.body() || (place.filter & 0xffff) == kEnemies) return 2;
    const float slope = plane->normal.z * kDownwards.z + (plane->normal.y * kDownwards.y + plane->normal.x * kDownwards.x);
    if (!near_zero(slope) && !(slope > 0)) return 2;
    return slope < 0.800000012f;
}
void clear_contacts(MovingHero* h) {
    Contacts& c = h->movement->contacts;
    c.touches_20 = c.touches_1c = c.touches_18 = 0;
    c.entity = 0;
}
void collect_contacts(MovingHero* h, addr proxy) {
    Contacts& c = h->movement->contacts;
    c.entity = c.floor = c.wall = 0;
    c.at_wall = c.on_floor = c.any = c.has_normal = 0;
    c.normal = {};
    int32_t count = 0;
    for (int32_t i = 0, planes = original::plane_count(proxy); i < planes; ++i) {
        const original::PlaneOfProxy& plane = original::planes_of_proxy(proxy)[i];
        const auto& place = guest::ref<original::BodyPlace>(plane.touched);
        if (!c.entity) c.entity = guest::to_guest(entity_of_place(plane.touched));
        const int kind = ground_kind(&plane);
        const uint32_t floor = kind == 0, wall = kind == 1;
        if (wall && place.body() && original::body_is_fixed(place.body())) {
            for (uint32_t k = 0; k < 4; ++k) c.normal[k] = c.normal[k] + (&plane.normal.x)[k];
            ++count;
        }
        c.at_wall |= wall;
        c.on_floor |= floor;
        c.any |= wall | floor;
        if (!c.floor && floor) c.floor_part = plane.part, c.floor = place.shape;
        if (!c.wall && wall) c.wall_part = plane.part, c.wall = place.shape;
    }
    if (!c.wall) c.wall = h->call<addr>(58), c.wall_part = 0;
    if (count <= 0) return;
    const auto scale_all = [&](float by) { for (uint32_t k = 0; k < 4; ++k) c.normal[k] = by * c.normal[k]; };
    scale_all(1 / x87(count));
    const float squared = c.normal.z * c.normal.z + (c.normal.y * c.normal.y + c.normal.x * c.normal.x);
    const float length = root(squared);
    c.has_normal = !near_zero(length);
    if (c.has_normal) scale_all(1 / x87(length));
}

// ---- in the air
namespace {
// What the stick asks for, in the world. As it stays on the stack of the coprocessor.
struct Way { x87 x, y, z; };
Way stick_direction(MovingHero* h) {
    const Stick& stick = *h->commands;
    const float ahead = -stick.y;
    Local<Matrix> axes;
    copy_stick_axes(h, &*axes);
    const auto part = [&](float right, float up, float forward) { return forward * x87(ahead) + right * x87(stick.x) + up * x87(0); };
    return {part(axes->right.x, axes->up.x, axes->forward.x), part(axes->right.y, axes->up.y, axes->forward.y), part(axes->right.z, axes->up.z, axes->forward.z)};
}
float wanted_speed(MovingHero* h, float stick) { return setting(h, stick > 0.550000012f ? original::kRunSpeed : original::kWalkSpeed); }
// Braking takes twice as long.
Vec change_of_speed(MovingHero* h, x87 x, float z, const Vec& now, float dt) {
    Vec change{float(x - now.x), 0, float(z - x87(now.z)), 0};
    const x87 along = change.z * x87(now.z) + change.x * x87(now.x) + now.y * x87(0);
    x87 most = dt * x87(setting(h, original::kAirAcceleration));
    if (along < -1e-5f) most = most * 0.5f;
    const x87 length = root(change.z * x87(change.z) + change.x * x87(change.x));
    if (length > most) {
        const x87 part = most / length;
        change.x = change.x * part, change.y = 0 * part, change.z = change.z * part;
    }
    return change;
}
void add(Vec& to, const Vec& v) { to.x = v.x + x87(to.x), to.y = v.y + x87(to.y), to.z = v.z + x87(to.z); }
void fall(MovingHero* h, float dt) {
    Movement* const m = h->movement.get();
    if (m->state != Move::WallJumpHang) m->velocity.y = setting(h, original::kHeroGravity) * x87(m->gravity) * dt + m->velocity.y;
}
void limit_to_top_speed(Movement* m) {
    if (m->speed > original::top_speed()) {
        normalize_xyz(m->velocity);
        const x87 top = original::top_speed();
        m->velocity.x = top * m->velocity.x, m->velocity.y = top * m->velocity.y, m->velocity.z = top * m->velocity.z;
        m->speed = speed_xyz(m->velocity);
    }
    put(m->last_velocity, m->velocity);
}
// Jumps from wall to wall: away from the wall, or along it if he came at a flat angle.
void turn_off_wall(MovingHero* h) {
    Movement* const m = h->movement.get();
    Local<Vec> way;
    across(&*way, &m->axes.up, &m->velocity);
    const float slope = m->velocity.z * x87(m->wall_normal.z) + m->velocity.y * x87(m->wall_normal.y) + m->wall_normal.x * x87(m->velocity.x);
    const float most = setting(h, original::kWallTapCutoff);
    m->wall_tap = absolute(slope) > most || is_small(root(way->z * x87(way->z) + way->y * x87(way->y) + way->x * x87(way->x)));
    m->velocity = {};
    Local<Matrix> to;
    if (m->wall_tap) basis_along(&*to, &m->wall_normal);
    else {
        const Vec& ahead = m->axes.forward;
        across(&*way, &m->wall_normal, &ahead);            // the direction, mirrored at the wall
        const float x = -(ahead.x - x87(way->x)), z = ahead.z - x87(way->z);
        const x87 y = -(ahead.y - x87(way->y));
        way->x = x + x87(way->x);
        way->y = y + way->y;
        const x87 last = -x87(z) + way->z;
        way->z = last;
        normalize(*way, root(last * way->z + way->y * x87(way->y) + way->x * x87(way->x)));
        basis_along(&*to, &*way);
    }
    to->up.x = -to->up.x, to->up.y = -to->up.y, to->up.z = -to->up.z;
    Movement::set_axes(m, &*to);
    // The place and the fourth number of the direction ahead are never set.
    port::garbage(&m->axes.forward.w, 4);
    port::garbage(&m->axes.position, sizeof(Vec));
}
}
int start_air(MovingHero* h) {
    Movement* const m = h->movement.get();
    m->air_time = 0;
    switch (m->state) {
    case Move::Jump: case Move::JumpAfterGrind: case Move::JumpAfterRun: start_jump(h); break;
    case Move::FallSideControl: put(m->line, m->axes.right); break;
    case Move::WallJumpHang: turn_off_wall(h); break;
    case Move::WallJumpLand: m->velocity = {}; break;
    default: break;
    }
    m->cleared_0b0 = 0;
    m->gravity = 1;
    m->faces_place = m->moves_to_place = 0;
    return 1;
}
// Turns the three axes about `axis`, which may be one of them. The turn is computed with the up axis the other way round.
void turn_axes_about(Matrix* m, const Vec* axis, float degrees) {
    constexpr float kStepsPerDegree = 182.044449f;         // of an angle; a full turn has 65536
    const zge::Matrix flipped{{{m->right.x, m->right.y, m->right.z, 0}, {-m->up.x, -m->up.y, -m->up.z, 0},
                               {m->forward.x, m->forward.y, m->forward.z, 0}, {0, 0, 0, 1}}};
    const zge::Quaternion of_axes = zge::quaternion_of(flipped);
    const auto angle = int16_t(zge::whole_towards_zero(degrees * x87(kStepsPerDegree)));
    const zge::Quaternion turned = zge::multiply(zge::quaternion_around(std::bit_cast<zge::Vector>(*axis), angle), of_axes);
    set_axes(m, std::bit_cast<Vec>(turned));
    m->up.x = -m->up.x, m->up.y = -m->up.y, m->up.z = -m->up.z;
}
void turn_in_air(MovingHero* h, float dt) {
    Movement* const m = h->movement.get();
    m->air_time = dt + x87(m->air_time);
    m->rail.first = m->rail.second = {};
    Matrix& axes = m->axes;
    if (m->turn_down != 0) {
        Local<Vec> axis;
        *axis = {-axes.up.x, -axes.up.y, -axes.up.z, 0};
        turn_axes_about(&axes, &*axis, float(dt * x87(m->turn_down)));
    }
    if (m->turn_sideways != 0) turn_axes_about(&axes, &axes.right, float(-(dt * x87(m->turn_sideways))));
    if (axes.forward.x != 0 || axes.forward.y != 0 || axes.forward.z != 0) return;
    put(axes.up, kDownwards);
    axes.forward.x = 1, axes.forward.y = 0, axes.forward.z = 0;
    square_axes(&axes.right, &axes.up, &axes.forward);
}
void move_in_air(MovingHero* h, float dt) {
    Movement* const m = h->movement.get();
    Vec& v = m->velocity;
    const bool no_control = m->state == Move::FallNoControl || m->state == Move::Dive;
    Vec way;
    float length = 0;
    if (!no_control) {
        const Way w = stick_direction(h);
        way = {float(w.x), float(w.y), float(w.z), 0};
        length = root(way.x * x87(way.x) + way.z * x87(way.z) + way.y * x87(way.y));
        if (!near_zero(length)) scale(way, 1 / x87(length));
    }
    if (m->faces_place) {
        Local<Vec> to;
        *to = {float(m->wanted_place.x - x87(m->place.x)), 0, float(m->wanted_place.z - x87(m->place.z)), 0};
        Movement::face(m, &*to);
        m->faces_place = 0;
    } else if (!no_control && !near_zero(length)) {
        Local<Vec> to;
        *to = way;
        original::remember_direction(h, &*to);
        const float part = length < 1 ? length > 0 ? length : 0 : 1;
        const float most = part * x87(setting(h, original::kAirTurnSpeed)) * dt;
        turn_to(m, way, dot_zyx(way, m->axes.forward), most);
    }
    if (!no_control) {
        x87 x = 0;
        float z = 0;
        if (!near_zero(length)) {
            const x87 wanted = length * x87(wanted_speed(h, length));
            const float speed = wanted;
            x = wanted * way.x;
            z = way.z * x87(speed);
            if (h->who) {                                  // all but Wolverine lose at once what they do not ask for
                x87 along = dot_zyx(way, v);
                if (!(along > 1e-5f) && m->state != Move::WallJump) along = 0;
                v.x = way.x * along;
                v.z = way.z * along;
            }
        }
        add(v, change_of_speed(h, x, z, v, dt));
    }
    fall(h, dt);
    m->speed = root(v.z * x87(v.z) + v.x * x87(v.x) + v.y * x87(v.y));
    if (m->moves_to_place) {                               // keeps its speed but goes to that place
        const float up = v.y;
        m->moves_to_place = 0;
        v.y = 0;
        if (const float speed = speed_xyz(v); !near_zero(speed)) {
            const float x = m->wanted_place.x - x87(m->place.x);
            const x87 ahead = m->wanted_place.z - x87(m->place.z);
            const float z = ahead;
            if (const float distance = root(ahead * z + x * x87(x)); !near_zero(distance)) {
                const x87 part = speed / x87(distance);
                v.x = x * part, v.y = 0 * part, v.z = z * part;
            }
        }
        v.y = up;
    }
    limit_to_top_speed(m);
}
void move_along_line(MovingHero* h, float dt) {
    Movement* const m = h->movement.get();
    Vec& v = m->velocity;
    const Vec& line = m->line;
    const Way w = stick_direction(h);
    const x87 k = w.z * line.z + w.y * line.y + w.x * line.x;
    Vec way{float(k * line.x), float(k * line.y), 0, 0};
    const x87 last = k * line.z;
    way.z = last;
    const float length = root(last * way.z + way.y * x87(way.y) + way.x * x87(way.x));
    const x87 moves = v.z * x87(line.z) + v.y * x87(line.y) + line.x * x87(v.x);
    Vec now = scaled(line, moves);
    x87 x = 0;
    float z = 0;
    if (!near_zero(length)) {
        scale(way, 1 / x87(length));
        const x87 wanted = length * x87(wanted_speed(h, length));
        const float speed = wanted;
        x = wanted * way.x;
        z = way.z * x87(speed);
        x87 along = now.z * x87(way.z) + way.y * x87(now.y) + now.x * x87(way.x);
        if (!(along > 1e-5f)) along = 0;
        now.x = way.x * along;
        now.z = way.z * along;
    }
    add(v, change_of_speed(h, x, z, now, dt));
    fall(h, dt);
    m->speed = root(v.z * x87(v.z) + v.y * x87(v.y) + v.x * x87(v.x));
    limit_to_top_speed(m);
}
void look_along_line(MovingHero* h, float dt) {
    Movement* const m = h->movement.get();
    Vec way{m->velocity.x, 0, m->velocity.z, 0};
    const float length = root(way.x * x87(way.x) + way.z * x87(way.z));
    if (near_zero(length)) return;
    scale(way, 1 / x87(length));
    const float most = dt * x87(setting(h, original::kAirTurnSpeed));
    turn_to(m, way, dot_zyx(way, m->axes.forward), most);
}
int start_slide(MovingHero* h) {
    h->movement->slide = {};
    return 1;
}
void slide(MovingHero* h, float dt) {
    Movement* const m = h->movement.get();
    Local<Vec> down;
    *down = kDownwards;
    across(&m->axes.forward, &*down, &m->axes.forward);
    put(m->axes.up, kDownwards);
    Movement::face(m, &m->axes.forward);
    const x87 gravity = dt * x87(setting(h, original::kHeroGravity));
    const float x = 0 * gravity, y = gravity, z = 0 * gravity;
    x87 falls = 0;
    Vec& s = m->slide;
    if (!m->contacts.touches_18 && !m->contacts.on_floor) {
        falls = x + x87(s.x);
        s.x = falls;
        s.y = y + x87(s.y);
        s.z = z + x87(s.z);
    } else s = {};
    Vec& v = m->velocity;
    v.x = falls + v.x, v.y = v.y + x87(s.y), v.z = v.z + x87(s.z);
    m->speed = speed_xyz(v);
    if (m->contacts.any) m->slide_time = 0;
    else m->slide_time = dt + x87(m->slide_time);
    v.x = v.x + x87(m->push.x), v.y = v.y + x87(m->push.y), v.z = v.z + x87(m->push.z);
    put(m->last_velocity, v);
}
} // namespace xmn::world
