#include "heroes/camera_tools.h"
#include "heroes/original.h"
#include <algorithm>
#include <cmath>

namespace xmn::heroes {
using namespace original;
using namespace camera_tools;
namespace {
// row 0 * x + row 1 * y + (row 2 * z + row 3), all four numbers
Vector placed(const Matrix& m, const Vector& v) {
    const auto number = [&](float Vector::* k) { return m.row[0].*k * v.x + m.row[1].*k * v.y + (m.row[2].*k * v.z + m.row[3].*k); };
    return {number(&Vector::x), number(&Vector::y), number(&Vector::z), number(&Vector::w)};
}
}
WolverineCamera* WolverineCamera::construct_for(GameCamera* c, Hero* h) {
    start_as(c, 0x80);
    table = kWolverineCameraTable;
    hero = keep(h);
    phantom = {};
    phantom = keep(make_sphere_phantom(wolverine_sphere));
    flags = Starts;
    return this;
}
x87 WolverineCamera::smoothing(float part, float seconds) {
    static const float kLeast = 0.00499999989f, kMost = 0.995000005f, kFrames = 60, kHalf = 0.5f, kRows = 200;
    constexpr int32_t kColumns = 8;
    if (part < kLeast || part > kMost) return part;
    const int32_t frames = std::max(whole(x87(seconds) * kFrames + kHalf), 1), row = whole(x87(part) * kRows);
    return guest::ptr<const float>(kSmoothings)[std::min(frames - 1, kColumns - 1) + row * kColumns];
}
void WolverineCamera::approach(Vector* now, const Vector* to, float speed_, float seconds) {
    const x87 part = smoothing(float(kOne - x87(speed_)), seconds);
    const auto number = [&](float Vector::* k) { return float((x87(now->*k) - to->*k) * part + to->*k); };
    put(now, {number(&Vector::x), number(&Vector::y), number(&Vector::z), 0});
}
// Above his place, along his own up direction, as high as his head.
void WolverineCamera::find_shoulder(Vector* to) {
    constexpr uint32_t kReadHead = 32;
    const StackMatrix axes;
    hero->read_orientation(axes.get());
    if (const Vector* const p = hero->position()) put(to, *p);
    const StackObject<Vector> head;
    port::virtual_call<void>(hero.get(), kReadHead, head.get());
    const Vector& down = axes.get()->row[1];
    const Vector way = between(*to, *head);
    zge::add_scaled(to, to, &down, float(x87(down.z) * way.z + x87(down.x) * way.x + x87(down.y) * way.y));
}
// On a circle that the tilt goes along.
void WolverineCamera::set_gimbal() {
    static const float kQuarter = 0.25f, kRound = 65536;
    const auto angle = [&] { return float(x87(int32_t(int16_t(whole((kOne - (number(GimbalShift) + tilt)) * kQuarter * kRound)))) * kPerUnit); };
    const float cosine = float(zge::cosine(angle())), radius = float(number(GimbalRadius));
    const float sine = float(zge::sine(angle())), radius_again = float(number(GimbalRadius));
    const float ahead = float(number(GimbalForward) + x87(radius) * cosine);
    const float up = float(number(GimbalUp) + (x87(sine) - kOne) * radius_again);
    put(&gimbal, {0, up, ahead, 0});
}
Vector WolverineCamera::gimbal_in_world() {
    Matrix m = kStraight;
    Vector &across = m.row[0], &down = m.row[1], &ahead = m.row[2];
    put(&ahead, direction);
    across = cross(down, ahead);
    make_unit(&across, x87(across.x) * across.x + x87(across.y) * across.y + x87(across.z) * across.z);
    ahead = cross(across, down);
    return placed(m, gimbal);
}
void WolverineCamera::choose_place(float seconds, Vector* to, Matrix*, int16_t*) {
    const StackMatrix axes, view;
    hero->read_orientation(axes.get());
    const StackObject<Vector> shoulder;
    find_shoulder(shoulder.get());
    put(&wanted_target, *shoulder);
    wanted_target.y = float(wanted_target.y - number(HeightShift));
    const Mover& m = *hero->mover;
    {
        Vector way = m.velocity;
        way.x = float(number(LookAhead) * way.x);
        way.y = float(number(LookAheadUp) * way.y);
        const x87 z = number(LookAhead) * way.z;
        put(&wanted_target, {float(x87(way.x) + wanted_target.x), float(x87(way.y) + wanted_target.y), float(z + wanted_target.z), 0});
    }
    // Behind where he goes; when he stands behind where he looks, and as long as somebody is locked where it is.
    Matrix& f = *view.get();
    for (uint32_t i = 0; i < 3; ++i) f.row[i] = axes.get()->row[i];
    if (is_held(*hero->commands, kLockButton)) camera->read_orientation(&f);
    else if (guest::ref<float>(guest::to_guest(&m) + 0x440) != 0) put(&f.row[2], m.velocity);
    f.row[3] = {};
    Vector &across = f.row[0], &down = f.row[1], &ahead = f.row[2];
    ahead.y = 0;
    const auto is_zero = [&] {
        const Vector& none = *origin;
        return is_none(float(x87(ahead.x) - none.x)) && is_none(float(x87(ahead.y) - none.y)) && is_none(float(x87(ahead.z) - none.z));
    };
    if (is_zero()) {
        const Matrix& own = *axes.get();
        put(&ahead, {own.row[2].x, 0, own.row[2].z, 0});
        if (is_zero()) put(&ahead, {float(-x87(own.row[1].x)), float(-x87(own.row[1].y)), float(-x87(own.row[1].z)), 0});
    }
    make_unit(&ahead, x87(ahead.z) * ahead.z + x87(ahead.x) * ahead.x + x87(ahead.y) * ahead.y);
    put(&down, {0, 1, 0, 0});
    across = cross(down, ahead);
    make_unit(&across);
    ahead = cross(across, down);
    put(&f.row[3], *shoulder);
    {
        const float up = float(-number(UpOffset)), behind = float(-number(ForwardOffset));
        goal = placed(f, {0, up, behind, 0});
    }
    put(to, goal);

    if (flags & Starts) {
        put(&place, goal);
        put(&target, wanted_target);
        put(&look_at, number(Distance) > kZero ? target : place);
        put(&direction, between(look_at, place));
        const x87 far = zge::square_root(square(direction));
        length = float(far);
        if (far > kZero) scale(&direction, kOne / far);
        else put(&direction, {0, 0, -1, 0});
        speed = turning = tilting = tilt = wanted_tilt = 0;
        set_gimbal();
        set_only_70 = set_only_c0 = {};
        flags &= ~uint32_t(Starts);
        return;
    }

    // ---- what it looks at comes after him, up and down at different speeds
    const float old_height = target.y;
    {
        const x87 part = follow_part(TargetLevel, seconds);
        const auto near = [&](float Vector::* k) { return float((x87(target.*k) - wanted_target.*k) * part + wanted_target.*k); };
        put(&target, {near(&Vector::x), near(&Vector::y), near(&Vector::z), 0});
    }
    const float wanted_height = wanted_target.y;
    target.y = float(follow_part(wanted_height > old_height ? TargetDown : TargetUp, seconds) * (x87(old_height) - wanted_height) + wanted_height);
    if (number(LeastHeight) > float(x87(wanted_target.y) - target.y)) target.y = float(wanted_target.y - number(LeastHeight));
    else if (number(MostHeight) < float(x87(wanted_target.y) - target.y)) target.y = float(wanted_target.y - number(MostHeight));
    if (number(Distance) != 0) put(&look_at, target);
    else approach(&look_at, to, float(number(SpringEnd)), seconds);
    const bool locked = is_held(*hero->commands, kLockButton);

    // ---- the spring, in short steps
    put(&place, geometry::between(gimbal_in_world(), place));
    Vector now = place, way = direction;
    now.y = float(number(HeightShift) + now.y);
    float left = seconds;
    const float longest = longest_spring_step, step = seconds < longest ? seconds : longest;
    if (seconds > 0) {
        const float per_step = float(kOne / step);
        for (bool goes_on = true; goes_on;) {
            float moved = float(x87(step) * speed);
            moved = float((kOne - number(Damping)) * moved);
            zge::add_scaled(&now, &now, &way, moved);
            if (number(Distance) > kZero) {
                const float part = float(number(SpringEnd));
                now.y = float((-number(UpOffset) - (x87(now.y) - look_at.y)) * part + now.y);
            }
            put(&way, between(look_at, now));
            const float far = float(zge::square_root(x87(way.z) * way.z + x87(way.x) * way.x + x87(way.y) * way.y));
            if (far != 0) scale(&way, kOne / far);
            if (locked && number(Distance) > kZero) { // it does not go around him
                const float level = std::fabs(float(x87(direction.x) * direction.x + x87(direction.z) * direction.z)), rest = std::fabs(float(kOne - x87(way.y) * way.y));
                const x87 part = zge::square_root(rest) / zge::square_root(level);
                way.x = float(part * direction.x);
                way.z = float(part * direction.z);
            }
            const float spring = float(number(Spring));
            const x87 pull = number(Distance) - far;
            length = far;
            speed = float((spring * pull * step + moved) * per_step);
            const x87 rest = x87(left) - step;
            left = float(rest);
            goes_on = rest > kZero;
        }
    }
    put(&direction, way);
    zge::add_scaled(&now, &look_at, &direction, length);
    put(to, {now.x, float(now.y - number(HeightShift)), now.z, 0});
}
void WolverineCamera::turn(float seconds, Vector* p, Matrix*, int16_t*) {
    const auto stronger = [](float stick, bool inverted) { // the middle of the stick is fine
        const float v = float(zge::absolute(stick) * stick);
        return inverted ? float(-x87(v)) : v;
    };
    const auto follow = [&](float now, float wanted, Number n) {
        const x87 part = follow_part(n, seconds);
        return (x87(now) - wanted) * part + wanted;
    };
    Commands& c = *hero->commands;
    const float aside = stronger(float(-x87(c.look_stick[0])), invert_x);
    const float scale_ = float(-number(TurnScale));
    {
        const x87 smooth = number(TurnSmoothing);
        const float wanted = float(x87(scale_) * aside * seconds);
        const x87 part = smoothing(float(kOne - smooth), seconds), now = (x87(turning) - wanted) * part + wanted;
        turning = float(now);
        Vector way = between(target, *p);
        zge::rotate_y(&way, &way, int16_t(whole(now * kPerDegree)));
        const Vector there{float(x87(way.x) + target.x), float(x87(way.y) + target.y), float(x87(way.z) + target.z), 0};
        if (is_held(c, kLockButton)) zge::rotate_y(&direction, &direction, int16_t(whole(x87(turning) * kPerDegree)));

        if (!(flags & KeepsTilt)) {
            const float up = stronger(c.look_stick[1], invert_y);
            x87 tilted;
            if (port::virtual_call<uint32_t>(this, Returns) && up == 0) {
                tilting = 0;
                tilted = follow(wanted_tilt, up, GimbalReturn);
            } else {
                const float by = float(number(GimbalScale));
                const x87 smooth_tilt = number(GimbalSmoothing);
                const float fast = float(x87(by) * up);
                const x87 speed_ = (x87(tilting) - fast) * smoothing(float(kOne - smooth_tilt), seconds) + fast;
                tilting = float(speed_);
                tilted = speed_ * seconds + wanted_tilt;
            }
            wanted_tilt = float(tilted);
            const float most = number(GimbalMost) > wanted_tilt ? wanted_tilt : float(number(GimbalMost));
            wanted_tilt = number(GimbalLeast) > most ? float(number(GimbalLeast)) : most;
        }
        tilt = float(follow(tilt, wanted_tilt, GimbalFollows));
        set_gimbal();
        const Vector o = gimbal_in_world();
        put(p, {float(x87(o.x) + there.x), float(x87(o.y) + there.y), float(x87(o.z) + there.z), 0});
    }
}
} // namespace xmn::heroes
