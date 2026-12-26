// The step of Nightcrawler from one place to another: he flies there, invisible and untouchable.
#include "world/movement_tools.h"

namespace xmn::world {
using namespace moves;
namespace {
constexpr float kArrives = 0.400999993f, kShort = 0.00100000005f;
bool is_same(const Vec& a, const Vec& b) { return near_zero(float(a.x - x87(b.x))) && near_zero(float(a.y - x87(b.y))) && near_zero(float(a.z - x87(b.z))); }
void look_at_contacts(MovingHero* h) {
    clear_contacts(h);
    collect_contacts(h, h->call<addr>(59));
}
}
int start_teleport(MovingHero* h) {
    Movement* const m = h->movement.get();
    put(m->teleport.from, m->place);
    original::set_hero_flag_2(h, 0);
    h->flags &= ~4u;
    h->untouchable = 1;
    return 1;
}
void end_teleport(MovingHero* h, uint32_t) {
    const Movement& m = *h->movement;
    original::set_hero_flag_2(h, 1);
    h->flags |= 4;
    h->untouchable = 0;
    Local<Vec> place;
    *place = {m.place.x, m.place.y, m.place.z, 0};
    original::set_place_of_body(h->call<addr>(59), &*place);
    Local<original::PointCollector> support;
    support->proxy = h->call<addr>(59);
    support->table = original::kPointCollectorTable;
    support->early_out = 3.40282347e+38f;
    support->items = to_ptr(support->own);
    support->room = 0x80000008;
    original::collect_support(h->call<addr>(59), &*support);
    look_at_contacts(h);
    if (!(support->room & 0x80000000)) original::release_physics(support->items.value, (support->room & 0x3fffffff) * sizeof(original::PlaneOfProxy));
}
int is_teleporting(MovingHero* h) { return h->movement->state == Move::Teleport; }
int aim_teleport(MovingHero* h, const Vec* way, float distance) {
    constexpr uint32_t kAiming = 1;                        // while the plane is made
    if (distance <= kShort || is_nowhere(*way)) return 0;
    Movement* const m = h->movement.get();
    Teleport& t = m->teleport;
    t.flags |= kAiming;
    put(t.direction, *way);
    original::aimed_distance() = distance;
    t.to.x = distance * x87(way->x), t.to.y = distance * x87(way->y), t.to.z = distance * x87(way->z);
    t.to.x = m->place.x + x87(t.to.x), t.to.y = t.to.y + x87(m->place.y), t.to.z = t.to.z + x87(m->place.z);
    Local<Vec> back;
    *back = {-way->x, -way->y, -way->z, 0};
    original::construct_plane(&t.end, &t.to, &*back);
    t.flags &= ~kAiming;
    return original::plane_distance(&t.end, &m->place) > kArrives;
}
int teleport_quickly(MovingHero* h, const Vec* way, float distance, uint32_t aims) {
    Movement* const m = h->movement.get();
    if (!(distance > 1e-5f) || (aims && !aim_teleport(h, way, distance))) return 0;
    if (m->state != Move::Teleport) set_move(h, Move::Teleport);
    const x87 speed = original::quick_teleport_speed();
    m->velocity.x = speed * way->x, m->velocity.y = speed * way->y, m->velocity.z = speed * way->z;
    m->speed = speed;
    m->teleport.speed = original::quick_teleport_speed();
    Local<Vec> level;
    *level = {way->x, 0, way->z, 0};
    if (!is_nowhere(*level)) {
        Local<Matrix> looks;
        basis_along(&*looks, &*level);
        original::turn_hero(h, &*looks);
    }
    return 1;
}
int has_teleported(Movement* m) {
    const Teleport& t = m->teleport;
    if (m->state_time > 1e-5f && is_same(m->place, m->last_place)) return 1;
    if (original::plane_distance(&t.end, &m->place) <= kArrives) return 1;
    const Vec& v = m->velocity;
    if (!(dot_zyx(v, t.direction) > 1e-5f)) return 1;
    const x87 most = original::teleport_speed_limit();
    return most * most > squared_xyz(v.x, v.y, v.z);
}
void go_by_teleport(MovingHero* h, float dt) {
    Movement* const m = h->movement.get();
    const Teleport& t = m->teleport;
    Vec& v = m->velocity;
    const x87 rest = original::plane_distance(&t.end, &m->place) - 0.400000006f;
    const float distance = rest;
    if (rest <= kShort) {
        put(v, original::nowhere());
        m->speed = 0;
    } else {
        put(m->last_place, m->place);
        const x87 after = distance - dt * x87(t.speed);
        const x87 speed = after < -1e-5f ? distance / x87(dt) : x87(t.speed); // the last step ends there
        v.x = speed * t.direction.x, v.y = speed * t.direction.y, v.z = speed * t.direction.z;
        m->speed = speed;
    }
    look_at_contacts(h);
    const float z = dt * x87(v.z);
    const x87 x = dt * x87(v.x), y = dt * x87(v.y);
    m->place.x = x + m->place.x, m->place.y = y + m->place.y, m->place.z = z + x87(m->place.z);
}
} // namespace xmn::world
