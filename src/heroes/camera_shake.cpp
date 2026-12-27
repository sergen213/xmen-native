#include "heroes/camera.h"
#include "heroes/geometry.h"
#include "heroes/original_cameras.h"

namespace xmn::heroes {
using namespace original;
using namespace geometry;
namespace {
const float kZero = 0, kOne = 1;
int32_t whole(x87 v) { return int32_t(float(v)); }
}
CameraOptions& camera_options() {
    static CameraOptions options;
    return options;
}
// ---- shaking ----------------------------------------------------------------------------------------------------------------------------
ShakeCamera* ShakeCamera::construct(float seconds, float frequency_x, float frequency_y, float frequency_z, float x, float y, float z, float look_distance_) {
    static const float kPerState = 4.65661287e-10f, kRound = 360;
    table = kShakeTable;
    look_distance = float(zge::absolute(look_distance_));
    left = float(zge::absolute(seconds));
    time = 0;
    axes[0] = {frequency_x, x, 0, 0};
    axes[1] = {frequency_y, y, 0, 0};
    axes[2] = {frequency_z, z, 0, 0};
    for (Axis& a : axes) a.phase = float(x87(int32_t(next_random() & 0x7fffffff)) * kPerState * kRound);
    return this;
}
void ShakeCamera::swing(uint32_t axis) {
    static const float kRound = 360, kNothing = 9.99999975e-06f, kPerDegree = 182.044449f, kPerUnit = 9.58738019e-05f;
    Axis& a = axes[axis];
    float degrees = float((x87(time) * kRound + a.phase) * a.frequency);
    if (zge::absolute(degrees) < kNothing) degrees = 1.99999995e-05f;
    const float angle = float(x87(int32_t(int16_t(whole(x87(degrees) * kPerDegree)))) * kPerUnit);
    const x87 sine = zge::sine(angle);
    a.value = float(a.amplitude / (x87(degrees) / a.frequency) * sine);
}
void ShakeCamera::shake(GameCamera*, CameraBehaviour* b, float seconds, Vector* place, Matrix* view, int16_t*) {
    if (!(left > 0)) {
        b->remove(this);
        port::virtual_call<void>(this, 0, 1u);
        return;
    }
    const Vector place_before = *place;
    const Matrix view_before = *view;
    const Vector& ahead = view->row[2];
    const float ahead_y = float(x87(look_distance) * ahead.y), ahead_z = float(x87(look_distance) * ahead.z);
    const Vector to{float(x87(look_distance) * ahead.x + place->x), float(x87(ahead_y) + place->y), float(x87(ahead_z) + place->z), 0};
    time = float(x87(seconds) + time);
    for (uint32_t i = 0; i < std::size(axes); ++i) swing(i);
    const x87 y = x87(axes[1].value) + place->y, z = x87(axes[2].value) + place->z;
    put(place, {float(x87(axes[0].value) + place->x), float(y), float(z), 0});
    const StackObject<Vector> way;
    *way = {float(x87(to.x) - place->x), float(to.y - y), float(to.z - z), 0};
    look_along(view, way.get());
    left = float(x87(left) - seconds);

    const float part = camera_options().shake;
    if (part == 1) return;
    const auto mix = [part](float before, float after) { return before + (after - before) * part; };
    put(place, {mix(place_before.x, place->x), mix(place_before.y, place->y), mix(place_before.z, place->z), 0});
    for (int i = 0; i < 3; ++i) {
        Vector& row = view->row[i];
        const Vector& before = view_before.row[i];
        put(&row, {mix(before.x, row.x), mix(before.y, row.y), mix(before.z, row.z), 0});
        make_unit(&row);
    }
}

// ---- beside the hero --------------------------------------------------------------------------------------------------------------------
SlidingCamera* SlidingCamera::construct(GameCamera* c, const Vector* offset_) {
    start_as(c, 0x80);
    table = kSlidingCameraTable;
    put(&offset, *offset_);
    return this;
}
SlidingCamera* SlidingCamera::release_sliding(uint32_t how) {
    table = kSlidingCameraTable;
    destroy_camera_behaviour(guest::to_guest(this));
    if (how & 1) zge::operator_delete(this);
    return this;
}
void SlidingCamera::begin_sliding() { read_place_of(camera.get(), &last); }
void SlidingCamera::slide(float seconds, Vector* place, Matrix* axes, int16_t*) {
    static const float kSpeed = 15;
    const float unset = port::undefined_number();
    Vector from{unset, unset, unset, 0};
    if (const Vector* const p = camera->hero()->position()) put(&from, *p);
    put(place, {float(x87(from.x) + offset.x), float(x87(from.y) + offset.y), float(x87(from.z) + offset.z), 0});
    x87 x = x87(place->x) - last.x;
    float y = float(x87(place->y) - last.y), z = float(x87(place->z) - last.z);
    const float distance = float(zge::square_root(x87(z) * z + x87(y) * y + x * x));
    const x87 step = x87(seconds) * kSpeed;
    if (!(step > kZero)) return;
    if (distance > 0) {
        const x87 wanted = x87(float(step)) / distance, part = wanted < kOne ? wanted > kZero ? wanted : x87(kZero) : x87(kOne);
        x *= part;
        y = float(y * part);
        z = float(z * part);
    }
    put(place, {float(x + last.x), float(x87(y) + last.y), float(x87(z) + last.z), 0});
    put(&last, *place);
    const StackObject<Vector> way;
    *way = between(*place, from);
    if (!(x87(way->z) * way->z + x87(way->y) * way->y + x87(way->x) * way->x > kZero)) put(way.get(), offset);
    look_along(axes, way.get());
}
} // namespace xmn::heroes
