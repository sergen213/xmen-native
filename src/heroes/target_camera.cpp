// Cameras that Nightcrawler's targets and teleports use.
#include "heroes/camera_tools.h"
#include "heroes/hero_parts.h"

namespace xmn::heroes {
using namespace original;
using namespace camera_tools;
namespace {
// Without a direction to the target it takes that of the view, and when this looks straight down that of the hero.
// true: `way` already is one.
bool replace_level(Vector* way, float* length, const Vector& view, const Vector& hero) {
    way->x = view.x;
    way->z = view.z;
    *length = level_length(*way);
    if (!is_none(*length)) return false;
    put(way, hero);
    return true;
}
}
// ---- both in the picture ----------------------------------------------------------------------------------------------------------------
TargetCamera* TargetCamera::construct_target(GameCamera* c) {
    construct_follow(c, 0x80);
    table = kTargetCameraTable;
    set_only_1e0 = 0;
    set_only_1e4 = 30;
    return this;
}
TargetCamera* TargetCamera::release_target(uint32_t how) {
    table = kTargetCameraTable;
    destroy_follow();
    if (how & 1) zge::operator_delete(this);
    return this;
}
void TargetCamera::update_target(float seconds, Vector* p, Matrix* m, int16_t* angle_) { update_with(seconds, p, m, angle_, true); }
void TargetCamera::jump_there() {
    flags |= WaitsForLock;
    const x87 down = usual_pitch();
    set_only_1e0 = 0;
    set_only_1e4 = 30;
    pitch = float(down);
}
// The middle moves from the hero towards the target, at most 1.1 metres, and the camera is behind it on the line of both.
void TargetCamera::choose_place_for_both(float seconds, Vector* p, Matrix*, int16_t*) {
    static const float kPart = 0.25f, kMost = 1.10000002f, kSpeed = 7.5f;
    Hero* const h = camera->hero();
    const Vector before = middle;
    const Mover& m = *h->mover;
    put(&middle, m.place);
    const float hero_height = float(camera->height_of_hero());
    middle.y = float(x87(middle.y) - hero_height);
    put(p, place);
    if (Targetable* const target = chosen_target(h)) {
        const StackObject<Vector> there;
        target->read_place(there.get());
        Vector way = between(middle, *there);
        float length = float(zge::square_root(x87(way.z) * way.z + x87(way.x) * way.x + x87(way.y) * way.y));
        x87 up;
        const auto make_unit_with = [&](x87 y) {
            const x87 part = kOne / length;
            const float kept = float(part);
            way.x = float(part * way.x);
            up = kept * y;
            way.z = float(x87(way.z) * kept);
        };
        if (!is_none(length)) make_unit_with(way.y);
        else if (replace_level(&way, &length, axes.row[2], m.axes.row[2])) up = way.y;
        else make_unit_with(kZero);
        const float raised = float(up + up);
        const x87 reach = x87(length) * kPart, there_part = reach < kMost ? reach : x87(kMost);
        const float x = float(x87(way.x) * there_part), y = float(there_part * up);
        const x87 z = x87(way.z) * there_part;
        put(&middle, {float(x87(x) + middle.x), float(x87(y) + middle.y), float(z + middle.z), 0});

        length = level_length(way);
        if (!is_none(length) || !replace_level(&way, &length, axes.row[2], m.axes.row[2])) {
            const x87 part = kOne / length;
            put(&way, {float(part * way.x), float(kZero * part), float(part * way.z), 0});
        }
        scale(&way, -distance());
        const Vector& above = guest::ref<const Vector>(kUp);
        const x87 over = height() - hero_height + raised;
        const float up_y = float(over * above.y), up_z = float(over * above.z);
        const x87 at_x = over * above.x + way.x, at_y = x87(way.y) + up_y;
        const float at_z = float(x87(way.z) + up_z);
        put(p, {float(at_x + middle.x), float(at_y + middle.y), float(x87(at_z) + middle.z), 0});
    }
    settle_middle(before, float(x87(seconds) * kSpeed));
    put(&middle, wanted_middle);
}
// On a circle around the middle, faster when the target is far away.
void TargetCamera::turn_to_target(float seconds, Vector* p, Matrix*, int16_t*) {
    static const float kFar = 2.5999999f, kStill = 0.00999999978f, kLessThanNothing = -9.99999975e-06f, kTurnSpeed = 6.80000019f, kSpeed = 8;
    float quick = 1;
    if (Targetable* const target = chosen_target(camera->hero())) {
        const StackObject<Vector> there;
        target->read_place(there.get());
        const x87 x = x87(there->x) - middle.x, z = x87(there->z) - middle.z;
        const float away = float(zge::square_root(z * z + x * x));
        if (!(away / (distance() * kFar) > kOne)) quick = float(away / (distance() * kFar));
    }
    const Vector around = middle;
    const StackObject<Vector> wanted, now;
    *wanted = {float(x87(p->x) - around.x), 0, float(x87(p->z) - around.z), 0};
    *now = {float(x87(place.x) - around.x), 0, float(x87(place.z) - around.z), 0};
    const float now_length = float(zge::square_root(x87(now->x) * now->x + x87(now->z) * now->z)), wanted_length = level_length(*wanted);
    if (!is_none(wanted_length) && !is_none(now_length)) {
        scale(wanted.get(), kOne / wanted_length);
        scale(now.get(), kOne / now_length);
        const float degrees = float(zge::absolute(degrees_of_cosine(x87(now->y) * wanted->y + x87(now->x) * wanted->x + x87(wanted->z) * now->z)));
        if (zge::absolute(degrees) > kStill) {
            const x87 side = x87(wanted->x) * now->z - x87(now->x) * wanted->z;
            const int32_t sign = side > kNothing ? 1 : side < kLessThanNothing ? -1 : 0;
            if (sign) {
                const float step = float(x87(sign) * degrees * quick * seconds * kTurnSpeed);
                // When this would be too far the original turns by the whole angle, but always to the same side.
                const float turned = zge::absolute(step) > float(zge::absolute(degrees)) ? degrees : step;
                zge::rotate_y(wanted.get(), now.get(), int16_t(whole(x87(turned) * kPerDegree)));
            }
        }
    }
    const x87 height_ = p->y, far = (x87(wanted_length) - now_length) * seconds * kSpeed + now_length;
    const float z = float(x87(wanted->z) * far);
    put(p, {float(x87(wanted->x) * far + around.x), 0, float(x87(z) + around.z), 0});
    p->y = float((height_ - place.y) * seconds * kSpeed + place.y);
}
void TargetCamera::look_at_both(float, Vector* p, Matrix* to, int16_t*) {
    *to = kStraight;
    const StackObject<Vector> way;
    *way = between(*p, middle);
    if (!is_none(float(square(*way)))) look_along(to, way.get());
}

// ---- beside the hero --------------------------------------------------------------------------------------------------------------------
BesideCamera* BesideCamera::construct_teleport(GameCamera* c, uint8_t priority_) {
    start_as(c, priority_);
    flags &= ~1u;
    table = kBesideCameraTable;
    read_start(c);
    table = kTeleportCameraTable;
    has_swung = 0;
    waits = swing_delay;
    return this;
}
BesideCamera* BesideCamera::release_beside(uint32_t how) {
    table = kBesideCameraTable;
    destroy_camera_behaviour(guest::to_guest(this));
    if (how & 1) zge::operator_delete(this);
    return this;
}
Vector BesideCamera::place_of_hero() {
    const float unset = port::undefined_number();
    Vector p{unset, unset, unset, 0};
    if (const Vector* const at = camera->hero()->position()) put(&p, *at);
    if (flags & 1) p.y = fixed_height;
    return p;
}
void BesideCamera::read_start(GameCamera*) {
    if (const Vector* const p = camera->position()) put(&start, *p);
    camera->read_orientation(&axes);
    angle = uint16_t(angle_of_camera(skeleton(camera->model())));
    const Vector p = place_of_hero();
    const x87 y = p.y - camera->height_of_hero();
    put(&offset, {float(x87(start.x) - p.x), float(start.y - y), float(x87(start.z) - p.z), 0});
}
void BesideCamera::stay(float, Vector* place, Matrix* to, int16_t* angle_) {
    const Vector p = place_of_hero();
    const x87 y = p.y - camera->height_of_hero();
    put(place, {float(x87(p.x) + offset.x), float(y + offset.y), float(x87(p.z) + offset.z), 0});
    *to = axes;
    *angle_ = int16_t(angle);
}
void BesideCamera::swing(float seconds, Vector* place, Matrix* to, int16_t* angle_) {
    static const float kLessThanNothing = -9.99999975e-06f;
    Hero* const h = camera->hero();
    if (!(waits > kNothing) && !has_swung && !is_held(*h->commands, kLockButton) && !is_held(*h->commands, kOtherLockButton)) {
        const Vector& looks = h->mover->axes.row[2];
        const Vector now{float(-x87(offset.x)), 0, float(-x87(offset.z)), 0};
        Vector ahead{looks.x, 0, looks.z, 0};
        const float now_length = level_length(now), ahead_length = level_length(ahead);
        if (is_none(now_length) || is_none(ahead_length)) has_swung = 1;
        else {
            scale(&ahead, kOne / ahead_length);
            const x87 part = kOne / now_length;
            const float all = float(zge::absolute(degrees_of_cosine(x87(now.z) * part * ahead.z + part * kZero * ahead.y + part * now.x * ahead.x)));
            const x87 step = x87(float(swing_speed)) * seconds;
            x87 turned = float(step);
            if (!(all - step > kNothing)) {
                has_swung = 1;
                turned = all;
            }
            const Vector& right = axes.row[0];
            const x87 side = x87(ahead.z) * right.z + x87(ahead.y) * right.y + x87(ahead.x) * right.x;
            if (side < kLessThanNothing) turned = -turned;
            const int16_t steps = int16_t(whole(turned * kPerDegree));
            zge::rotate_y(&offset, &offset, steps);
            zge::turn_axes_y(&axes, &axes, steps);
        }
    }
    stay(seconds, place, to, angle_);
    if (waits > kNothing) waits = float(x87(waits) - seconds);
}
} // namespace xmn::heroes
