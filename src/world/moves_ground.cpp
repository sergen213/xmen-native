// Walking, jumping off, and the states in which an animation or a fight moves a hero.
#include "world/root_motion.h"
#include "world/animation_names.h"
#include "world/character_proxy.h"
#include "world/movement_tools.h"

namespace xmn::world {
using namespace moves;
namespace {
enum Who : uint32_t { Wolverine = 0, Nightcrawler = 2 };
constexpr float kRunsFrom = 0.550000012f;                  // of the stick
bool comes_from_air(Move m) { return m == Move::Fall || m == Move::Jump || m == Move::JumpAfterGrind; }
void stand_upright(Movement* m) {
    Vec& ahead = m->axes.forward;
    across(&ahead, &kDownwards, &ahead);
    put(m->axes.up, kDownwards);
    Movement::face(m, &ahead);
}
void add_push(Movement* m) {
    Vec& v = m->velocity;
    v.x = v.x + x87(m->push.x), v.y = v.y + x87(m->push.y), v.z = v.z + x87(m->push.z);
}
void count_slide_time(Movement* m, float dt) {
    if (m->contacts.any) m->slide_time = 0;
    else m->slide_time = dt + x87(m->slide_time);
}
struct Gravity { float x, y, z; };
Gravity gravity(float dt) {
    const x87 by = original::hero_fall() * x87(dt);
    return {float(0 * by), float(by), float(0 * by)};
}
// The speed that the player asks for. `base`: of the gait.
float wanted_speed(MovingHero* h, float stick, x87 base) {
    const Movement& m = *h->movement;
    if (h->who == Nightcrawler) {
        const Stick& s = *h->commands;
        float part = stick;
        if (!s.command && s.action == 4 && !(stick < 0.5f)) part = 0.5f;
        return part * x87(original::hero_setting(original::kRunSpeed, original::index_of_hero(h)));
    }
    if (h->who != Wolverine) return stick * base;
    const float slow = original::slow_stick();
    const x87 part = stick > 1 ? x87(1) : x87(stick);
    if (m.gait > Movement::Stops) return 0;
    if (m.gait == Movement::Runs) {
        const x87 least = h->fury ? original::run_in_fury() : original::run_least();
        const x87 more = h->fury ? x87(0) : original::run_most() - least;
        return (part - slow) / (1 - x87(slow)) * more + least;
    }
    const x87 least = original::walk_least(), more = original::walk_most() - least;
    return part / slow * more + least;
}
x87 speed_of_gait(MovingHero* h) {
    const Movement& m = *h->movement;
    const auto of = [&](auto which) { return x87(original::hero_setting(which, original::index_of_hero(h))); };
    if (m.state == Move::Strafe) return of(original::kStrafeSpeed);
    switch (m.gait) {
    case Movement::Walks: return of(original::kWalkSpeed);
    case Movement::Jogs: return of(original::kJogSpeed);
    case Movement::Runs: return of(original::kRunSpeed);
    case Movement::Stops: return 0;
    default: return 1;
    }
}
// The animation moves him; its direction is turned to where he goes.
void follow_animation(MovingHero* h) {
    Movement* const m = h->movement.get();
    const Vec& moves = h->root_motion->way;
    float speed = speed_xyz(moves);
    if (near_zero(speed)) {
        m->wish = {};
        put(m->velocity, m->wish);
        return;
    }
    const Vec& from = is_small(speed_xyz(m->wish)) ? m->axes.forward : m->wish;
    Vec way{from.x, from.y, from.z, 0};
    const x87 length = root(squared_xyz(way.x, way.y, way.z));
    x87 z;
    if (length <= 0) {
        normalize(way, length);
        z = way.z;
    } else {
        const x87 factor = 1 / length;
        way.x = factor * from.x, way.y = factor * from.y;
        z = factor * from.z;
    }
    const x87 signed_speed = z * moves.z + way.y * x87(moves.y) + way.x * x87(moves.x) < 0 ? -x87(speed) : x87(speed);
    m->velocity.x = way.x * signed_speed;
    m->velocity.y = way.y * signed_speed;
    m->velocity.z = z * signed_speed;
}
void walk_by_stick(MovingHero* h, const Vec& way, float stick, x87 base, float dt) {
    Movement* const m = h->movement.get();
    if (h->blows->running || m->state == Move::Strafe || m->state == Move::StandNoControl) {
        m->wish = {};
        return;
    }
    const float wanted = wanted_speed(h, stick, base);
    Vec& v = m->velocity;
    const x87 along = dot_zyx(way, v);
    const float now = along > 1e-5f ? float(along) : 0;
    const x87 faster = dt * x87(original::hero_setting(original::kGroundAcceleration, original::index_of_hero(h))) + now;
    const x87 speed = faster > wanted ? x87(wanted) : faster;
    v.x = way.x * speed, v.y = way.y * speed, v.z = way.z * speed;
    put(m->wish, v);
}
void change_gait(MovingHero* h) {
    Movement* const m = h->movement.get();
    if ((m->state != Move::Walk && m->state != Move::WalkRootAnim) || h->blows->running) return;
    switch (h->commands->action) {
    case 1: case 8: m->gait = Movement::Walks; break;
    case 2: case 7: m->gait = Movement::Jogs; break;
    case 3: case 5: case 6: m->gait = Movement::Runs; break;
    default: break;
    }
}
void fall_on_ground(MovingHero* h, float dt) {
    constexpr uint32_t kSlope = 2;
    Movement* const m = h->movement.get();
    Vec& v = m->velocity;
    Gravity g = gravity(dt);
    if (m->contacts.ground != kSlope) {
        const x87 x = g.x + x87(m->slide.x);
        m->slide.x = x;
        m->slide.y = g.y + x87(m->slide.y);
        m->slide.z = g.z + x87(m->slide.z);
        v.x = x + v.x, v.y = v.y + x87(m->slide.y), v.z = v.z + x87(m->slide.z);
        return;
    }
    if (const float speed = speed_xyz(v); !near_zero(speed)) { // along the slope, as fast as before
        const x87 factor = 1 / x87(speed);
        v.x = factor * v.x, v.y = factor * v.y, v.z = factor * v.z;
        const Vec normal = m->contacts.ground_normal;
        across(&v, &normal, &v);
        v.x = speed * x87(v.x), v.y = speed * x87(v.y), v.z = speed * x87(v.z);
    }
    m->slide = {};
    const x87 part = original::hero_setting(original::kGravityOnGround, original::index_of_hero(h));
    const x87 x = g.x * part;
    g.y = part * g.y, g.z = g.z * part;
    v.x = x + v.x, v.y = g.y + x87(v.y), v.z = g.z + x87(v.z);
}
}
int start_walk(MovingHero* h) {
    Movement* const m = h->movement.get();
    m->gait = Movement::Walks;
    m->slide_time = 0;
    Vec way{-h->commands->x, 0, -h->commands->y, 0};
    const float stick = root(way.z * x87(way.z) + way.x * x87(way.x));
    const Move before = m->previous_state;
    if (m->state <= Move::WalkRootAnim) {
        if (!comes_from_air(before) && before != Move::JumpAfterRun) m->gait = stick > kRunsFrom ? Movement::Runs : Movement::Walks;
    } else if (m->state == Move::Stand) m->landed = comes_from_air(before) || before == Move::JumpAfterRun;
    m->walks = 0;
    m->cleared_044 = m->cleared_080 = m->cleared_084 = 0;
    m->starts_at_999 = 999;
    m->slide = m->cleared_020 = m->push = {};
    Vec& ahead = m->axes.forward;
    across(&ahead, &kDownwards, &ahead);
    if (is_small(root(squared_xyz(ahead.x, ahead.y, ahead.z)))) {
        if (near_zero(stick)) put(ahead, {0, 0, 1, 0});
        else {
            const x87 factor = 1 / x87(stick);
            ahead.x = way.x * factor, ahead.y = 0 * factor, ahead.z = way.z * factor;
        }
    }
    Movement::face(m, &ahead);
    return 1;
}
void end_walk(MovingHero* h) { set_animation_speed(h, 1); }
void walk(MovingHero* h, float dt) {
    constexpr uint8_t kMovedByAnimation = 15;              // action
    Movement* const m = h->movement.get();
    stand_upright(m);
    Vec way;
    across(&way, &kDownwards, &m->wish);
    const float stick = root(way.z * x87(way.z) + way.y * x87(way.y) + way.x * x87(way.x));
    if (!near_zero(stick)) scale(way, 1 / x87(stick));
    if (!h->blows->running && m->state != Move::Strafe && !near_zero(stick)) {
        const float part = stick < 1 ? stick > 0 ? stick : 0 : 1;
        const float most = part * x87(original::hero_setting(original::kGroundTurnSpeed, original::index_of_hero(h))) * dt;
        turn_to(m, way, dot_zyx(way, m->axes.forward), most);
    }
    m->turn_down = 0;
    m->walks = 0;
    change_gait(h);
    const x87 base = speed_of_gait(h);
    if (m->state == Move::WalkRootAnim || h->commands->action == kMovedByAnimation) follow_animation(h);
    else walk_by_stick(h, way, stick, base, dt);
    if (!near_zero(m->wish.x) || !near_zero(m->wish.y) || !near_zero(m->wish.z)) m->walks = 1;
    count_slide_time(m, dt);
    add_push(m);
    Vec &v = m->velocity, &last = m->last_velocity;
    if (!is_small(root(squared_xyz(last.x, last.y, last.z)))) { // half of the fall of the last step goes on
        last.x = last.z = 0;
        last.y = last.y * x87(0.5f);
        v.y = v.y + x87(last.y);
        v.z = v.z + x87(last.z);
    }
    fall_on_ground(h, dt);
    m->speed = speed_xyz(v);
    put(last, v);
}
void follow_ground(MovingHero* h) {
    Movement* const m = h->movement.get();
    const Vec& n = m->ground_normal;
    const Vec& from = near_zero(n.x) && near_zero(n.y) && near_zero(n.z) ? kDownwards : n;
    put(m->axes.up, {-from.x, -from.y, -from.z, 0});
    square_axes(&m->axes.forward, &m->axes.right, &m->axes.up);
}
void stop_with_blend(MovingHero* h) {
    if (!h->blows->running) play_animation_of_kind(h, 5, 0.100000001f, 1, 0, 0, 0xcc2d324);
}
void start_jump(MovingHero* h) {
    Movement* const m = h->movement.get();
    Vec& v = m->velocity;
    const x87 speed = -x87(original::hero_setting(original::kJumpSpeed, original::index_of_hero(h)));
    const x87 x = speed * m->axes.up.x;
    const float y = speed * m->axes.up.y, z = speed * m->axes.up.z;
    v.y = 0;
    v.x = x + v.x, v.y = y + x87(v.y), v.z = z + x87(v.z);
}
int may_step(MovingHero* h, float distance) {
    const Contacts& c = h->movement->contacts;
    return !c.touches_20 && !c.any && !CharacterProxy::ground_lies_below(guest::ptr<CharacterProxy>(h->call<addr>(59)), distance);
}
void clear_push_of(MovingHero* h) { h->movement->push = {}; }
int stands_on_floor(MovingHero* h) { return int(h->movement->contacts.on_floor); }
int clear_throwback(MovingHero* h) {
    h->movement->throwback = {};
    return 1;
}
void move_in_fight(MovingHero* h, float dt) {
    Movement* const m = h->movement.get();
    stand_upright(m);
    const Gravity g = gravity(dt);
    Vec &v = m->velocity, &s = m->slide;
    if (original::hero_is_supported(h)) s = {};
    else {
        const x87 x = g.x + x87(s.x);
        s.x = x;
        s.y = g.y + x87(s.y);
        s.z = g.z + x87(s.z);
        v.x = x + v.x;
    }
    v.y = v.y + x87(s.y);
    v.z = v.z + x87(s.z);
    m->speed = speed_xyz(v);
    count_slide_time(m, dt);
    add_push(m);
    put(m->last_velocity, v);
}
void turn_without_gravity(MovingHero* h, float dt) {
    Matrix& axes = h->movement->axes;
    Vec v{0, 0, 1, 0};
    zge::rotate_y(engine(&v), engine(&v), angle_steps(original::zero_gravity_turn() * x87(h->commands->x) * dt * kStepsPerDegree));
    const x87 x = v.x, y = v.y, z = v.z;
    v.x = z * axes.forward.x + y * axes.up.x + x * axes.right.x;
    v.y = z * axes.forward.y + x * axes.right.y + y * axes.up.y;
    v.z = z * axes.forward.z + y * axes.up.z + x * axes.right.z;
    basis_along(&axes, &v);
}
void face_direction(MovingHero* h, const Vec* way) { Movement::face(h->movement.get(), way); }
} // namespace xmn::world
