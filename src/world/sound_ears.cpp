#include "sounds/voices.h"
#include "world/sound_ears.h"
#include "world/geometry.h"
#include "zge/camera.h"

namespace xmn::world {
namespace {
namespace old = original;
bool is_camera(addr object) { return (guest::ref<uint32_t>(object) & 0x1f) == 5; }
const Vec& place_of(addr object) { return is_camera(object) ? *old::place_of_camera(object) : guest::ref<Vec>(object + 0x10); }
x87 about_length_of(float x, float y, float z) { return about_length(float(about_length(x, y)), z); }
Vec& last_place(Ears* e) { return guest::ref<Vec>(guest::to_guest(e->last_place)); }
enum Flag : uint8_t { HasPlace = 1, Hears = 2 };
}
uint8_t update_ears(Ears* e, float steps_per_second, uint8_t may_jump) {
    constexpr float kFar = 10, kFast = 500;
    if (!(e->flags & Hears)) return 0;
    uint8_t jumped = 0;
    if (const addr object = e->objects[2] ? e->objects[2] : e->objects[1] ? e->objects[1] : e->objects[0]) {
        const Vec& place = place_of(object);
        if (e->flags & HasPlace) {
            const Vec& last = last_place(e);
            const float x = x87(place.x) - last.x, y = x87(place.y) - last.y, z = x87(place.z) - last.z;
            jumped = about_length_of(x, y, z) > kFar;
            Local<Vec> velocity;
            velocity->x = x87(x) * steps_per_second, velocity->y = x87(y) * steps_per_second, velocity->z = x87(z) * steps_per_second;
            jumped |= about_length_of(velocity->x, velocity->y, velocity->z) > kFast;
            if (may_jump && jumped) *velocity = {};
            xmn::sounds::set_ears_velocity(e->number, reinterpret_cast<const zge::Vector*>(&*velocity));
        }
        e->flags |= HasPlace;
        last_place(e) = place;
    }
    if (!(may_jump && jumped))
        if (const addr object = e->objects[1] ? e->objects[1] : e->objects[2] ? e->objects[2] : e->objects[0]) xmn::sounds::place_ears(e->number, reinterpret_cast<const sounds::Place*>(&place_of(object)));
    // Without the first one the original means to take one of the others, but reads from address 0.
    if (const addr object = e->objects[0]) {
        Local<Matrix> axes;
        const Matrix* matrix = &*axes;
        if (is_camera(object)) matrix = old::matrix_of_camera(old::skeleton_of(object), 0);
        else set_axes(&*axes, *old::turn_of_figure(object));
        xmn::sounds::turn_ears(e->number, reinterpret_cast<const zge::Matrix*>(matrix));
    }
    return jumped;
}
void update_all_ears(float dt) {
    constexpr uint32_t kFirstSteps = 10, kPlayers = 4;
    enum Phase : uint32_t { Usual, Silent, Returns };
    uint32_t& steps = old::steps_of_ears();
    uint32_t& phase = old::phase_of_ears();
    if (steps++ < kFirstSteps) return;
    const float rate = dt == 0 ? 0 : float(1 / x87(dt));
    uint8_t mask = 0;
    zge::Link& all = old::all_ears();
    for (zge::Link* l = all.next.get(); l != &all; l = l->next.get()) {
        Ears* const e = guest::ptr<Ears>(guest::to_guest(l) - offsetof(Ears, link));
        if (e->flags & Hears) mask |= uint8_t(1 << e->number);
        const uint8_t fades = phase != Usual;
        if (const uint8_t jumped = update_ears(e, rate, fades); jumped && jumped != fades) {
            xmn::sounds::set_doppler_factor(0);
            xmn::sounds::forget_movement();
            old::ears_fade_effects() = !effects_fade();
            if (old::ears_fade_effects()) fade_effects(0, 1, -1);
            old::doppler_before_jump() = xmn::sounds::doppler_factor();
            phase = Silent;
        }
    }
    if (!effects_fade()) {
        if (phase == Silent) {
            if (old::ears_fade_effects()) fade_effects(1, 1, -1);
            phase = Returns;
        } else if (phase == Returns) {
            xmn::sounds::set_doppler_factor(old::doppler_before_jump());
            phase = Usual;
        }
    }
    for (uint32_t i = 0; i < kPlayers; ++i) xmn::sounds::switch_ears(i, (mask >> i & 1) != 0);
}
Ears* nearest_ears(const Vec* place, float* distance) {
    Ears* best = nullptr;
    *distance = 3.4028234663852886e38f;
    zge::Link& all = old::all_ears();
    for (zge::Link* l = all.next.get(); l != &all; l = l->next.get()) {
        Ears* const e = guest::ptr<Ears>(guest::to_guest(l) - offsetof(Ears, link));
        const Vec& at = *old::place_of_ears(e->number);
        const x87 length = about_length_of(x87(place->x) - at.x, x87(place->y) - at.y, x87(place->z) - at.z);
        if (length < *distance) {
            *distance = length;
            best = e;
        }
    }
    return best;
}
} // namespace xmn::world
