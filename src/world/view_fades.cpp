#include "world/view_fades.h"
#include "world/cut_scene.h"
#include "world/game_state.h"
#include "world/program.h"
#include "zge/xml.h"
#include <bit>

namespace xmn::world {
namespace {
namespace old = original;
addr target_of(void* camera) { return old::skeleton_of(port::virtual_call<addr>(camera, 6)); } // what the camera's object shows: the camera of the engine
// One step towards the goal; false if there was nothing to do.
bool approach(float& now, float& speed, float goal, x87 dt, bool may_stand_at_goal) {
    const bool rises = speed > 0;
    if (!rises && !(speed < 0)) return false;
    if (rises ? !(now < goal || (may_stand_at_goal && now == goal)) : !(now > goal || (may_stand_at_goal && now == goal))) return false;
    const x87 next = dt * speed + now;
    now = next;
    if (may_stand_at_goal ? (rises ? next >= goal : next <= goal) : (rises ? next > goal : next < goal)) {
        now = goal;
        speed = 0;
    }
    return true;
}
}
// ---- the event of a scene
FadeHeroEvent* FadeHeroEvent::construct(FadeHeroEvent* e, addr track, float frame, uint32_t name, float goal, float seconds) {
    e->track = track;
    e->frame = frame;
    e->name = name;
    e->key = name ? name : std::bit_cast<uint32_t>(frame);
    e->seconds = seconds;
    e->goal = goal;
    e->table = old::kFadeHeroEventTable;
    return e;
}
FadeHeroEvent* FadeHeroEvent::read(addr track, zge::XmlDocument* xml) {
    uint32_t name = 0;
    float frame, goal = 0, seconds = 0;
    zge::read_name(xml, "event", 0, &name, nullptr);
    zge::read_range(xml, "frame", 0, &frame, nullptr);
    zge::read_range(xml, "targetAlpha", 0, &goal, nullptr);
    zge::read_range(xml, "duration", 0, &seconds, nullptr);
    return construct(static_cast<FadeHeroEvent*>(take(old::fade_hero_events())), track, frame, name, goal, seconds);
}
FadeHeroEvent* FadeHeroEvent::destroy(FadeHeroEvent* e, uint32_t with_memory) {
    e->table = old::kSceneEventTable;
    if (with_memory & 1) give(old::fade_hero_events(), e);
    return e;
}
// ---- the camera
void ViewAngle::reset() { old::view_angle() = {0, 1, 0, 60, 0, 0, 0}; }
void ViewAngle::stop() { old::view_angle().runs = 0; }
uint32_t ViewAngle::is_running() { return old::view_angle().runs; }
void set_view_angle(void* camera, float degrees) {
    const auto steps = int32_t(float(degrees * x87(kStepsPerDegree)));
    old::set_camera_angle(port::virtual_call<addr>(camera, 6), steps);
}
void ViewAngle::update(float dt) {
    ViewAngle& v = old::view_angle();
    void* const camera = guest::ptr(old::camera());
    if (v.starts) {
        const auto steps = int16_t(old::angle_of_camera(target_of(camera)));
        v.starts = 0;
        v.usual = steps * x87(kDegreesPerStep);
    }
    if (!v.runs) return;
    if (v.speed == 0 && v.ends) v.runs = v.ends = 0;
    if (approach(v.now, v.speed, v.goal, dt, false)) set_view_angle(camera, v.now);
}
// ---- the hero
void HeroFade::reset() { old::hero_fade() = {0, 0, 255, 0, 0, 0, 0, 255}; }
void HeroFade::stop() { old::hero_fade().runs = 0; }
uint32_t HeroFade::is_running() { return old::hero_fade().runs; }
uint8_t set_colour_byte(uint32_t, uint8_t* colours, uint8_t value, uint32_t index) { return std::exchange(colours[index + 0x1c], value); }
void HeroFade::update() {
    constexpr uint32_t kColours = 0x130;
    HeroFade& f = old::hero_fade();
    if (!f.runs || old::program_mode() != ProgramMode::Level) return;
    if (f.speed == 0 && f.ends) f.runs = f.ends = 0;
    auto* const hero = static_cast<AIEntity*>(old::player_character(0));
    if (!hero) return;
    const addr look = old::look_of(hero);
    if (approach(f.now, f.speed, f.goal, float(time_step()), true)) set_colour_byte(look, guest::ptr<uint8_t>(look + kColours), uint8_t(int32_t(f.now)), 0);
}
void HeroFade::start(float goal, float seconds) {
    HeroFade& f = old::hero_fade();
    if (old::program_mode() != ProgramMode::Level) return;
    f.goal = goal;
    f.ends = goal == 255;
    if (old::player_character(0)) {
        const x87 way = x87(f.goal) - f.now;
        f.speed = seconds == 0 ? way : way / seconds;
        f.runs = 1;
    }
    f.saved_now = f.now;
    f.saved_speed = f.speed;
    f.saved_ends = f.ends;
}
void fade_hero(FadeHeroEvent* e, uint32_t) { HeroFade::start(e->goal, e->seconds); }

// ---- behaviours of the camera
void pass_reset_to_camera(void* behavior) { old::look_from_behind(static_cast<CameraBehavior*>(behavior)->camera); }
void destruct_camera_behavior(void* behavior) {
    struct Behavior : CameraBehavior { original::PhysicsArray helpers; };
    auto* const b = static_cast<Behavior*>(behavior);
    b->table = old::kCameraBehaviorTable;
    while (b->helpers.count > 0) {
        void* const last = guest::ptr(b->helpers.items.get()[--b->helpers.count]);
        port::virtual_call<void>(last, 4, b);
        port::virtual_call<void>(last, 0, 1);
    }
    if (!(b->helpers.room & 0x80000000)) old::release_physics(b->helpers.items.value, (b->helpers.room & 0x3fffffff) * 4);
}
addr current_camera_behavior(addr camera) { return old::camera_behavior(camera); }
} // namespace xmn::world
