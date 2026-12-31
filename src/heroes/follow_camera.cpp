#include "heroes/camera_tools.h"
#include "heroes/hero_parts.h"
#include "heroes/iceman_commands.h"
#include <algorithm>

namespace xmn::heroes {
using namespace original;
using namespace camera_tools;
namespace {
constexpr uint32_t kBits = 1, kLetsCameraThrough = 9, kFades = 8; // properties of an object
// A number goes towards another one, and does not go past it.
void approach(float* now, float wanted, float step) {
    const float left = float(x87(wanted) - *now);
    if (zge::absolute(left) <= step) *now = wanted;
    else if (left > 0) *now = float(x87(step) + *now);
    else *now = float(x87(*now) - step);
}
// The camera goes through what has one of two flags.
bool lets_camera_through(uint32_t data_of_object) {
    const addr definition = guest::ref<addr>(data_of_object + 0xc);
    const uint32_t properties = definition ? guest::ref<uint32_t>(definition + 7) : 0;
    const uint32_t p = properties ? zge::property(properties, 0) : 0;
    return p && (zge::has_property(p, kBits, kLetsCameraThrough) || zge::has_property(p, kBits, kFades));
}
struct SphereWay { Way way; Contacts contacts; };
// The tolerances of the way stay 0: the original (0x5c5900, 0x5c64c0) sets both to the smallest float and clears the whole way after that.
uint32_t send_sphere(PhysicsObject* phantom, const Vector* from, SphereWay* w) {
    w->contacts.begin();
    port::virtual_call<void>(phantom, 12, from, &w->way, &w->contacts, 0u);
    return uint32_t(std::max(w->contacts.found.count, 0));
}
}
PhysicsObject* camera_tools::make_sphere_phantom(float radius) {
    constexpr uint32_t kShapeBytes = 0x10, kPhantomBytes = 0x130, kOfShapes = 0x24, kOfPhantoms = 0x2e, kFilter = 6;
    const StackMatrix axes;
    *axes.get() = kStraight;
    axes.get()->row[3].w = 0;
    const auto room = [](uint32_t bytes, uint32_t kind) {
        auto* const o = static_cast<PhysicsObject*>(allocate_physics(bytes, kind));
        o->size = uint16_t(bytes);
        return o;
    };
    PhysicsObject* const sphere = make_sphere(room(kShapeBytes, kOfShapes), radius);
    PhysicsObject* const phantom = make_shape_phantom(room(kPhantomBytes, kOfPhantoms), sphere, axes.get(), kFilter);
    sphere->release();
    add_phantom(physics(), reinterpret_cast<uint8_t*>(phantom));
    return phantom;
}
void camera_tools::end_phantom(Ptr<PhysicsObject>* p) {
    if (is_in_world(p->get())) remove_phantom(physics(), reinterpret_cast<uint8_t*>(p->get()));
    (*p)->release();
    *p = {};
}

// ---- following late ---------------------------------------------------------------------------------------------------------------------
void Damper::start() {
    runs = 0;
    place = set_only_20 = {};
    least = 0.0199999996f;
    rate = set_only_38 = 0.200000003f;
    state = None;
    teleported_time = back_time = 0.300000012f;
    back_rate = 0.400000006f;
}
void Damper::put_at(const Vector* p) {
    put(&place, *p);
    set_only_20 = {};
    state_left = 0;
    state = None;
}
void Damper::follow(float seconds, Vector* p, uint8_t teleported) {
    if (!damping || !runs) {
        if (damping) runs = 1;
        put(&place, *p);
        return;
    }
    if (teleported && state == None) {
        state = Teleported;
        state_left = teleported_time;
    }
    const float part = teleported || state == Teleported ? rate : state == ComesBack ? back_rate : 0;
    const Vector way = between(place, *p);
    if (part != 0 && x87(least) * least < square(way)) {
        if (part < kOne) put(&place, {float(x87(float(x87(way.x) * part)) + place.x), float(x87(float(x87(way.y) * part)) + place.y), float(x87(float(x87(way.z) * part)) + place.z), 0});
        put(p, place);
    } else put_at(p);
    if (!(state_left > 0)) return;
    state_left = float(x87(state_left) - seconds);
    if (state_left > 0) return;
    if (state == Teleported) {
        state = ComesBack;
        state_left = back_time;
    } else if (state == ComesBack) put_at(p);
}
void DeadZone::reset() {
    runs = follows_height = 0;
    is_off_centre = 0;
    still_time = 0;
    velocity = goal = {};
}
DeadZone* DeadZone::make() {
    void* const room = zge::operator_new(sizeof(DeadZone));
    DeadZone* const z = room ? static_cast<DeadZone*>(room)->construct(0.349999994f, 0.5f) : nullptr;
    if (z) z->reset();
    return z;
}
DeadZone* DeadZone::construct(float a, float b) {
    set_only_00 = a;
    set_only_04 = b;
    reset();
    return this;
}

// Follows the hero only as far as he leaves the middle of the picture; sideways, with a velocity of its own.
uint8_t DeadZone::update(float seconds, GameCamera* camera) {
    static const float kAtRest = 9.99999975e-06f, kSteep = 0.899999976f, kOtherWay = -1, kPerHalfStep = 9.58738019e-05f, kNearOrigin = 0.100000001f, kOne = 1, kHalf = 0.5f, kZero = 0;
    static const double kTurnsBack = 0.01;
    // Values that the program can change: where the hero counts as off centre and as centred again, the margin of the picture, when he counts as
    // standing, and how fast the place moves.
    constexpr Tuning<float> kOff{0x8d6420}, kCentred{0x8d6438}, kMargin{0x8d63f0}, kStillAfter{0x8d63d8}, kSpeedStill{0x82e064}, kSpeed{0x82e068}, kMostSpeed{0x82e06c};
    const auto put_3 = [](Vector& to, const Vector& from) { to.x = from.x, to.y = from.y, to.z = from.z; };
    const auto make_unit = [](Vector* v) {         // (1, 1, 1) out of nothing
        const StackObject<Vector> ones;
        *ones = {1, 1, 1, 1};
        normalize(v, ones.get());
    };
    const auto length_of = [](const Vector& v) { return zge::square_root(x87(v.x) * v.x + x87(v.y) * v.y + x87(v.z) * v.z); };
    const StackObject<Vector> ground, middle;
    camera->middle_on_ground(ground.get());
    camera->middle_of_places(middle.get());
    if (runs) {
        const auto same = [&](float Vector::* k) { return zge::float_absolute(float(x87(last_target.*k) - ground.get()->*k)) < x87(kAtRest); };
        if (same(&Vector::x) && same(&Vector::y) && same(&Vector::z)) still_time = float(x87(seconds) + still_time);
        else still_time = 0;
    }
    const auto view = [&] { return original::skeleton(camera->model()); };
    const auto on_screen = [&](const Vector* what, Vector* to) { return original::place_on_screen(view(), what, to, 0) != 0; };
    const auto start = [&](uint8_t result) {
        put_3(place, *ground);
        put_3(first_target, *ground);
        runs = 1;
        put_3(last_target, *ground);
        return result;
    };
    const StackObject<Vector> middle_seen;
    if (!on_screen(middle.get(), middle_seen.get())) return start(0);
    if (zge::float_absolute(middle_seen->y) > x87(kSteep)) follows_height = 1;
    else if (middle->y == ground->y) follows_height = 0;
    if (follows_height) {
        ground->y = middle->y;
        put_3(place, *ground);
    }
    if (!runs) return start(1);
    const float off = kOff, centred = kCentred;
    const StackObject<Vector> hero_seen, place_seen;
    if (!on_screen(ground.get(), hero_seen.get()) || !on_screen(&place, place_seen.get())) return start(0);
    const Matrix* const eye = original::matrix_of_camera(view(), 1);
    const Vector delta{float(x87(ground->x) - place.x), float(x87(ground->y) - place.y), float(x87(ground->z) - place.z), 0};
    const Vector across = eye->row[0], ahead = eye->row[2], at = eye->row[3];
    const Vector from_eye{float(x87(ground->x) - at.x), float(x87(ground->y) - at.y), float(x87(ground->z) - at.z), 0};
    const Vector side{float(x87(across.x) * kOtherWay), float(x87(across.y) * kOtherWay), float(x87(across.z) * kOtherWay), 0};
    const int32_t half_angle = int16_t(original::angle_of_camera(view())) / 2;
    float half_width = float((x87(ahead.x) * from_eye.x + x87(from_eye.z) * ahead.z + x87(from_eye.y) * ahead.y) * zge::tangent(x87(half_angle) * kPerHalfStep));
    if (hero_seen->x > kZero) half_width = -half_width;
    {
        const x87 beyond = zge::float_absolute(hero_seen->x) - x87(float(kMargin));
        float over = float(beyond);
        if (beyond > x87(kZero)) {
            if (!(over < kNearOrigin)) over = kNearOrigin;
            const float placed = place_seen->x;
            const float hero_off = float(zge::float_absolute(hero_seen->x));
            if (zge::float_absolute(placed) < x87(hero_off)) {
                const x87 step = x87(over) * half_width;
                const Vector by{float(x87(side.x) * step), float(x87(side.y) * step), float(x87(side.z) * step), 0};
                place.x = float(x87(by.x) + place.x);
                place.y = float(x87(by.y) + place.y);
                place.z = float(x87(by.z) + place.z);
                on_screen(&place, place_seen.get());
            }
        }
    }
    const bool outside = zge::float_absolute(hero_seen->x) > x87(off);
    if (!is_off_centre) {
        if (outside) is_off_centre = 1;
    } else if (zge::float_absolute(hero_seen->x) <= x87(centred)) {
        is_off_centre = 0;
    }
    {
        // Probably meant as the way between the two; it is their sum.
        const x87 x = x87(ground->x) + place.x, y = x87(ground->y) + place.y, z = x87(ground->z) + place.z;
        const x87 sum = x * x + z * z + y * y;
        if (sum < x87(kNearOrigin)) {
            if (sum != x87(kZero)) put_3(place, *ground);
            return 1;
        }
    }
    if (zge::float_absolute(place_seen->x) > x87(kOne)) {
        put_3(place, *ground);
        return 1;
    }
    {
        const x87 along = x87(side.x) * delta.x + x87(side.z) * delta.z + x87(side.y) * delta.y;
        const x87 part_x = x87(side.x) * along;
        const float part_y = float(x87(side.y) * along), part_z = float(x87(side.z) * along);
        const float y = float(x87(delta.y) - part_y), z = float(x87(delta.z) - part_z);
        goal.x = float(x87(delta.x) - part_x + place.x);
        goal.y = float(x87(y) + place.y);
        goal.z = float(x87(z) + place.z);
    }
    const StackObject<Vector> target;
    float speed;
    if (!(still_time <= float(kStillAfter))) {
        speed = kSpeedStill;
        *target = *ground;
    } else {
        speed = kSpeed;
        put_3(*target, goal);
        const x87 excess = zge::float_absolute(hero_seen->x) - x87(off);
        float most = float(excess);
        const float hero_x = hero_seen->x;
        if (excess > x87(kZero) && ((hero_x > kZero && place_seen->x < hero_x) || (hero_x <= kZero && place_seen->x > hero_x))) {
            const auto limit = [&](float seen) {
                const x87 far = zge::float_absolute(float(x87(hero_seen->x) - seen));
                if (!(x87(most) < far)) most = float(far);
            };
            limit(place_seen->x);
            const StackObject<Vector> goal_seen;
            if (on_screen(&goal, goal_seen.get())) limit(goal_seen->x);
            const x87 step = x87(most) * half_width;
            const x87 by_x = x87(side.x) * step;
            const float by_y = float(x87(side.y) * step), by_z = float(x87(side.z) * step);
            target->x = float(by_x + goal.x);
            target->y = float(x87(by_y) + goal.y);
            target->z = float(x87(by_z) + goal.z);
        }
    }
    const StackObject<Vector> way;
    *way = {float(x87(target->x) - place.x), float(x87(target->y) - place.y), float(x87(target->z) - place.z), way->w};
    if (speed != kZero) {
        const x87 squared = x87(way->z) * way->z + x87(way->y) * way->y + x87(way->x) * way->x;
        if (squared > x87(kAtRest)) {
            const x87 length = zge::square_root(squared);
            x87 unit_z;
            if (!(length > x87(kZero))) {
                make_unit(way.get());
                unit_z = way->z;
            } else {
                const x87 part = x87(kOne) / length;
                way->x = float(x87(way->x) * part);
                way->y = float(x87(way->y) * part);
                unit_z = part * way->z;
            }
            const x87 push_x = x87(way->x) * speed, push_y = x87(way->y) * speed;
            const float push_z = float(unit_z * speed);
            const x87 time = x87(seconds) * kHalf;
            const float short_time = float(time);
            const float add_x = float(time * push_x);
            const x87 add_y = push_y * short_time, add_z = x87(push_z) * short_time;
            velocity.x = float(x87(add_x) + velocity.x);
            velocity.y = float(add_y + velocity.y);
            velocity.z = float(add_z + velocity.z);
            const Vector old = place;
            const float most = kMostSpeed;
            if (x87(most) * most < x87(velocity.x) * velocity.x + x87(velocity.y) * velocity.y + x87(velocity.z) * velocity.z) {
                const x87 fast = length_of(velocity);
                if (!(fast > x87(kZero))) {
                    make_unit(&velocity);
                } else {
                    const x87 part = x87(kOne) / fast;
                    velocity.x = float(part * velocity.x);
                    velocity.y = float(part * velocity.y);
                    velocity.z = float(part * velocity.z);
                }
                velocity.x = float(x87(float(kMostSpeed)) * velocity.x);
                velocity.y = float(x87(float(kMostSpeed)) * velocity.y);
                velocity.z = float(x87(float(kMostSpeed)) * velocity.z);
            }
            const float move_z = float(x87(seconds) * velocity.z);
            place.x = float(x87(seconds) * velocity.x + place.x);
            place.y = float(x87(seconds) * velocity.y + place.y);
            place.z = float(x87(move_z) + place.z);
            // It stops where the way to the target turns back.
            const Vector before{float(x87(target->x) - old.x), float(x87(target->y) - old.y), float(x87(target->z) - old.z), 0};
            const x87 left_x = x87(target->x) - place.x, left_y = x87(target->y) - place.y;
            const float left_z = float(x87(target->z) - place.z);
            const StackObject<Vector> change;
            change->x = float(left_x - before.x);
            change->y = float(left_y - before.y);
            const x87 change_z = x87(left_z) - before.z;
            change->z = float(change_z);
            const x87 turned = zge::square_root(change_z * change->z + x87(change->y) * change->y + x87(change->x) * change->x);
            x87 last;
            if (!(turned > x87(kZero))) {
                make_unit(change.get());
                last = change->z;
            } else {
                const x87 part = x87(kOne) / turned;
                change->x = float(x87(change->x) * part);
                change->y = float(x87(change->y) * part);
                last = part * change->z;
            }
            if (x87(before.z) * last + x87(change->y) * before.y + x87(change->x) * before.x < x87(kTurnsBack)) {
                put_3(place, *target);
                velocity = {};
            }
        }
    }
    put_3(last_target, *ground);
    return 1;
}

// ---- settings ---------------------------------------------------------------------------------------------------------------------------
x87 FollowCamera::height() const {
    static const float kPart = 3.75f;
    const float usual = from_preset & 1u << Height ? preset().numbers[Height]->value : own_height;
    if (!is_none(farther)) return x87(farther) * kPart + usual;
    if (!is_none(part_of_other)) return (x87(preset().numbers[OtherHeight]->value) - usual) * part_of_other + usual;
    return usual;
}
x87 FollowCamera::distance() const {
    static const float kPart = 2.625f;
    const float usual = from_preset & 1u << Distance ? preset().numbers[Distance]->value : own_distance;
    if (!is_none(farther)) return x87(farther) * kPart + usual;
    if (!is_none(part_of_other)) return (x87(preset().numbers[OtherDistance]->value) - usual) * part_of_other + usual;
    return usual;
}
x87 FollowCamera::usual_pitch() const {
    const float up = float(height()), above = float(x87(up) - camera->height_of_hero());
    return -(x87(int32_t(int16_t(whole(zge::arc_tangent(x87(above) / distance(), 1) * kPerRadian)))) * kDegrees);
}
x87 FollowCamera::angle() const { return from_preset & 1u << Angle ? preset().numbers[Angle]->value : own_angle; }

// ---- life -------------------------------------------------------------------------------------------------------------------------------
FollowCamera* FollowCamera::construct_follow(GameCamera* c, uint8_t priority_) {
    start_as(c, priority_);
    table = kFollowCameraTable;
    damper.start();
    phantom = {};
    if (uint8_t& unset = guest::ref<uint8_t>(kPresetsUnset)) {
        unset = 0;
        std::memcpy(guest::ptr<uint8_t>(kCameraPresets + sizeof(CameraPreset)), guest::ptr<uint8_t>(kPresetsOfProgram), kPresetBytes);
    }
    const auto number = [](Preset p) { return preset().numbers[p]->value; };
    own_height = number(Height);
    own_distance = number(Distance);
    own_angle = number(Angle);
    turn_speed = number(TurnSpeed);
    set_only_34 = number(SetOnly34);
    flags = JumpsAtStart;
    from_preset = 0xffffffff;
    read_view();
    middle = wanted_middle = velocity = {};
    // The next three look at `farther` and `part_of_other`, which have no value yet.
    const x87 down = usual_pitch();
    farther = part_of_other = 0;
    set_only_d0 = set_only_44 = 0;
    pitch = float(down);
    radius = follow_radius;
    tilt = follow_tilt;
    dead_zone = keep(DeadZone::make());
    hero_state = 0xffffffff;
    last_middle = {};
    phantom = keep(make_sphere_phantom(sphere_radius));
    return this;
}
void FollowCamera::destroy_follow() {
    table = kFollowCameraTable;
    if (dead_zone) {
        zge::operator_delete(dead_zone.get());
        dead_zone = {};
    }
    if (phantom) end_phantom(&phantom);
    table = kCameraBehaviourTable;
    destroy_camera_behaviour(guest::to_guest(this));
}
FollowCamera* FollowCamera::release_follow(uint32_t how) {
    destroy_follow();
    if (how & 1) zge::operator_delete(this);
    return this;
}
void FollowCamera::read_view() {
    if (const Vector* const p = camera->position()) put(&place, *p);
    camera->read_orientation(&axes);
}
void FollowCamera::begin_following() {
    port::virtual_call<void>(this, 11);            // read_view
    camera->middle_of_places(&middle);
    put(&wanted_middle, middle);
    if (flags & JumpsAtStart) {
        CameraBehaviour::jump();
        flags &= ~uint32_t(JumpsAtStart);
    }
    set_only_d0 = 0;
    const int32_t steps = int16_t(whole(zge::arc_tangent(axes.row[2].y, 1) * kPerRadian));
    pitch = float(-(x87(steps) * kDegrees));
}
void FollowCamera::end_following() {
    damper.runs = 0;
    damper.state = Damper::None;
    damper.state_left = 0;
    hero_state = 0xffffffff;
    if (dead_zone) dead_zone->reset();
}
// Behind the hero, without a way there.
void FollowCamera::jump_behind() {
    static const float kLessThanNothing = -9.99999975e-06f;
    flags |= WaitsForLock;
    damper.runs = 0;
    damper.state = Damper::None;
    damper.state_left = 0;
    Hero* const h = camera->hero();
    camera->middle_on_ground(&middle);
    put(&wanted_middle, middle);
    const Vector& none = *origin;
    const Vector& looks = h->mover->axes.row[2];
    Vector behind{looks.x, 0, looks.z, 0};
    if (is_none(float(x87(behind.x) - none.x)) && is_none(float(x87(behind.y) - none.y)) && is_none(float(x87(behind.z) - none.z))) behind = {0, 0, 1, 0};
    make_unit(&behind, x87(behind.z) * behind.z + x87(behind.x) * behind.x + x87(behind.y) * behind.y);
    scale(&behind, -distance());
    {
        const Vector& up = guest::ref<const Vector>(kUp);
        const float hero_height = float(camera->height_of_hero());
        const x87 height_over = height() - hero_height;
        const float y = float(height_over * up.y), z = float(height_over * up.z);
        put(&behind, {float(height_over * up.x + behind.x), float(x87(y) + behind.y), float(x87(z) + behind.z), 0});
    }
    const StackObject<Vector> to;
    put(to.get(), {float(x87(behind.x) + middle.x), float(x87(behind.y) + middle.y), float(x87(behind.z) + middle.z), 0});
    to->w = port::undefined_number();

    const StackMatrix view;
    *view.get() = kStraight;
    const x87 down = usual_pitch();
    pitch = float(down);
    zge::turn_axes_x(view.get(), view.get(), int16_t(whole(down * kPerDegree)));
    Vector way{float(x87(middle.x) - to->x), 0, float(x87(middle.z) - to->z), 0};
    const float length = float(zge::square_root(x87(way.z) * way.z + x87(way.x) * way.x));
    if (!is_none(length)) {
        scale(&way, kOne / length);
        const float cosine = way.z < kOne ? way.z > kMinus ? way.z : kMinus : kOne;
        const float turned = float(x87(int32_t(int16_t(angle_of_cosine(cosine)))) * kDegrees);
        const x87 side = way.x < kLessThanNothing ? kMinus : kOne;
        zge::turn_axes_y(view.get(), view.get(), int16_t(whole(side * zge::absolute(turned) * kPerDegree)));
    }
    camera->set_position(to.get());
    camera->set_orientation(view.get());
    const int32_t wide = whole(angle() * kPerDegree);
    set_angle(camera->model(), wide);
    port::virtual_call<void>(this, 11);            // read_view
    velocity = {};
    tilt = follow_tilt;
}

// ---- moving -----------------------------------------------------------------------------------------------------------------------------
void update_in_steps(CameraBehaviour* b, float seconds, Vector* place, Matrix* axes, int16_t* angle) {
    for (uint32_t step = 6; step <= 9; ++step) port::virtual_call<void>(b, step, seconds, place, axes, angle);
}
bool FollowCamera::stands_still() {
    const StackObject<Vector> now;
    camera->middle_on_ground(now.get());
    const x87 x = x87(last_middle.x) - now->x, y = x87(last_middle.y) - now->y, z = x87(last_middle.z) - now->z;
    return z * z + y * y + x * x < kNothing;
}
void FollowCamera::update_with(float seconds, Vector* p, Matrix* m, int16_t* angle_, bool looks_for_walls) {
    put(p, place);
    *m = axes;
    Hero* const h = camera->hero();
    const auto step = [&](uint32_t which) { port::virtual_call<void>(this, which, seconds, p, m, angle_); };
    for (const uint32_t which : {7, 10, 6, 8}) step(which);
    if (looks_for_walls) step(9);
    else push_out_of_walls(seconds, p, m);
    step(10);
    *angle_ = int16_t(whole(angle() * kPerDegree));
    put(&place, *p);
    axes = *m;
    hero_state = h ? h->mover->state : 0xffffffff;
    const StackObject<Vector> now;
    camera->middle_on_ground(now.get());
    put(&last_middle, *now);
}
void FollowCamera::update_all(float seconds, Vector* p, Matrix* m, int16_t* angle_) { update_with(seconds, p, m, angle_, false); }
void FollowCamera::look_at_middle(float, const Vector* p, Matrix* to) {
    if (flags & LooksElsewhere) return;
    const StackObject<Vector> way;
    *way = between(*p, middle);
    look_along(to, way.get());
}
void FollowCamera::look(float seconds, Vector* p, Matrix* to, int16_t*) {
    if (!(flags & LooksElsewhere)) look_at_middle(seconds, p, to);
}
uint8_t FollowCamera::tilt_by_stick(float seconds) {
    static const float kIdle = 0.300000012f, kRest = 1.42857146f, kLessThanNothing = -9.99999975e-06f;
    Commands& c = *camera->hero()->commands;
    if (flags & WaitsForLock && (is_held(c, kLockButton) || is_held(c, kOtherLockButton))) flags &= ~uint32_t(WaitsForLock);
    const bool still = stands_still();
    float stick = c.look_stick[1];
    if (invert_y) stick = float(x87(stick) * kMinus);
    x87 way = 0;
    if (zge::absolute(stick) > kIdle) {
        const int32_t sign = stick > kNothing ? 1 : stick < kLessThanNothing ? -1 : 0;
        way = (stick - x87(sign) * kIdle) * kRest;
    }
    if (way == 0) {
        if (!still) approach(&tilt, follow_tilt, float(x87(float(tilt_back_rate)) * seconds));
        return 0;
    }
    const float least = most_down, most = float(-x87(float(most_up)));
    const x87 wanted = way * float(tilt_rate) * seconds + tilt;
    if (!((wanted < least ? wanted : x87(least)) > most)) tilt = most;
    else tilt = wanted < least ? float(wanted) : least;
    return 1;
}
uint8_t FollowCamera::turn_by_stick(float seconds, Vector* p) {
    static const float kFrames = 15;
    float stick = camera->hero()->commands->look_stick[0];
    if (invert_x) stick = float(x87(stick) * kMinus);
    if (is_none(stick)) return 0;
    const float speed = from_preset & 1u << TurnSpeed ? preset().numbers[TurnSpeed]->value : turn_speed;
    const float degrees = float(x87(float(sensitivity)) * speed * stick * seconds * kFrames);
    if (is_none(degrees)) return 0;
    Vector way = between(middle, *p);
    zge::rotate_y(&way, &way, int16_t(whole(x87(degrees) * kPerDegree)));
    put(p, {float(x87(way.x) + middle.x), float(x87(way.y) + middle.y), float(x87(way.z) + middle.z), 0});
    return 1;
}
void FollowCamera::turn(float seconds, Vector* p, Matrix*, int16_t*) {
    const bool tilted = tilt_by_stick(seconds), turned = turn_by_stick(seconds, p), still = stands_still();
    if (turned || tilted || !still) approach(&radius, follow_radius, float(x87(float(radius_back_rate)) * seconds));
}
// The place is on a sphere around the middle, on the side where the camera is now.
void FollowCamera::place_on_sphere(float, Vector* to, uint32_t, const Matrix* m) {
    static const float kDownwards = -182.044449f;
    const Vector& ahead = m->row[2];
    int32_t around = 0;
    if (zge::square_root(x87(ahead.z) * ahead.z + x87(ahead.x) * ahead.x) > kNothing) around = whole(zge::arc_tangent(ahead.z, -x87(ahead.x)) * kPerRadian);
    Vector way{radius, 0, 0, 0};
    zge::rotate_z(&way, &way, int16_t(whole(x87(tilt) * kDownwards)));
    zge::rotate_y(&way, &way, int16_t(around));
    put(to, {float(x87(way.x) + middle.x), float(x87(way.y) + middle.y), float(x87(way.z) + middle.z), 0});
}
void FollowCamera::settle_middle(const Vector& before, float part) {
    const x87 x = x87(middle.x) - before.x, y = x87(middle.y) - before.y;
    const float z = float(x87(middle.z) - before.z), part_x = float(x * part);
    put(&wanted_middle, {float(x87(part_x) + before.x), float(y * part + before.y), float(x87(z) * part + before.z), 0});
}
void FollowCamera::choose_place(float seconds, Vector* p, Matrix* m, int16_t*) {
    static const float kIdle = 0.300000012f;
    constexpr uint32_t kMelee = 0x1e;
    Hero* const h = camera->hero();
    if (flags & IsKept) {
        const auto& stick = h->commands->look_stick;
        if (zge::absolute(stick[1]) > kIdle || !is_none(stick[0])) flags &= ~uint32_t(IsKept);
        put(p, kept_place);
        *m = kept_axes;
        return;
    }
    if (!has_dead_zone) {
        const Vector before = middle;
        camera->middle_on_ground(&middle);
        settle_middle(before, float(x87(float(middle_smoothing)) * seconds));
        if (smooths_middle || h->mover->state == kMelee) put(&middle, wanted_middle);
    } else {
        dead_zone->update(seconds, camera.get());
        put(&wanted_middle, dead_zone->place);
        put(&middle, wanted_middle);
    }
    const bool teleported = camera->since_teleport != 0;
    if (teleported) damper.rate = teleport_damping;
    damper.follow(seconds, &middle, teleported);
    const StackObject<Vector> to;
    place_on_sphere(seconds, to.get(), guest::to_guest(h), m);
    put(p, *to);
}
// Goes there evenly. Without the stick or the buttons of the lock it follows at once along its own x axis.
void FollowCamera::move(float seconds, Vector* p, Matrix*, int16_t*) {
    static const float kSpeed = 8;
    Vector way = between(place, *p);
    x87 x = way.x;
    Commands& c = *camera->hero()->commands;
    if (is_held(c, kLockButton) || is_held(c, kOtherLockButton) || !is_none(c.look_stick[0])) {
        const Vector& right = axes.row[0];
        const x87 along = x87(way.z) * right.z + x87(way.y) * right.y + x87(way.x) * right.x;
        const float y = float(along * right.y), z = float(along * right.z);
        put(&place, {float(along * right.x + place.x), float(x87(y) + place.y), float(x87(z) + place.z), 0});
        x = x87(p->x) - place.x;
        way.y = float(x87(p->y) - place.y);
        way.z = float(x87(p->z) - place.z);
    }
    put(&velocity, {float(x * kSpeed), float(x87(way.y) * kSpeed), float(x87(way.z) * kSpeed), 0});
    put(p, {float(x87(seconds) * velocity.x), float(x87(seconds) * velocity.y), float(x87(seconds) * velocity.z), 0});
    put(p, {float(x87(p->x) + place.x), float(x87(place.y) + p->y), float(x87(place.z) + p->z), 0});
}

// ---- walls ------------------------------------------------------------------------------------------------------------------------------
// Before the first wall between the middle and the camera.
void FollowCamera::avoid_walls(float seconds, Vector* p, Matrix* m, int16_t*) {
    static const float kNearest = 0.200000003f;
    const StackObject<Ray> ray;
    ray->from = {middle.x, middle.y, middle.z, 0};
    ray->to = {p->x, p->y, p->z, 0};
    ray->filters[0] = 1;
    ray->filter = 6;
    if (Caster* const c = camera->caster.get()) {
        c->prepare(&ray->from, &ray->to);
        c->cast(ray.get());
    }
    Caster* const c = camera->caster.get();
    sort_ray_hits(c);
    const int32_t count = c->found.count;
    const StackObject<Vector> way, whole_way;
    const auto is_wall = [&](const RayHits::Hit& hit) {
        Collidable* const what = hit.what.get();
        const uint32_t data = object_behind(what);
        const bool solid = !data || !lets_camera_through(data);
        if (what) {
            const auto* const e = guest::ptr<Entity>(entity_of(what));
            if (!solid || camera->follows(e) || what->kind == Collidable::Phantom) return false;
        } else if (!solid) return false;
        *way = between(middle, *p);
        put(whole_way.get(), *way);
        scale(way.get(), hit.hit.distance);
        return square(*way) > kNearest;
    };
    int32_t i = 0;
    while (i < count && !is_wall(c->found.data.get()[i])) ++i;
    if (i >= count) return;
    if (camera->hero() && camera->since_teleport != 0)
        zge::rotate_y(way.get(), whole_way.get(), int16_t(whole(x87(float(teleport_turn_rate)) * seconds * kPerDegree)));
    const x87 z = x87(way->z) + middle.z;
    put(p, {float(x87(way->x) + middle.x), float(x87(way->y) + middle.y), float(z), 0});
    const StackObject<Vector> back;
    *back = {float(x87(middle.x) - p->x), float(x87(middle.y) - p->y), float(x87(middle.z) - z), 0};
    look_along(m, back.get());
}
// The same with a sphere: it stays as far away from the walls as the sphere is thick. 0: nothing was there.
uint32_t FollowCamera::push_out_of_walls(float, Vector* p, Matrix* m) {
    const Vector from = middle;
    const StackObject<SphereWay> w;
    const StackObject<Vector> start, nearest, moved, back;
    *start = {from.x, from.y, from.z, 0};
    w->way.to = {p->x, p->y, p->z, 0};
    if (!send_sphere(phantom.get(), start.get(), w.get())) {
        w->contacts.end();
        return 0;
    }
    sort_contacts(&w->contacts);
    const uint32_t count = uint32_t(w->contacts.found.count);
    const auto length = [](x87 x, x87 y, x87 z) { return zge::square_root(x * x + z * z + y * y); };
    for (uint32_t i = 0; i < count; ++i) {
        const ContactPoint& c = w->contacts.found.data.get()[i];
        const uint32_t data = object_behind(c.other.get());
        if (!data || lets_camera_through(data)) continue;
        if (camera->follows(guest::ptr<Entity>(entity_of(c.other.get())))) continue;
        const float x = float(x87(c.place.x) - middle.x), least = least_wall_distance;
        const x87 y = x87(c.place.y) - middle.y, z = x87(c.place.z) - middle.z;
        if (!(x87(least) * least < x87(x) * x + z * z + y * y)) continue;
        const float thick = sphere_radius;
        closest_on_segment(nearest.get(), start.get(), p, &c.place);
        if (length(x87(nearest->x) - c.place.x, x87(nearest->y) - c.place.y, x87(nearest->z) - c.place.z) > thick) continue;
        zge::add_scaled(moved.get(), &c.place, &c.normal, thick);
        put(p, *moved);
        if (only_nearest_wall) break;
    }
    *back = between(*p, middle);
    look_along(m, back.get());
    w->contacts.end();
    return 1;
}

// ---- Iceman's flight --------------------------------------------------------------------------------------------------------------------
namespace {
x87 part_of(x87 v) { return v < kOne ? v > kZero ? v : x87(kZero) : x87(kOne); }
Vector turned(const Vector& v, const Matrix& by) { // the last row first
    const auto number = [&](float Vector::* k) { return float(x87(v.z) * by.row[2].*k + x87(v.y) * by.row[1].*k + x87(v.x) * by.row[0].*k); };
    return {number(&Vector::x), number(&Vector::y), number(&Vector::z), 0};
}
Vector mixed(const Vector& from, const Vector& to, x87 part) {
    const auto number = [&](float Vector::* k) { return float((x87(to.*k) - from.*k) * part + from.*k); };
    return {number(&Vector::x), number(&Vector::y), number(&Vector::z), 0};
}
}
FlightCamera* FlightCamera::construct_flight(GameCamera* c, Hero* h) {
    start_as(c, 0x80);
    table = kFlightCameraTable;
    hero = keep(h);
    jumps = 0;
    time = 0;
    smoothing = flight_smoothing;
    phantom = {};
    centre = look = offset = last_look = last_offset = {};
    phantom = keep(make_sphere_phantom(kSphereOfFlight));
    return this;
}
void FlightCamera::destroy_flight() {
    table = kFlightCameraTable;
    end_phantom(&phantom);
    destroy_camera_behaviour(guest::to_guest(this));
}
template <port::addr Table> FlightCamera* FlightCamera::release_flight(uint32_t how) {
    table = Table;
    destroy_flight();
    if (how & 1) zge::operator_delete(this);
    return this;
}
template FlightCamera* FlightCamera::release_flight<kFlightCameraTable>(uint32_t);
template FlightCamera* FlightCamera::release_flight<kTurnCameraTable>(uint32_t);
template FlightCamera* FlightCamera::release_flight<kFlyCameraTable>(uint32_t);
void FlightCamera::begin_flight() {
    port::virtual_call<void>(this, 6);             // read_view
    time = 0;
    jumps = 0;
}
void FlightCamera::jump_there() {
    jumps = 1;
    smoothing = flight_smoothing;
}
void FlightCamera::update_flight(float seconds, Vector* place, Matrix* axes, int16_t* angle) {
    time = float(x87(seconds) + time);
    if (const Vector* const p = hero->position()) put(&centre, *p);
    centre.y = float(x87(centre.y) - float(flight_height));
    *angle = int16_t(whole(x87(float(flight_angle)) * kPerDegree));
    put(&offset, last_offset);
    put(&look, last_look);
    for (uint32_t step = 7; step <= 9; ++step) port::virtual_call<void>(this, step, seconds);
    put(place, {float(x87(offset.x) + centre.x), float(x87(offset.y) + centre.y), float(x87(offset.z) + centre.z), 0});
    const StackObject<Vector> way;
    *way = between(offset, look);
    if (!is_none(float(square(*way)))) look_along(axes, way.get());
    put(&last_offset, offset);
    put(&last_look, look);
    jumps = 0;
}
void FlightCamera::read_view() {
    static const float kNearest = 0.100000001f;
    if (const Vector* const p = hero->position()) put(&centre, *p);
    centre.y = float(x87(centre.y) - float(flight_height));
    const StackMatrix axes;
    camera->read_orientation(axes.get());
    const float unset = port::undefined_number();
    Vector now{unset, unset, unset, 0};
    if (const Vector* const p = camera->position()) put(&now, *p);
    put(&last_offset, between(centre, now));
    put(&offset, last_offset);
    const Vector& ahead = axes.get()->row[2];
    const x87 behind = -(x87(ahead.y) * last_offset.y + x87(ahead.z) * last_offset.z + x87(ahead.x) * last_offset.x);
    const x87 distance = behind > kNearest ? behind : x87(kNearest);
    put(&last_look, {float(ahead.x * distance), float(ahead.y * distance), float(ahead.z * distance), 0});
    put(&last_look, {float(x87(last_look.x) + last_offset.x), float(x87(last_look.y) + last_offset.y), float(x87(last_look.z) + last_offset.z), 0});
    put(&look, last_look);
}
void FlightCamera::approach(float seconds) {
    static const float kQuicker = 1.5f;
    if (jumps) return;
    const x87 part = part_of(x87(seconds) * smoothing);
    put(&look, mixed(last_look, look, part));
    put(&offset, mixed(last_offset, offset, part));
    smoothing = float((x87(float(flight_smoothing)) - smoothing) * part_of(x87(seconds) * kQuicker) + smoothing);
}
void FlightCamera::avoid_walls(float) {
    static const float kNearest = 0.300000012f;
    const auto length_of = [&] { return x87(offset.x) * offset.x + x87(offset.y) * offset.y + x87(offset.z) * offset.z; };
    if (is_none(float(length_of()))) return;
    const float length = float(zge::square_root(length_of()));
    Vector way = offset;
    if (is_none(length)) put(&way, guest::ref<const Vector>(kArmDown));
    else scale(&way, kOne / length);
    const StackObject<SphereWay> w;
    const StackObject<Vector> from;
    *from = {look.x + centre.x, look.y + centre.y, look.z + centre.z, 0};
    w->way.to = {offset.x + centre.x, offset.y + centre.y, offset.z + centre.z, 0};
    if (send_sphere(phantom.get(), from.get(), w.get())) {
        sort_contacts(&w->contacts);
        const uint32_t count = uint32_t(w->contacts.found.count);
        for (uint32_t i = 0; i < count; ++i) {
            const ContactPoint& c = w->contacts.found.data.get()[i];
            const uint32_t data = object_behind(c.other.get());
            if (!data || lets_camera_through(data)) continue;
            if (guest::ptr<Entity>(entity_of(c.other.get())) == camera->target(0)) continue;
            const auto free = [&](float Vector::* k) { return kSphereOfFlight * c.normal.*k + c.place.*k; };
            put(&offset, {free(&Vector::x), free(&Vector::y), free(&Vector::z), 0});
            put(&offset, between(centre, offset));
            const x87 along = x87(way.z) * offset.z + x87(way.y) * offset.y + x87(way.x) * offset.x;
            put(&offset, way);
            scale(&offset, along > kNearest ? along : x87(kNearest));
            break;
        }
    }
    w->contacts.end();
}
TurnCamera* TurnCamera::construct_turn(GameCamera* c, Hero* h) {
    construct_flight(c, h);
    table = kTurnCameraTable;
    const Mover& m = *hero->mover;
    if (const Vector* const p = c->position()) put(&from, *p);
    put(&to, {turn_x, float(-x87(float(turn_y))), float(-x87(float(turn_z))), 0});
    if (hero->commands->notes[1][1]) to.x = float(x87(to.x) * kMinus);
    put(&to, turned(to, m.axes));
    to.y = float(x87(to.y) - float(flight_height));
    put(&to, {float(x87(to.x) + m.place.x), float(x87(to.y) + m.place.y), float(x87(to.z) + m.place.z), 0});
    return this;
}
void TurnCamera::choose(float) {
    static const float kPerTime = 1.33333337f;
    look = {};
    put(&now, mixed(from, to, part_of(x87(time) * kPerTime)));
    put(&offset, between(centre, now));
}
FlightCamera* construct_fly_camera(FlightCamera* f, GameCamera* c, Hero* h) {
    f->construct_flight(c, h);
    f->table = kFlyCameraTable;
    return f;
}
FlightCamera* construct_reverse_camera(FlightCamera* f, GameCamera* c, Hero* h) {
    f->construct_flight(c, h);
    f->table = kReverseCameraTable;
    return f;
}
// In front of him, looking back.
void choose_place_ahead(FlightCamera* f, float) {
    static const float kNoSide = 0, kNearest = 0.100000001f;
    const StackMatrix axes;
    port::virtual_call<void>(f->hero.get(), 14, axes.get());
    const Vector &side = axes.get()->row[0], &up = axes.get()->row[1], &ahead = axes.get()->row[2];
    const x87 back = -x87(float(reverse_y)), forward = x87(float(reverse_z));
    const auto part = [&](float Vector::* k) { return float((forward * (ahead.*k) + back * (up.*k)) + x87(side.*k) * kNoSide); };
    f->offset.x = part(&Vector::x);
    f->offset.y = part(&Vector::y);
    f->offset.z = part(&Vector::z);
    const Vector behind{-ahead.x, -ahead.y, -ahead.z, 0};
    x87 distance = -(x87(behind.z) * f->offset.z + x87(behind.y) * f->offset.y + x87(behind.x) * f->offset.x);
    if (!(distance > kNearest)) distance = kNearest;
    f->look.x = float(float(x87(behind.x) * distance) + x87(f->offset.x));
    f->look.y = float(float(x87(behind.y) * distance) + x87(f->offset.y));
    f->look.z = float(float(x87(behind.z) * distance) + x87(f->offset.z));
}
// The faster he is the farther behind. As long as he has chosen a target the camera shows both.
void choose_place_behind(FlightCamera* f, float) {
    constexpr uint32_t kChosenTarget = 23;
    const Mover& m = *f->hero->mover;
    auto& commands = *static_cast<IcemanCommands*>(f->hero->commands.get());
    const float fast = guest::ref<float>(guest::to_guest(&m) + 0x204);
    const auto by_speed = [&](float slow_, float fast_) { return (x87(fast_) - slow_) * fast + slow_; };
    put(&f->offset, {0, float(-by_speed(slow_y, fast_y)), float(-by_speed(slow_z, fast_z)), 0});
    auto* const target = port::virtual_call<Targetable*>(&commands.targets, kChosenTarget);
    if (target && commands.locked) {
        f->look = {};
        const StackObject<Vector> there, way;
        const StackMatrix view;
        target->read_place(there.get());
        *way = between(f->centre, *there);
        if (is_none(float(square(*way)))) commands.aim_in_world(view.get());
        else look_along(view.get(), way.get());
        put(&f->offset, turned(f->offset, *view.get()));
        return;
    }
    put(&f->offset, turned(f->offset, m.axes));
    f->look = {};
}
} // namespace xmn::heroes
