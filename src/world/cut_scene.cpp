#include "world/game_state.h"
#include "world/music.h"
#include "world/sound_files.h"
#include "world/sound_program.h"
#include "world/sound_marks.h"
#include "world/view_fades.h"
#include "world/pads.h"
#include "world/subtitles.h"
#include "world/cut_scene.h"
#include "world/geometry.h"
#include "world/objectives.h"
#include "zge/animation_player.h"
#include "zge/camera.h"
#include "zge/text.h"
#include "zge/runtime_types.h"

namespace xmn::world {
using zge::name_hash;
namespace {
namespace old = original;
namespace t = text;
enum GuiEvent : int32_t { Shows = 1, MenuRests = 5, MenuFadesOut = 6, MenuFadesIn = 7 };
constexpr uint32_t kFreezes = 0xabebc05, kThaws = 0xb2987a5, kWantsSteps = 0x59c6ea4, kLevelScreen = 7, kCutSceneState = 4;
CutScene& scene() { return old::cut_scene(); }
void* property(Gui* gui, const char* name) { return old::gui_property(gui, name); }
void set(Gui* gui, const char* name, int32_t value) { port::virtual_call<void>(property(gui, name), 2, value); }
void set(Gui* gui, const char* name, float value) { port::virtual_call<void>(property(gui, name), 3, value); }
bool is_true(Gui* gui, const char* name) { return port::virtual_call<int>(property(gui, name), 10) != 0; }
x87 number(Gui* gui, const char* name) { return port::virtual_call<x87>(property(gui, name), 11); }
void send(uint32_t message, void* data) { old::send_to_all(old::named_objects(), message, data); }
void* hero() { return old::player_character(0); }
void set_volumes(float to) {
    const int32_t on = to != 0;
    fade_effects(to, on, -1.0f);
    fade_scene_speech(to, on, -1.0f);
}
void set_volumes_sounds_first(float to) {
    const int32_t on = to != 0;
    fade_scene_speech(to, on, -1.0f);
    fade_effects(to, on, -1.0f);
}
void start_director(addr definition) {
    CutScene& s = scene();
    if (s.director) {
        old::delete_effect(s.director);
        s.director = 0;
    }
    const addr memory = old::effect_memory(0xb0);
    s.director = memory ? old::construct_effect(memory, definition, 1) : 0;
    guest::ref<uint32_t>(s.director + 0x3c) = 1;
    port::virtual_call<void>(guest::ptr(s.director), 3, 0);
}
}
void set_gui_number(Gui* gui, const char* name, float value) { set(gui, name, value); }
void set_scene_value_94(uint32_t v) { scene().value_94 = v; }
void set_scene_value_90(uint32_t v) { scene().value_90 = v; }
void set_keeps_passing(uint32_t v) { scene().keeps_passing = v; }
void set_fades(float out, float in, uint32_t now) {
    scene().fade_in = in;
    scene().fade_out = out;
    scene().fades_out_now = now;
}
void stop_all_shaking() {
    for (uint32_t i = 0; i < 4; ++i) {
        PadState& p = old::pads()[i];
        if (p.flags & 0x40) p.flags |= 2;
        else p.ignored = 0xffffffff;
    }
}
void freeze_hero(uint32_t on) {
    if (scene().runs) port::virtual_call<int>(hero(), 8, kFreezes, 0);
    port::virtual_call<int>(hero(), 8, on ? kFreezes : kThaws, 0);
}
void show_scene_figures(uint32_t on) {
    if (scene().runs) send(name_hash(0, "IGC_Enable"), nullptr);
    send(on ? name_hash(0, "IGC_Enable") : name_hash(0, "IGC_disable"), nullptr);
}
void quieten_for_cut_scene() {
    scene().is_quiet = 1;
    pause_music(1);
    set_volumes(0);
}
int step_during_scene(addr component, float* dt) {
    void* const c = guest::ptr(component);
    port::Temporary<uint32_t> wants;
    *wants = 1;
    port::virtual_call<int>(c, 8, kWantsSteps, &*wants);
    if (*wants) port::virtual_call<int>(c, 8, 0, dt);
    return 1;
}
void play_cut_scene(uint32_t name, uint32_t level_ends) {
    CutScene& s = scene();
    s.name = name;
    s.level_ends = level_ends;
    if (s.runs) return;
    s.director = 0;
    xmn::world::enter_state(kCutSceneState);
}
void set_frame_events(uint32_t kind, float size) {
    CutScene& s = scene();
    const old::Screen& screen = *old::screen();
    set(s.frame.get(), t::kScreenWidth, screen.width);
    set(s.frame.get(), t::kScreenHeight, screen.height);
    set(s.frame.get(), t::kSize, float(size * x87(screen.height)));
    static constexpr int32_t kEvents[4][2] = {{0x31, 0x31}, {0x32, 0x31}, {0x33, 0x34}, {0x35, 0x36}};
    if (kind < 4) s.frame_begins = kEvents[kind][0], s.frame_ends = kEvents[kind][1];
}
void set_frame_time(float seconds) {
    set(scene().frame.get(), t::kTime, float(seconds * x87(1000)));
    scene().frame_state = CutScene::FrameComes;
}
void blacken(uint32_t on) {
    Gui* const menu = scene().menu.get();
    for (const char* const corner : {static_cast<const char*>(t::kTopLeftAlpha), static_cast<const char*>(t::kTopRightAlpha), static_cast<const char*>(t::kBottomLeftAlpha), static_cast<const char*>(t::kBottomRightAlpha)})
        set(menu, corner, on ? 255 : 0);
    set(menu, t::kFadeScreenVisible, on ? 1 : 0);
}
int prepare_cut_scenes() {
    CutScene& s = scene();
    s.menu = {guest::to_guest(property(old::screen_gui(), t::kPauseMenu))};
    s.camera = old::camera();
    s.figure = port::virtual_call<addr>(guest::ptr(s.camera), 6);
    s.fading = CutScene::NoFade;
    s.fade_in = s.fade_out = 0;
    s.fades_out_now = 0;
    s.frame = {guest::to_guest(property(s.menu.get(), t::kCutSceneLetterBox))};
    s.frame_begins = s.frame_ends = -1;
    s.frame_state = CutScene::FrameRests;
    s.name = s.runs = s.was_skipped = s.is_quiet = 0;
    s.director = s.ears[0] = 0;
    s.place[0] = s.place[1] = s.place[2] = 0;
    s.cleared_4c = 0;
    s.axes = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
    return 1;
}
void look_for_skip(float) {
    constexpr uint32_t kStart = 0x4000;
    if (!is_held(kStart, 0) || !has_changed(kStart, 0)) return;
    CutScene& s = scene();
    if (!s.is_shown || s.was_skipped == 1) return;
    s.was_skipped = 1;
    if (s.director) old::finish_director(guest::ptr(s.director));
    quieten_for_cut_scene();
    s.fade_in = s.fade_out = 0;
    s.fading = CutScene::NoFade;
    if (!s.level_ends) blacken(1);
}
int begin_cut_scene() {
    CutScene& s = scene();
    s.runs = 1;
    s.was_skipped = s.is_quiet = s.is_shown = 0;
    old::gui_event(old::screen_gui(), 0);
    if (!s.keeps_passing) old::picture_passes_on() = 0;
    stop_all_shaking();
    uint32_t& hero_flag = guest::ref<uint32_t>(guest::to_guest(hero()) + 0xd74);
    old::saved_hero_flag() = hero_flag;
    hero_flag = 1;
    const auto figure = [&] { return port::virtual_call<addr>(guest::ptr(s.camera), 6); };
    s.camera_had_flag = guest::ref<uint32_t>(s.camera + 0x28) & 1;
    s.camera_option = guest::ref<uint8_t>(s.camera + 0x104);
    auto* const lens = guest::ptr<zge::Camera>(old::skeleton_of(figure()));
    old::saved_camera_angle() = int16_t(zge::angle(lens)) * x87(kDegreesPerStep);
    old::hide_radar();
    addr* const ears = ears_of_pad(0)->objects;
    s.ears[0] = ears[1];
    s.ears[1] = ears[0];
    s.ears[2] = ears[2];
    ears[1] = figure();
    ears[0] = figure();
    ears[2] = figure();
    pause_music(1);
    if (s.fade_in > 0) {
        s.fading = CutScene::FadesIn;
        set_volumes(0);
        blacken(1);
    } else stop_files(1, 0, 0);
    if (old::hero_kind() == 0) {
        // The claws of Wolverine make no noise any more.
        if (const addr wolverine = guest::to_guest(zge::dynamic_cast_to(hero(), old::kCharacterType, old::kWolverineType))) {
            guest::ref<uint8_t>(wolverine + 0xe78 + 0x30) &= 0xfe;
            const Vec* const place = port::virtual_call<const Vec*>(guest::ptr(wolverine), 13);
            SoundLoop::change(guest::ptr<SoundLoop>(wolverine + 0xe78), wolverine + 0xda4, place, 0);
        }
    }
    if (s.fade_in == 0) show_cut_scene();
    return 1;
}
void show_cut_scene() {
    CutScene& s = scene();
    s.is_shown = 1;
    AnimatedCamera* const own = AnimatedCamera::construct(guest::ptr<AnimatedCamera>(old::allocate(sizeof(AnimatedCamera))), s.camera, 0x40);
    own->place.x = s.place[0], own->place.y = s.place[1], own->place.z = s.place[2];
    AnimatedCamera::set_axes(own, &s.axes);
    old::use_camera(guest::ptr(s.camera), own, 1);
    xmn::zge::add_channel_listener(t::kFov, old::kSceneAngleChanges, 0);
    xmn::zge::add_channel_listener(t::kMotionBlur, old::kSceneBlurChanges, 0);
    if (const addr definition = old::find_effect(s.name)) start_director(definition);
}
void update_cut_scene(float dt) {
    CutScene& s = scene();
    if (s.fading == CutScene::FadesIn && !s.director) {
        if (scene_speech_fades() || effects_fade()) return;
        stop_files(1, 0, 0);
        pause_music(0);
        set_volumes_sounds_first(1);
        update_sounds(0.00999999978f);
        show_cut_scene();
        const float time = s.fade_in * x87(1000);
        set(s.menu.get(), t::kFadeInTimeProperty, time);
        old::gui_event(s.menu.get(), MenuFadesIn);
    }
    port::Temporary<float> step;
    *step = dt;
    old::visit_all_components(old::named_objects(), old::kStepDuringScene, &*step);
    old::update_directors(*step);
    old::update_all_animations(*step);
    old::update_heroes_things(*step);
    if (s.frame_state == CutScene::FrameComes) {
        s.frame_state = CutScene::FrameShown;
        old::gui_event(s.frame.get(), s.frame_begins);
    } else if (s.frame_state == CutScene::FrameGoes) {
        s.frame_state = CutScene::FrameRests;
        old::gui_event(s.frame.get(), s.frame_ends);
    }
    // One may ask for the next before it is over.
    const bool another = s.director && guest::ref<uint32_t>(guest::ref<addr>(s.director + 0x18) + 0x10) != s.name;
    if (!another) {
        const auto faded = [&](const char* time, const char* is_done, float& seconds) {
            if (!(number(s.menu.get(), time) <= *step) && !is_true(s.menu.get(), is_done)) return;
            seconds = 0;
            set(s.menu.get(), time, 500.0f);
            s.fading = CutScene::NoFade;
        };
        if (s.fading == CutScene::FadesOut) faded(t::kFadeOutTimeProperty, t::kFadeOutIsDone, s.fade_out);
        else if (s.fading == CutScene::FadesIn) faded(t::kFadeInTimeProperty, t::kFadeInIsDone, s.fade_in);
        else if (s.fading == CutScene::NoFade && ((s.fade_out > 0 && zge::time_left(guest::ptr<zge::SceneObject>(s.figure)) <= s.fade_out) || s.fades_out_now)) {
            const float time = s.fade_out * x87(1000);
            set(s.menu.get(), t::kFadeOutTimeProperty, time);
            old::gui_event(s.menu.get(), MenuFadesOut);
            s.fading = CutScene::FadesOut;
            if (s.fades_out_now) s.fades_out_now = 0;
        }
    }
    bool is_over = zge::has_ended(guest::ptr<zge::SceneObject>(s.figure)) != 0;
    if (s.director) is_over = is_over && port::virtual_call<uint8_t>(guest::ptr(s.director), 18);
    if (!s.is_quiet) {
        if (!is_over) return;
        quieten_for_cut_scene();
        is_over = false;                                   // in this step only the sounds begin to fade
        if (!s.is_quiet) return;
    }
    if (effects_fade() || scene_speech_fades() || !is_over) return;
    if (!another) {
        if (s.level_ends) {
            ObjectiveManager::darken(static_cast<ObjectiveManager*>(old::objective_manager()), 1);
            xmn::world::enter_state(kLevelScreen);
        } else xmn::world::enter_state(1);
        return;
    }
    const addr definition = old::find_effect(s.name);
    if (!definition) return;
    start_director(definition);
    set_volumes_sounds_first(1);
    if (s.was_skipped) {
        old::finish_director(guest::ptr(s.director));
        return;
    }
    if (s.fade_in > 0) {
        const float time = s.fade_in * x87(1000);
        s.fading = CutScene::FadesIn;
        set_gui_number(s.menu.get(), t::kFadeInTimeProperty, time);
        old::gui_event(s.menu.get(), MenuFadesIn);
    } else {
        s.fading = CutScene::NoFade;
        blacken(0);
    }
}
int step_cut_scene(float dt) {
    auto& steps = old::scene_steps();
    for (int32_t i = 0; i < steps.count; ++i) {
        const auto* const s = guest::ptr<const SceneStep>(steps.items.get()[i]);
        old::plain<void(float, uint32_t)>(s->code)(dt, s->argument);
    }
    look_for_skip(dt);
    update_cut_scene(dt);
    return 1;
}
void end_cut_scene() {
    CutScene& s = scene();
    auto& steps = old::scene_steps();
    s.runs = 0;
    for (int32_t i = 0; i < steps.count; ++i) {
        zge::operator_delete(guest::ptr(steps.items.get()[i]));
        steps.items.get()[i] = 0;
    }
    if (!(steps.room & 0x80000000)) old::release_scene_steps(steps.items.value, (steps.room & 0x3fffffff) * 4);
    steps.room = (steps.room & 0xc0000000) | 0x80000000;
    steps.items = {};
    steps.count = 0;
    if (s.is_quiet) {
        stop_files(1, 0, s.was_skipped);
        set_volumes(1);
        pause_music(0);
        s.is_quiet = 0;
        if (s.was_skipped) {
            end_subtitles();
            if (!s.level_ends) blacken(0);
        }
    }
    s.was_skipped = 0;
    old::show_radar();
    const uint32_t hero_flag = old::saved_hero_flag();
    for (uint32_t i = 0; i < 4; ++i) old::pads()[i].flags |= 0x11;
    guest::ref<uint32_t>(guest::to_guest(hero()) + 0xd74) = hero_flag;
    void* const camera = guest::ptr(s.camera);
    if (s.is_shown) {
        old::leave_camera(camera);
        old::reset_camera(camera);
        xmn::zge::remove_channel_listener(t::kFov);
        xmn::zge::remove_channel_listener(t::kMotionBlur);
    }
    if (!s.camera_had_flag) old::clear_camera_option(camera);
    else if (guest::ref<uint8_t>(s.camera + 0x28) & 1) old::set_camera_option(camera, s.camera_option);
    else old::begin_camera_option(camera, s.camera_option);
    const int32_t angle = int32_t(float(old::saved_camera_angle() * x87(kStepsPerDegree)));
    zge::set_angle(port::virtual_call<zge::SceneObject*>(camera, 6), int16_t(angle));
    if (s.frame_state == CutScene::FrameShown) {
        old::gui_event(s.frame.get(), s.frame_ends);
        s.frame_state = CutScene::FrameRests;
    }
    set(s.menu.get(), t::kFadeInTimeProperty, 0.0f);
    set(s.menu.get(), t::kFadeOutTimeProperty, 0.0f);
    old::gui_event(s.menu.get(), MenuRests);
    old::gui_event(old::screen_gui(), Shows);
    if (s.level_ends) port::virtual_call<void>(old::radar_display(), 4, 0);
    if (!s.keeps_passing) old::picture_passes_on() = 1;
    const Vec& nowhere = old::nowhere();
    s.place[0] = nowhere.x, s.place[1] = nowhere.y, s.place[2] = nowhere.z;
    s.axes = old::unit_matrix();
    if (s.director) {
        old::delete_effect(s.director);
        s.director = 0;
    }
    addr* const ears = ears_of_pad(0)->objects;
    ears[1] = s.ears[0];
    ears[0] = s.ears[1];
    ears[2] = s.ears[2];
    s.ears[0] = s.ears[1] = s.ears[2] = 0;
    freeze_hero(1);
    show_scene_figures(1);
}

// ---- cameras
namespace {
void get_angle(const CameraBehavior* b, int16_t* to) {
    const addr figure = port::virtual_call<addr>(guest::ptr(b->camera), 6);
    *to = zge::angle(guest::ptr<zge::Camera>(old::skeleton_of(figure)));
}
}
StillCamera* StillCamera::construct(StillCamera* b, addr camera) {
    b->camera = camera;
    b->items = 0;
    b->count = 0;
    b->room = 0x80000000;
    b->flag_14 = 0x80;
    b->table = old::kStillCameraTable;
    b->angle = 0;
    if (const Vec* const at = port::virtual_call<const Vec*>(guest::ptr(b->camera), 13)) b->place.x = at->x, b->place.y = at->y, b->place.z = at->z;
    port::virtual_call<void>(guest::ptr(b->camera), 14, &b->axes);
    b->angle = int16_t(old::angle_of_camera(old::skeleton_of(port::virtual_call<addr>(guest::ptr(b->camera), 6))));
    return b;
}
StillCamera* StillCamera::destroy(StillCamera* b, uint32_t with_memory) {
    b->table = old::kStillCameraTable;
    destruct_camera_behavior(b);
    if (with_memory & 1) zge::operator_delete(b);
    return b;
}
void StillCamera::step(StillCamera* b, float, Vec* place, Matrix* axes, int16_t* angle) {
    place->x = b->place.x, place->y = b->place.y, place->z = b->place.z;
    axes->position = b->axes.position;
    axes->right = b->axes.right, axes->up = b->axes.up, axes->forward = b->axes.forward;
    *angle = b->angle;
}
AnimatedCamera* AnimatedCamera::construct(AnimatedCamera* b, addr camera, uint8_t flag_14) {
    b->camera = camera;
    b->room = 0x80000000;
    b->items = 0;
    b->count = 0;
    b->flag_14 = flag_14;
    b->table = old::kAnimatedCameraTable;
    b->place = {};
    b->axes = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
    return b;
}
AnimatedCamera* AnimatedCamera::destroy(AnimatedCamera* b, uint32_t with_memory) {
    b->table = old::kAnimatedCameraTable;
    destruct_camera_behavior(b);
    if (with_memory & 1) zge::operator_delete(b);
    return b;
}
void AnimatedCamera::get(AnimatedCamera* b, float, Vec* place, Matrix* axes, int16_t* angle) {
    place->x = b->place.x, place->y = b->place.y, place->z = b->place.z;
    *axes = b->axes;
    get_angle(b, angle);
}
void AnimatedCamera::begin(AnimatedCamera* b) { zge::set_camera_kind(port::virtual_call<zge::SceneObject*>(guest::ptr(b->camera), 6), 1); }
void AnimatedCamera::end(AnimatedCamera* b) {
    auto* const figure = port::virtual_call<zge::SceneObject*>(guest::ptr(b->camera), 6);
    zge::set_camera_kind(figure, 0);
    const Matrix* const now = old::matrix_of_camera(old::skeleton_of(guest::to_guest(figure)), 1);
    port::virtual_call<void>(guest::ptr(b->camera), 3, now);
    port::virtual_call<void>(guest::ptr(b->camera), 2, &now->position);
}
void AnimatedCamera::set_axes(AnimatedCamera* b, const Matrix* axes) { b->axes = *axes; }
void stay_as_it_is(CameraBehavior* b, float, Vec* place, Matrix* axes, int16_t* angle) {
    void* const camera = guest::ptr(b->camera);
    if (const Vec* const p = port::virtual_call<const Vec*>(camera, 13)) place->x = p->x, place->y = p->y, place->z = p->z;
    Local<Vec> rotation;
    port::virtual_call<int>(camera, 15, &*rotation);
    axes_of(axes, *rotation);
    get_angle(b, angle);
}
CameraBehavior* destroy_null_camera(CameraBehavior* b, uint32_t with_memory) {
    b->table = old::kNullCameraTable;
    destruct_camera_behavior(b);
    if (with_memory & 1) zge::operator_delete(b);
    return b;
}
} // namespace xmn::world
