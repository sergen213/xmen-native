#include "heroes/camera_tools.h"
#include "zge/paths.h"
#include "world/paths.h"
#include "heroes/iceman_commands.h"

namespace xmn::heroes {
using namespace original;
using namespace camera_tools;
namespace {
constexpr uint32_t kNumbers = 5;
x87 number(addr settings, uint32_t at) { return zge::number_property(settings, kNumbers, at); }
// Settings of a point, and of the way to it. In the order in which the file has them.
enum PointNumber : uint32_t { FieldOfView = 0, LeastTilt = 0x4, MostTilt = 0x8, LookFreedom = 0xc, LookSpeed = 0x10, TurnSmoothing = 0x14, TiltSmoothing = 0x18, MostAside = 0x1c, AsideFreedom = 0x20, AsideSmoothing = 0x24 };
enum PathNumber : uint32_t { Speed = 0, Smoothing = 4, Distance = 0x30 };
x87 between_points(const PathPlace& p, PointNumber which) {
    const float first = float(number(p.point, which));
    return (number(p.next, which) - first) * p.part + first;
}
// 1 / length in x87 numbers, or nothing for a vector without a direction.
x87 per_length(x87 square) {
    const x87 length = zge::square_root(square);
    return length > kNothing ? kOne / length : x87(0);
}
x87 yzx(const Vector& v) { return x87(v.y) * v.y + x87(v.z) * v.z + x87(v.x) * v.x; }
float limited(float step, float most) { return !(zge::absolute(step) > most) ? step : step < 0 ? -most : most; }
}
PathPlace* PathPlace::construct(zge::Path* path_, float at) {
    path = {guest::to_guest(path_)};
    point = next = 0;
    path_settings = guest::to_guest(zge::settings_of_path(path_));
    zge::find_on_path(path_, at, &index, &part);
    point = guest::to_guest(zge::settings_of_point(path_, index));
    next = guest::to_guest(zge::settings_of_point(path_, index + 1));
    // A point without a field of view has no settings of its own.
    if (number(point, FieldOfView) == 0) point = path_settings + 8;
    if (number(next, FieldOfView) == 0) next = path_settings + 8;
    return this;
}
uint8_t read_middle(CameraBehaviour*, float, GameCamera* c, Vector* to) {
    c->middle_of_places(to);
    return 1;
}
PathCamera* PathCamera::construct_path(GameCamera* c, zge::Path* path_, zge::Path* look_path_) {
    constexpr uint32_t kBytes = 2, kStaysOnHero = 0x48;
    start_as(c, 0x80);
    table = kPathCameraTable;
    path = {guest::to_guest(path_)};
    look_path = {guest::to_guest(look_path_)};
    at = aside = 0;
    damper.start();
    put(&right, {1, 0, 0, 0});
    tilt = turn = set_only_58[0] = set_only_58[1] = 0;
    look_up = look_aside = set_only_68[0] = set_only_68[1] = 0;
    flags = 0;
    dead_zone = {};
    if (!zge::flag_property(guest::to_guest(zge::settings_of_path(path_)), kBytes, kStaysOnHero)) dead_zone = keep(DeadZone::make());
    *path_listener = add_level_listener(4, kPathListener, this, 0x3f, kPathFile, 0xac);
    return this;
}
PathCamera* PathCamera::release_path(uint32_t how) {
    table = kPathCameraTable;
    remove_level_listener(*path_listener);
    if (dead_zone) {
        zge::operator_delete(dead_zone.get());
        dead_zone = {};
    }
    table = kCameraBehaviourTable;
    destroy_camera_behaviour(guest::to_guest(this));
    if (how & 1) zge::operator_delete(this);
    return this;
}
// Where the hero is now. His commands count the stick from the new direction on.
void PathCamera::begin_path() {
    static const float kLong = 100;
    end_path();
    flags |= AtOnce;
    const StackObject<Vector> middle;
    find_on_path(kLong, &at, middle.get());
    Hero* const h = camera->hero();
    if (!h) return;
    Commands& c = *h->commands;
    c.flags |= Commands::KeepsStickMeaning;
    c.camera_angle = int16_t(whole(zge::arc_tangent(c.move_stick[1], c.move_stick[0]) * kPerRadian));
}
uint8_t PathCamera::read_wanted_middle(float seconds, GameCamera* c, Vector* to) {
    if (!c->hero()) return 0;
    const StackObject<Vector> middle;
    c->middle_on_ground(middle.get());
    put(to, *middle);
    if (!dead_zone) return 1;
    update_dead_zone(dead_zone.get(), seconds, c);
    if (dead_zone_of_paths == 1) put(to, dead_zone->place);
    return 1;
}
// The player looks around a little.
void PathCamera::add_stick(float, Vector*, Matrix* axes, int16_t* angle) {
    static const float kUsualAngle = 0.0153846154f; // 1 / 65
    if (camera->target_count > 1) return;
    Hero* const h = camera->hero();
    if (!h) return;
    if (!(flags & IgnoresStick)) {
        const x87 wide = x87(int32_t(*angle)) * kDegrees * kUsualAngle;
        const float part = kOne < wide ? 1 : float(wide);
        const auto& stick = h->commands->look_stick;
        look_aside = float((zge::absolute(stick[0]) * stick[0] * float(look_aside_scale) * part - look_aside) * float(look_smoothing) + look_aside);
        const float ahead = float(-x87(stick[1]));
        x87 up = zge::absolute(ahead) * ahead;
        if (invert_y) up = -up;
        look_up = float((up * float(look_up_scale) * part - look_up) * float(look_smoothing) + look_up);
    }
    zge::turn_axes_y(axes, axes, int16_t(whole(x87(look_aside) * kPerDegree)));
    const StackMatrix up;
    zge::turn_axes_x(up.get(), guest::ptr<const Matrix>(kIdentity), int16_t(whole(x87(look_up) * kPerDegree)));
    compose(axes, *up.get(), *axes);
}
void PathCamera::end_path() {
    damper.runs = 0;
    damper.state = Damper::None;
    damper.state_left = 0;
    if (dead_zone) dead_zone->reset();
}
void PathCamera::find_on_path(float seconds, float* to, Vector* middle) {
    constexpr uint32_t kBytes = 2, kPrecision = 0x49;
    if (!port::virtual_call<bool>(this, 5, seconds, camera.get(), middle)) return;
    damper.follow(seconds, middle, 1);
    set_path_precision(zge::flag_property(guest::to_guest(zge::settings_of_path(path.get())), kBytes, kPrecision));
    *to = float(nearest_on_path(look_path ? look_path.get() : path.get(), reinterpret_cast<const world::Vec*>(middle)));
    reset_path_precision();
}
void PathCamera::update_path(float seconds, Vector* place, Matrix* axes, int16_t* angle) {
    static const float kHalf = 0.5f;
    zge::Path* const way = path.get();
    const addr settings = guest::to_guest(zge::settings_of_path(way));
    const StackObject<Vector> middle, look;
    const StackObject<float> nearest;
    speed = 1;
    find_on_path(seconds, nearest.get(), middle.get());

    // ---- how far along the path. A closed one goes on where it began, on the shorter side.
    float wanted = *nearest;
    bool goes_round = false;
    if (zge::flags_of_path(way) & 1 && zge::absolute(float(x87(wanted) - at)) > kHalf) {
        wanted = wanted < at ? float(x87(wanted) + kOne) : float(x87(wanted) - kOne);
        goes_round = true;
    }
    float smooth = path_smoothing, most = 1;
    if (settings) {
        smooth = float(kOne - number(settings, Smoothing));
        if (zge::length_of_path(way) > kNothing) {
            const float now = speed, fast = float(number(settings, Speed) * now);
            most = float(fast / zge::length_of_path(way) * seconds);
        }
    }
    {
        const float step = float((x87(wanted) - at) * smooth);
        x87 next = x87(!(zge::absolute(step) > most) ? step : step > 0 ? most : -most) + at;
        if (goes_round) {
            next = next + kOne;
            next = next - x87(whole(next));
        }
        at = float(next);
    }
    put(place, *zge::place_on_path(way, at));

    // ---- aside from the path
    const StackObject<PathPlace> on_path;
    on_path->construct(way, at);
    const bool has_points = on_path->point && on_path->next;
    Vector away{};
    if (has_points) {
        const PathPlace& p = *on_path;
        *angle = int16_t(whole(between_points(p, FieldOfView) * kPerDegree));
        if (!*angle) *angle = 1;
        float freedom = float(between_points(p, AsideFreedom));
        const float farthest_aside = float(between_points(p, MostAside));
        float smooth_aside = float(kOne - between_points(p, AsideSmoothing));
        if (flags & AtOnce) {
            freedom = 0;
            smooth_aside = 1;
        }
        Vector ahead{0, 0, 1, 0}, across, down{0, 1, 0, 0};
        put(&ahead, *zge::direction_of_path(way, at));
        across = cross(down, ahead);
        if (const x87 k = per_length(yzx(across)); k != 0) scale(&across, k);
        else put(&across, right);
        down = cross(ahead, across);               // only made here; the original does nothing with it
        put(&right, across);
        const x87 x = x87(middle->x) - place->x, y = x87(middle->y) - place->y, z = x87(middle->z) - place->z;
        const float to_him = float((z * right.z + y * right.y + x * right.x) * (kOne - x87(freedom)));
        const float goal = !(zge::absolute(to_him) > farthest_aside) ? to_him : to_him < 0 ? -farthest_aside : farthest_aside;
        const x87 now = (x87(goal) - aside) * smooth_aside + aside;
        aside = float(now);
        away = {float(now * right.x), float(now * right.y), float(now * right.z), 0};
    }
    put(place, {float(x87(away.x) + place->x), float(x87(away.y) + place->y), float(x87(away.z) + place->z), 0});

    // ---- how far from the hero, where that is fixed
    float distance = 0;
    if (settings) if (const x87 fixed = number(settings, Distance); fixed != 0) distance = float(fixed);
    Vector from_him = between(*middle, *place);
    if (keeps_path_distance && zge::square_root(square(from_him)) < distance) distance = 0;
    if (camera->target_count > 1) {
        static const float kDownwards = -182.044449f;
        const uint16_t extra = uint16_t(whole(-x87(float(double_extra_angle)) * kDownwards));
        const float least = least_double_distance;
        const x87 far = camera->distance_for(int16_t(uint16_t(*angle) - extra));
        if (far != 0) distance = least != 0 && !(far > least) ? least : float(far);
    }
    if (!is_none(distance)) {
        const x87 length = zge::square_root(square(from_him));
        x87 z;
        if (length > 0) {
            const x87 k = kOne / length;
            from_him.x = float(k * from_him.x);
            from_him.y = float(k * from_him.y);
            z = k * from_him.z;
        } else {
            make_unit(&from_him);
            z = from_him.z;
        }
        put(&from_him, {float(x87(from_him.x) * distance), float(x87(from_him.y) * distance), float(z * distance), 0});
        put(place, {float(x87(from_him.x) + middle->x), float(x87(from_him.y) + middle->y), float(x87(from_him.z) + middle->z), 0});
    }
    if (!look_path) {
        *look = between(*place, *middle);
        look_along(axes, look.get());
        flags &= ~uint32_t(AtOnce);
        return;
    }

    // ---- where it looks: along the second path, and a part of the way from there to the hero
    auto& steepest = *steepest_look;
    if (!(steepest.known & 1)) {
        steepest.known |= 1;
        steepest.angle = 0x38e;                    // 5 degrees
    }
    float freedom = 0, smooth_turn = 1, smooth_tilt = 1, most_turn = 180, most_tilt = 180, fastest = 180;
    if (has_points) {
        const PathPlace& p = *on_path;
        freedom = float(between_points(p, LookFreedom));
        smooth_turn = float(kOne - between_points(p, TurnSmoothing));
        smooth_tilt = float(kOne - between_points(p, TiltSmoothing));
        most_turn = float(between_points(p, LeastTilt));
        most_tilt = float(between_points(p, MostTilt));
        fastest = float(between_points(p, LookSpeed) * seconds);
    }
    const Vector& target = *zge::place_on_path(look_path.get(), *nearest);
    const Vector to_path{float(float(x87(target.x) + away.x) - x87(place->x)), float(x87(target.y) + away.y - place->y), float(x87(target.z) + away.z - place->z), 0};
    const StackObject<Vector> to_hero, level;
    *to_hero = between(*place, *middle);
    const auto look_with = [&]() -> bool {         // false: there is no direction to one of them
        const Vector &p = to_path, &h = *to_hero;
        const float path_x = float(x87(p.x) * p.x), path_z = float(x87(p.z) * p.z);
        const x87 path_length = zge::square_root(x87(p.y) * p.y + path_z + path_x);
        const float path_length_kept = float(path_length);
        if (!(path_length > kNothing)) return false;
        const float hero_x = float(x87(h.x) * h.x), hero_z = float(x87(h.z) * h.z);
        if (!(zge::square_root(x87(h.y) * h.y + hero_z + hero_x) > kNothing)) return false;

        const StackMatrix frame;
        Matrix& f = *frame.get();
        f = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
        Vector &across = f.row[0], &down = f.row[1], &ahead = f.row[2];
        put(&ahead, p);
        scale(&ahead, kOne / path_length_kept);
        across = cross(down, ahead);
        x87 k = per_length(yzx(across));
        if (k == 0) {                              // it goes straight up or down
            put(&down, h);
            across = cross(down, ahead);
            k = per_length(yzx(across));
            if (k == 0) return false;
        }
        scale(&across, k);
        down = cross(ahead, across);

        // to the side
        int32_t steps = 0;
        if (const x87 per_path = per_length(x87(path_z) + path_x); per_path != 0) {
            const Vector path_level{float(per_path * p.x), 0, float(per_path * p.z), 0};
            Vector hero_level{h.x, 0, h.z, 0};
            if (const x87 per_hero = per_length(x87(hero_z) + hero_x); per_hero != 0) {
                hero_level.x = float(per_hero * h.x);
                const x87 z = per_hero * h.z;
                hero_level.z = float(z);
                steps = int32_t(angle_of_cosine(float(z * path_level.z + x87(hero_level.y) * path_level.y + x87(hero_level.x) * path_level.x)));
            }
            if (float(x87(path_level.z) * hero_level.x - x87(hero_level.z) * path_level.x) < 0) steps = -steps;
        }
        const float part = float(kOne - x87(freedom));
        const auto follow = [&](float* now, int32_t steps_, float limit, float smooth_) {
            const x87 all = zge::absolute(float(x87(int32_t(int16_t(steps_))) * kDegrees)) * part;
            x87 goal = all < limit ? all : x87(limit);
            if (int16_t(steps_) < 0) goal = -goal;
            if (!(flags & AtOnce)) goal = x87(limited(float((goal - *now) * smooth_), fastest)) + *now;
            *now = float(goal);
            return int16_t(whole(x87(*now) * kPerDegree));
        };
        zge::turn_axes_y(&f, &f, follow(&turn, steps, most_turn, smooth_turn));

        // up and down, but not too steeply
        steps = 0;
        zge::add_scaled(level.get(), to_hero.get(), &across, float(-(x87(across.y) * h.y + x87(across.x) * h.x + x87(across.z) * h.z)));
        if (const x87 per_level = per_length(square(*level)); per_level != 0) {
            scale(level.get(), per_level);
            const Vector& l = *level;
            steps = int32_t(angle_of_cosine(float(x87(l.z) * ahead.z + x87(l.y) * ahead.y + x87(ahead.x) * l.x)));
            const Vector side = cross(ahead, l);
            if (x87(side.y) * across.y + x87(side.z) * across.z + x87(side.x) * across.x < 0) steps = -steps;
            const int32_t steep = int16_t(angle_of_cosine(ahead.y));
            if (steep + int16_t(steps) < int16_t(steepest.angle)) steps = int32_t(steepest.angle) - int32_t(angle_of_cosine(ahead.y));
        }
        const int16_t tilted = follow(&tilt, steps, most_tilt, smooth_tilt);
        const StackMatrix up;
        zge::turn_axes_x(up.get(), guest::ptr<const Matrix>(kIdentity), tilted);
        const Vector& by = up.get()->row[2];
        const auto turned = [&](float Vector::* n) { return by.x * across.*n + by.y * down.*n + by.z * ahead.*n; };
        *look = {turned(&Vector::x), turned(&Vector::y), turned(&Vector::z), 0};
        return true;
    };
    if (look_with()) look_along(axes, look.get());
    flags &= ~uint32_t(AtOnce);
}
} // namespace xmn::heroes
