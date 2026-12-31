// Iceman slides through the air on his own ice.
#include "world/pads.h"
#include "world/movement_tools.h"
#include "world/aiming.h"
#include "core/c_library.h"

namespace xmn::world {
using namespace moves;
namespace {
namespace of = original::flight;
enum Action : uint32_t { Boost = 0x18, Brake = 0x1b };
bool is_flying(uint32_t state) { return state >= 0x20 && state <= 0x23; } // the states of his own behind the common ones
Flight& flight_of(MovingHero* h) { return h->movement->flight; }
x87 within_one(x87 v) { return v < 1 ? v > -1 ? v : x87(-1) : x87(1); }
x87 part_of(x87 v) { return v < 1 ? v > 0 ? v : x87(0) : x87(1); }
void remember_axes(Movement* m) { m->flight.last_axes = m->axes; }
bool presses(MovingHero* h, Action a) { return is_held(of::button_mask(h->commands.get(), a), h->commands->pad); }
// Fast when it grows, slower when it goes back.
void approach(float& now, float wanted, float attack, float decay, float dt, bool rate_first) {
    const float change = wanted - x87(now);
    const x87 rate = absolute(wanted) > absolute(now) ? attack : decay;
    now = within_one((rate_first ? rate * change : change * rate) * dt + now);
}
// How long he has pressed the button gives him more than the steady acceleration.
void boost(MovingHero* h, bool may) {
    Flight& f = flight_of(h);
    const bool pressed = presses(h, Boost);
    const bool did = f.boosts;
    if (!pressed) f.may_boost = 1;
    f.boosts = (did || f.may_boost) && pressed && may;
}
void share_bonus(Flight& f, float dt, x87& speed) {
    const x87 part = of::bonus_decay() * x87(f.bonus_left) * dt;
    f.bonus_left = f.bonus_left - part;
    speed = part + f.speed;
}
void resist(MovingHero* h, x87 speed, float dt) {
    constexpr float kGravity = 9.80000019f;
    Movement* const m = h->movement.get();
    Flight& f = m->flight;
    const float down = m->axes.forward.y;
    speed = (down > 0 ? of::gravity_down() : of::gravity_up()) * x87(down) * kGravity * dt + speed;
    f.speed = speed;
    speed = speed - speed * speed * of::air_resistance() * dt;
    f.speed = speed;
    const float squared = speed * speed;
    f.speed = f.speed - x87(absolute(f.yaw)) * squared * of::turn_drag() * dt;
}
void set_speed(Movement* m, x87 least) {
    Flight& f = m->flight;
    const float most = of::most_speed();
    x87 speed = f.speed < most ? f.speed : most;
    if (!(speed > least)) speed = least;
    f.speed = speed;
    m->speed = speed;
    const Vec& ahead = m->axes.forward;
    m->velocity.x = speed * ahead.x, m->velocity.y = speed * ahead.y, m->velocity.z = speed * ahead.z;
    x87 range = most - x87(of::least_speed());
    if (!(range > 0)) range = 0;
    f.part_of_speed = part_of((f.speed - x87(of::least_speed())) / range);
    range = of::most_animation_speed() - x87(of::least_animation_speed());
    if (!(range > 1)) range = 1;
    f.part_of_animation = part_of((f.speed - x87(of::least_animation_speed())) / range);
    put(f.place, m->place);
}
}
x87 curve(float low, float middle, float high, float at) {
    const x87 part = part_of(at);
    if (part < 0.5f) {
        const x87 half = (middle - x87(low)) * part;
        return half + half + low;
    }
    const x87 half = (part - 0.5f) * (high - x87(middle));
    return half + half + middle;
}
void choose_rates(MovingHero* h, float) {
    Flight& f = flight_of(h);
    const float part = f.part_of_speed;
    f.pitch_rate = of::kPitch(part);
    f.yaw_rate = of::kYaw(part);
    f.pitch_attack = of::kPitchAttack(part);
    f.pitch_decay = of::kPitchDecay(part);
    f.yaw_attack = of::kYawAttack(part);
    f.yaw_decay = of::kYawDecay(part);
    const auto of_three = [&](addr first) { return curve(of::at(first), of::at(first + 0x18), of::at(first + 0x30), part); };
    f.acceleration = of_three(of::kAcceleration);
    f.bonus = of_three(of::kStartUp);
}

// ---- directions
void turn_away(MovingHero* h, float dt) {
    Movement* const m = h->movement.get();
    const x87 left = m->flight.free_time - x87(dt);
    m->flight.free_time = left;
    if (left > 0 || !h->has_hit) return;
    const Vec& ahead = m->axes.forward;
    const Vec& n = h->hit_normal;
    const x87 towards = dot_zyx(ahead, n);
    if (!(towards < 0)) return;
    const float part = part_of(-towards);
    Vec to;
    const float most = of::turn_away_rate() * x87(dt);
    if (near_zero(float(1 - x87(part)))) turn_towards(&to, &ahead, &m->axes.right, most);
    else {
        const float z = part * x87(n.z);
        const x87 x = part * x87(n.x), y = part * x87(n.y);
        to = {float(x + ahead.x), float(y + ahead.y), float(z + x87(ahead.z)), 0};
        turn_towards(&to, &ahead, &to, most);
    }
    basis_along(&m->axes, &to);
}
void avoid_walls(MovingHero* h, float dt) {
    enum Side : uint32_t { Ahead, Left, Right, Below };    // INFERENCE: which one is left
    Movement* const m = h->movement.get();
    Flight& f = m->flight;
    const Vec before = m->axes.forward;
    of::look_around(h, dt);
    // Turns as far as a point ahead of him is too near to that wall.
    const auto avoid = [&](Side side, float distance) {
        Local<Vec> place, normal;
        if (!of::read_aim(h, side, &*place, &*normal)) return false;
        const Vec& ahead = m->axes.forward;
        const x87 x = ahead.x * x87(10);
        const float y = ahead.y * x87(10), z = ahead.z * x87(10);
        const float there_z = z + x87(m->place.z);
        const float dx = x + m->place.x - place->x;
        const x87 dy = y + x87(m->place.y) - place->y, dz = there_z - x87(place->z);
        const x87 rest = distance - (normal->z * dz + normal->y * dy + dx * x87(normal->x));
        if (!(rest > 0)) return false;
        const x87 push = rest * dt * 20;
        const float up = normal->y * push, on = normal->z * push;
        const Vec to{float(normal->x * push + x), float(up + x87(y)), float(on + x87(z)), 0};
        basis_along(&m->axes, &to);
        return true;
    };
    const auto weaken = [&](float& v) { v = -x87(v) * dt * 8 + v; };
    if (avoid(Left, 1)) {
        if (f.yaw < 0) weaken(f.yaw);
        if (f.shown_yaw < 0) weaken(f.shown_yaw);
    }
    if (avoid(Right, 1)) {
        if (f.yaw > 0) weaken(f.yaw);
        if (f.shown_yaw > 0) weaken(f.shown_yaw);
    }
    avoid(Below, 2.5f);
    avoid(Ahead, 1);
    Vec to;
    turn_towards(&to, &before, &m->axes.forward, float(dt * x87(180)));
    basis_along(&m->axes, &to);
}
void limit_pitch(MovingHero* h, float) {
    Matrix& axes = h->movement->axes;
    const bool up = axes.forward.y < 0;
    const Vec pole{0, up ? 1.0f : -1.0f, 0, 0};
    Vec ahead{axes.forward.x, axes.forward.y, axes.forward.z, 0};
    turn_towards(&ahead, &pole, &ahead, float((up ? of::most_pitch_up() : of::most_pitch_down()) + x87(90)));
    basis_along(&axes, &ahead);
}
void stretch_stick(float* x, float* y) {
    if (near_zero(*x) && near_zero(*y)) return;
    float length = root(absolute(float(*y * x87(*y) + *x * x87(*x))));
    if (!(length < 1)) length = 1;
    const float longer = absolute(*x) > absolute(*y) ? *x : *y;
    const x87 factor = length / x87(absolute(longer));
    *x = within_one(factor * *x);
    *y = within_one(factor * *y);
}
void steer(MovingHero* h, float dt) {
    Movement* const m = h->movement.get();
    Flight& f = m->flight;
    float yaw = h->commands->x, pitch = h->commands->y;
    stretch_stick(&yaw, &pitch);
    pitch = of::signed_power(pitch, of::control_exponential());
    yaw = of::signed_power(yaw, of::control_exponential());
    if (of::stick_is_inverted()) pitch = pitch * x87(-1);
    approach(f.pitch, pitch, f.pitch_attack, f.pitch_decay, dt, true);
    approach(f.yaw, yaw, f.yaw_attack, f.yaw_decay, dt, true);
    zge::Matrix turn{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    zge::turn_axes_x(&turn, &turn, angle_steps(dt * x87(f.pitch_rate) * f.pitch * kStepsPerDegree));
    zge::turn_axes_y(&turn, &turn, angle_steps(dt * x87(f.yaw_rate) * f.yaw * kStepsPerDegree));
    const zge::Matrix old = *engine(&m->axes);
    zge::multiply(engine(&m->axes), turn, old);
    approach(f.shown_pitch, pitch, of::shown_pitch_attack(), of::shown_pitch_decay(), dt, false);
    approach(f.shown_yaw, yaw, of::shown_yaw_attack(), of::shown_yaw_decay(), dt, false);
}
void measure_turns(MovingHero* h, float dt) {
    const Movement& m = *h->movement;
    Flight& f = h->movement->flight;
    const Vec &ahead = m.axes.forward, &last = f.last_axes.forward;
    const auto degrees_down = [](float y) { return angle_steps(c_library::arc_sine(-x87(y)) * kStepsPerRadian) * x87(kDegreesPerStep); };
    const auto level_length = [](const Vec& v) { return v.z * x87(v.z) + v.x * x87(v.x) + v.y * x87(v.y); };
    Vec a{ahead.x, 0, ahead.z, 0}, b{last.x, 0, last.z, 0};
    if (near_zero(float(a.z * x87(a.z) + a.x * x87(a.x))) || near_zero(float(level_length(b)))) return;
    normalize(a, root(level_length(a)));
    normalize(b, root(level_length(b)));
    const float cosine = within_one(b.z * x87(a.z) + b.x * x87(a.x) + a.y * x87(b.y));
    const float per_second = 1 / x87(dt);
    x87 yaw = int16_t(zge::angle_of_cosine(cosine)) * x87(kDegreesPerStep) * per_second;
    if (dot_zyx(a, f.last_axes.right) < 0) yaw = yaw * -1;
    f.measured_yaw = yaw;
    f.angle = degrees_down(ahead.y);
    f.measured_pitch = (f.angle - degrees_down(last.y)) * per_second;
    f.part_of_yaw = near_zero(f.yaw_rate) ? x87(0) : within_one(f.measured_yaw / x87(f.yaw_rate));
    f.part_of_pitch = near_zero(f.pitch_rate) ? x87(0) : within_one(f.measured_pitch / x87(f.pitch_rate));
}

// ---- the state
int start_flight(MovingHero* h) {
    Movement* const m = h->movement.get();
    if (is_flying(uint32_t(m->previous_state))) return 1;
    Flight& f = m->flight;
    remember_axes(m);
    f.pitch = f.yaw = 0;
    f.pitch_rate = of::at(of::kPitch.low);
    f.yaw_rate = of::at(of::kYaw.low);
    f.pitch_attack = of::at(of::kPitchAttack.low);
    f.pitch_decay = of::at(of::kPitchDecay.low);
    f.yaw_attack = of::at(of::kYawAttack.low);
    f.yaw_decay = of::at(of::kYawDecay.low);
    f.part_of_speed = f.part_of_animation = f.shown_pitch = f.shown_yaw = 0;
    f.angle = f.measured_pitch = f.measured_yaw = 0;
    f.part_of_yaw = f.part_of_pitch = f.free_time = f.stall_time = 0;
    f.least_speed = of::least_speed();
    f.acceleration = f.bonus = f.bonus_left = 0;
    f.boosts = 0;
    f.may_boost = 1;
    put(f.place, m->place);
    f.speed = m->speed;
    of::switch_trail(h, 1);
    return 1;
}
void end_flight(MovingHero* h, uint32_t next) {
    if (is_flying(next)) return;
    of::switch_trail(h, 0);
    flight_of(h).boosts = 0;
}
void control_flight(MovingHero* h, float dt) {
    Movement* const m = h->movement.get();
    m->flight.stall_time = dt + x87(m->flight.stall_time);
    remember_axes(m);
    choose_rates(h, dt);
    turn_away(h, dt);
    steer(h, dt);
    avoid_walls(h, dt);
    limit_pitch(h, dt);
    measure_turns(h, dt);
}
void fly(MovingHero* h, float dt) {
    constexpr uint8_t kFlies = 4, kNoBrake = 5;            // command, action
    Movement* const m = h->movement.get();
    Flight& f = m->flight;
    const bool did = f.boosts, brakes = presses(h, Brake);
    boost(h, !brakes);
    const x87 held = of::time_held(h->commands.get(), Boost, 1);
    if (!did && f.boosts && !(held < of::bonus_timeout())) f.bonus_left = f.bonus + x87(f.bonus_left);
    if (f.boosts) {
        f.may_boost = 0;
        f.speed = dt * x87(f.acceleration) + f.speed;
    }
    x87 speed;
    share_bonus(f, dt, speed);
    f.speed = speed;
    if (brakes && f.speed > of::least_speed_braking() && h->commands->command == kFlies && h->commands->action != kNoBrake) f.speed = f.speed - of::brake() * x87(dt);
    resist(h, f.speed, dt);
    const x87 least = (brakes ? of::least_speed_braking() : of::least_speed());
    const x87 now = (least - f.least_speed) * dt * 5 + f.least_speed;
    f.least_speed = now;
    set_speed(m, now);
}

// ---- too slow: he falls
int start_stall(MovingHero* h) {
    constexpr uint32_t kStall = 0x23;
    if (uint32_t(h->movement->previous_state) != kStall) flight_of(h).stall_time = 0;
    return start_flight(h);
}
void fly_in_stall(MovingHero* h, float dt) {
    Flight& f = flight_of(h);
    const bool did = f.boosts;
    boost(h, true);
    if (!did && f.boosts) f.bonus_left = f.bonus + x87(f.bonus_left);
    if (f.boosts) {
        f.may_boost = 0;
        f.speed = dt * x87(f.acceleration) + f.speed;
    }
    x87 speed;
    share_bonus(f, dt, speed);
    f.speed = speed;
    resist(h, speed, dt);
    f.least_speed = of::least_speed_braking() < of::least_speed() ? of::least_speed_braking() : of::least_speed();
    set_speed(h->movement.get(), f.least_speed);
}
void fall_in_stall(MovingHero* h, float dt) {
    Movement* const m = h->movement.get();
    const float time = m->flight.stall_time;
    const x87 part = near_zero(time) ? x87(1) : part_of(time / x87(of::stall_begins()));
    const x87 speed = m->speed;
    Vec way{float(speed * m->axes.forward.x), float(speed * m->axes.forward.y), float(speed * m->axes.forward.z), 0};
    way.y = of::stall_gravity() * x87(9.80000019f) * part * dt + way.y;
    m->speed = root(way.z * x87(way.z) + way.x * x87(way.x) + way.y * x87(way.y));
    if (!near_zero(m->speed)) basis_along(&m->axes, &way);
}
void control_stall(MovingHero* h, float dt) {
    Movement* const m = h->movement.get();
    Flight& f = m->flight;
    f.stall_time = dt + x87(f.stall_time);
    remember_axes(m);
    f.pitch_rate = f.pitch_attack = f.pitch_decay = 0;
    f.yaw_rate = of::stall_yaw();
    f.yaw_attack = of::stall_yaw_attack();
    f.yaw_decay = of::stall_yaw_decay();
    turn_away(h, dt);
    fall_in_stall(h, dt);
    steer(h, dt);
    avoid_walls(h, dt);
    limit_pitch(h, dt);
    measure_turns(h, dt);
}
} // namespace xmn::world
