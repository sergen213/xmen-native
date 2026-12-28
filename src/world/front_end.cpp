#include "zge/camera.h"
#include "zge/text_table.h"
#include "zge/renderer.h"
#include "zge/animation_player.h"
#include "zge/director.h"
#include "zge/physics_world.h"
#include "zge/libraries.h"
#include "world/front_end.h"
#include "world/cut_scene.h"
#include "world/level.h"
#include "zge/text.h"
#include <cstdio>

namespace xmn::world {
namespace {
namespace old = original;
const char* or_empty(const char* text) { return text ? text : static_cast<const char*>(text::kNoText); }
}
uint32_t is_same_text(const char* a, const char* b) { return !old::compare_text(a, b); }
uint32_t name_of_menu_level() { return zge::name_hash(0, "FES"); }

FrontEnd* FrontEnd::construct(FrontEnd* f) {
    f->player = 0;
    f->table = old::kFrontEndTable;
    old::construct_film(f->film);
    f->rests = f->dialog_was_shown = f->opens_dialog = f->closes_dialog = f->is_changing = 0;
    f->answer[0] = 0;
    old::set_dialog_handler(old::kAskDialog, f);
    f->is_started = f->has_level = 0;
    f->later[0] = 0;
    f->later_value = f->later_steps = 0;
    return f;
}
void FrontEnd::destruct(FrontEnd* f) {
    f->table = old::kFrontEndTable;
    old::destruct_film(f->film);
    f->table = old::kEmptyFrontEndTable;
}
int FrontEnd::start(FrontEnd* f, uint32_t a, uint32_t b) {
    constexpr uint32_t kThisConsole = 5;
    static constexpr uint8_t kLanguages[] = {0, 0, 1, 4, 3, 2, 5}; // the program's number to the film's
    xmn::zge::release_all_thrown();
    old::prepare_film();
    old::create_film(f->film);
    old::open_film(f->film, a, b);
    f->player = port::virtual_call<addr>(guest::ptr(f->film[1]), 2);
    f->set(text::kBootFinished, 1);
    f->set(text::kConsole, kThisConsole);
    f->is_started = 1;
    const uint32_t language = old::language_of_program();
    f->set(text::kLanguage, language < std::size(kLanguages) ? kLanguages[language] : 0);
    return 1;
}

// ---- the level behind the menus
void FrontEnd::set_has_level(FrontEnd* f, uint32_t v) { f->has_level = v; }
void FrontEnd::open_level(FrontEnd* f) {
    constexpr uint32_t kMenuLevel = 0x20;
    if (!f->has_level) return;
    zge::start_physics();
    f->pictures = guest::to_guest(zge::create_picture_set());
    f->pictures_of_level = guest::to_guest(zge::add_picture_file(guest::ptr<zge::PictureSet>(f->pictures), text::kFes));
    zge::finish_picture_set(guest::ptr<zge::PictureSet>(f->pictures));
    zge::create_physics_world(old::kChooseCollisions);
    const char* const directory = LevelNames::directory(old::level_names(), kMenuLevel);
    struct Path { char text[0x80]; };
    Local<Path> path;
    std::snprintf(path->text, sizeof path->text, "%s\\lvlanim.zal", directory);
    f->animations = xmn::zge::open_library(path->text);
    std::snprintf(path->text, sizeof path->text, "%s\\director.xml", directory);
    old::load_script_file(path->text, name_of_menu_level(), 0, 0);
}
void FrontEnd::close_level(FrontEnd* f) {
    const addr camera = old::camera();
    xmn::zge::set_camera_kind(guest::ptr<zge::SceneObject>(port::virtual_call<addr>(guest::ptr(camera), 6)), 0);
    old::leave_camera(guest::ptr(camera));
    if (f->has_level) {
        old::forget_script_file(name_of_menu_level());
        if (f->animations) xmn::zge::close_library(f->animations);
        f->animations = 0;
        xmn::zge::remove_all_animations();
        old::delete_effect_directors();
        zge::stop_physics();
    }
    zge::close_picture_set(zge::picture_set());
    if (f->has_level) {
        zge::destroy_physics_world();
        zge::end_physics();
    }
    old::close_film(f->film);
    old::close_pictures_of_menu();
}
void FrontEnd::set_camera(FrontEnd* f) {
    constexpr float kFar = 750, kFogNear = 200000, kFogFar = 20000;
    constexpr int32_t kAngle = 0x2aaa;                     // 60 degrees
    struct Colours { old::Colour background, fog; };
    port::Temporary<Colours> colours;
    *colours = {{0, 0, 0, 0xff}, {0x70, 0x70, 0x70, 0x18}};
    const addr camera = old::camera();
    struct NullCamera : CameraBehavior { addr items; int32_t count; uint32_t room; uint8_t flags_14, unknown_15[3]; };
    auto* const behavior = guest::ptr<NullCamera>(old::allocate(sizeof(NullCamera)));
    if (behavior) {
        behavior->camera = camera;
        behavior->items = 0;
        behavior->count = 0;
        behavior->room = 0x80000000;
        behavior->flags_14 = 0x80;
        behavior->table = old::kNullCameraTable;
    }
    const auto object = [camera] { return port::virtual_call<addr>(guest::ptr(camera), 6); };
    const addr shown = object();
    const auto target = [shown] { return old::skeleton_of(shown); };
    if (!f->has_level) {
        old::prepare_menu_camera(camera, 1);
        old::use_camera(guest::ptr(camera), behavior, 0);
        old::set_background_colour(target(), &colours->background);
        old::set_fog_colour(target(), &colours->fog);
        return;
    }
    old::prepare_camera(camera, 1, 1);
    old::use_camera(guest::ptr(camera), behavior, 0);
    port::virtual_call<void>(guest::ptr(camera), 2, &old::zero_place());
    port::virtual_call<void>(guest::ptr(camera), 4, old::kNoTurn);
    old::set_camera_angle(object(), kAngle);
    xmn::zge::set_camera_kind(guest::ptr<zge::SceneObject>(shown), 1);
    old::set_background_colour(target(), &colours->background);
    old::set_fog_colour(target(), &colours->fog);
    xmn::zge::set_far(guest::ptr<zge::Camera>(target()), kFar);
    old::set_fog_near(target(), kFogNear);
    old::set_fog_far(target(), kFogFar);
    old::set_fog_kind(target(), 0);
    old::far_of_camera() = kFar;
    xmn::zge::keep_fog(guest::ptr<zge::Camera>(target()));
}

// ---- variables of the film
void FrontEnd::switch_screen(FrontEnd* f, uint32_t screen) { f->set(text::kSwitchScreen, screen); }
uint8_t FrontEnd::set_text(FrontEnd* f, const char* variable, const char* text) {
    struct Wide { uint32_t words[0x100]; };
    Local<Wide> wide;
    const uint32_t kind = old::widen(&*wide, text);
    return port::virtual_call<int>(guest::ptr(f->player), 7, variable, &*wide, kind) == 1;
}
uint32_t FrontEnd::show(FrontEnd* f, void* what) { return port::virtual_call<int>(guest::ptr(f->player), 11, f, what) == 1; }

// ---- dialogs. The film needs a step between two changes.
void ask_dialog(FrontEnd* f, const char* prompt, const Ptr<const char>* buttons, uint32_t kind) { FrontEnd::ask(f, prompt, buttons, kind); }
void FrontEnd::ask(FrontEnd* f, const char* prompt, const Ptr<const char>* buttons, uint32_t kind) {
    xmn::zge::insert_texts(f->prompt, or_empty(prompt));
    xmn::zge::insert_texts(f->button_1, or_empty(buttons ? buttons[0].get() : nullptr));
    xmn::zge::insert_texts(f->button_2, or_empty(buttons ? buttons[1].get() : nullptr));
    f->dialog_kind = kind;
    f->closes_dialog = 0;
    f->opens_dialog = 1;
}
void FrontEnd::close_dialog(FrontEnd* f, const char* variable, uint32_t value) {
    xmn::zge::insert_texts(f->answer, or_empty(variable));
    f->answer_value = value;
    f->opens_dialog = 0;
    f->closes_dialog = 1;
}
uint32_t FrontEnd::kind_of_dialog(FrontEnd* f) {
    if (f->dialog_kind == Unknown45) return Unknown45;
    if (!f->button_1[0]) return NoButton;
    return f->button_2[0] ? TwoButtons : OneButton;
}
uint8_t FrontEnd::open_asked(FrontEnd* f) {
    constexpr uint32_t kDefaultButton = 3;
    if (!f->opens_dialog || f->is_changing) return 0;
    f->is_changing = 1;
    f->rests = 1;
    set_text(f, text::kDialogTitle, text::kNoText);
    set_text(f, text::kDialogPrompt, f->prompt);
    set_text(f, text::kButtonText1, f->button_1);
    set_text(f, text::kButtonText2, f->button_2);
    f->set(text::kDefaultButton, kDefaultButton);
    f->set(text::kDialogType, kind_of_dialog(f));
    if (f->dialog_was_shown) f->set(text::kReopenPopup, Dialog);
    else {
        f->set(text::kPopup, Dialog);
        f->dialog_was_shown = 1;
    }
    f->opens_dialog = 0;
    return 1;
}
uint8_t FrontEnd::close_asked(FrontEnd* f) {
    if (!f->closes_dialog || f->is_changing) return 0;
    f->is_changing = 1;
    if (!f->dialog_was_shown) {
        f->closes_dialog = 0;
        return 0;
    }
    f->set(text::kClosePopup, 1);
    f->set(text::kDialogResponse, 0);
    f->dialog_was_shown = 0;
    f->closes_dialog = 0;
    if (f->answer[0]) {
        f->set(f->answer, f->answer_value);
        f->answer[0] = 0;
    }
    return 1;
}
int FrontEnd::step(FrontEnd* f, float dt) {
    if (f->rests) --f->rests;
    else if (!open_asked(f)) close_asked(f);
    else if (f->answer[0]) {
        f->set(f->answer, f->answer_value);
        f->answer[0] = 0;
    }
    old::update_film();
    old::step_film(f->film, dt);
    f->is_changing = 0;
    if (f->later[0] && !f->later_steps--) {
        f->set(f->later, f->later_value);
        f->later[0] = 0;
    }
    return 1;
}
} // namespace xmn::world
