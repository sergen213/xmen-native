#include "menus/pause.h"
#include "heroes/hero.h"
#include "menus/components.h"
#include "menus/displays.h"
#include "menus/original.h"
#include "menus/original_input.h"
#include "menus/original_pause.h"
#include "menus/original_program.h"
#include "menus/original_sidecar.h"
#include "menus/options.h"
#include "menus/settings.h"
#include "world/game_state.h"
#include "world/hero_values.h"
#include "world/objectives.h"
#include "world/pads.h"
#include "world/sound_files.h"
#include "world/sound_program.h"
#include "zge/callback.h"
#include "zge/physics_world.h"
#include "zge/text.h"

// What is left of the pause of design mode (state 2) is not here: nothing enters that state (src/port/unreachable.tsv).

namespace xmn::menus::pause {
namespace {
namespace old = original;
namespace game = world::original;
using zge::name_hash;
using zge::x87;
constexpr uint32_t kNoHero = 9, kWolverine = 0, kNightcrawler = 2, kIceman = 7;
constexpr uint32_t kFromText = 3, kFromResult = 1;          // why the menu opened; 0: the player asked for it
constexpr uint32_t kShownEvent = 10, kHiddenEvent = 8;      // of the screens' scripts
constexpr uint32_t kWaits = world::PadState::ComparesWithIgnored | world::PadState::WaitsForAccept | world::PadState::WaitsForBack |
                            world::PadState::WaitsForStart;
constexpr uint32_t kLeaveButtons = 0x4000 | 0x80;           // of the warning that the controller is missing
constexpr const char* kCommands[] = {"xmenRealPauseGetHero", "xmenRealPauseLevelRestart", "xmenRealPauseLevelResume", "xmenRealPauseLevelQuit",
    "xmenRealPauseLevelAdvance", "xmenPauseGetOptionDataAsInt", "xmenPauseSetOptionDataAsInt", "xmenPausePlaySound"};
// Hashes of the names of the settings; two names for the volumes: one lets the player hear it
constexpr uint32_t kMusicHeard = 0x2743f33, kMusic = 0xa08feae, kEffectsHeard = 0x8e27128, kEffects = 0xbb39a4e, kSpeechHeard = 0x27da595,
                   kSpeech = 0xe9850e, kWideScreen = 0x5e799e, kVibration = 0x3b8aebe, kGameSubtitles = 0x6179a43, kInvertX = 0x9a40293,
                   kInvertY = 0x9a50293, kInvertPitch = 0x9ac8608, kFilmSubtitles = 0xea910f3, kStopHearing = 0xc4389e0;
constexpr addr kRun[] = {old::kGetHero, old::kRestart, old::kResume, old::kQuit, old::kAdvance, old::kGetOption, old::kSetOption, old::kPlaySound};

void may_vibrate(bool may) {
    uint32_t& flags = game::pads()[0].flags;
    flags = may ? flags | world::PadState::MayVibrate : flags & ~uint32_t(world::PadState::MayVibrate);
}
// The pictures of the options that the levels of the training do not have (1, 14 to 16, 30 and 31)
bool hides_counters(uint32_t level) { return level == 1 || (level >= 14 && level <= 16) || level == 30 || level == 31; }
sidecar::Settings* settings() { return sidecar::settings(); }
}

int begin() {
    const uint32_t hero = sidecar::original::next_hero();
    const input::original::HeroControls& of = input::original::hero_controls();
    if (hero == kWolverine) old::controls_in_use() = of.wolverine;
    else if (hero == kNightcrawler) old::controls_in_use() = of.nightcrawler;
    else if (hero == kIceman) old::controls_in_use() = of.iceman;
    program::original::devices_of_program()->use(0, old::controls_of_pause().get());
    world::PadState& pad = game::pads()[0];
    if (pad.flags & world::PadState::IsThere) pad.flags |= world::PadState::IgnoresHeld;
    else pad.ignored = pad.changed;
    menus::original::page_takes_input() = 1;
    input::original::mode_of_main_program() = 1;
    menus::original::PageOfMouse& mouse = menus::original::page_of_mouse();
    mouse.line = 1;
    mouse.line_under_mouse = mouse.came_from = 0;
    Application* const a = application();
    old::hud() = zge::ptr_to(component(find(root(), "InGame")));
    for (uint32_t i = 0; i < std::size(kCommands); ++i) a->add_function(kCommands[i], kRun[i]);
    Component* const screen = component(find(root(), "Pause"));
    if (old::page() == 0 || old::page() == kFromText) screen->run_event(kShownEvent);
    old::result_was_shown() = port::virtual_call<uint8_t>(guest::ptr(game::result_display()), 5);
    if (old::page() != kFromResult) old::hud()->run_event(kHiddenEvent);
    clear_objectives();
    auto* const m = static_cast<world::ObjectiveManager*>(game::objective_manager());
    const uint32_t shown = uint32_t(m->in_menu.count);
    for (uint32_t i = 0; i < shown; ++i) {
        const char* const text = world::ObjectiveManager::menu_text_of(m, i);
        show_objective(i, world::ObjectiveManager::status_of(m, i), text);
    }
    old::speed_before_menu() = old::material_rate_of_play();
    zge::stop_physics();
    world::set_speeds(0);
    if (hides_counters(old::level_of_game())) {
        Slot* const options = find(root(), "Pause.Pause.PAU_OptMenu.SubMenHides");
        for (const char* part : {"WXImage.visible", "STImage.visible", "WXLbl.visible", "STLbl.visible"}) options->find(part)->set(int32_t(0));
    }
    const auto& progress = sidecar::original::progress();
    Slot* const options = find(root(), "Pause.Pause.PAU_OptMenu.SubMenHides");
    const char* const dossiers = old::formatted_number(menus::original::kCountOfOne, progress.dossiers);
    options->find("WXLbl.text")->set_text(dossiers);
    const char* const technology = old::formatted_number(menus::original::kCountOfFive, progress.technology);
    options->find("STLbl.text")->set_text(technology);
    world::fade_game_sounds(0, 1, -1);
    game::subtitles_are_on() = 0;
    old::note_tick();
    return 1;
}
void end() {
    Component* const screen = component(find(root(), "Pause"));
    menus::original::PageOfMouse& mouse = menus::original::page_of_mouse();
    mouse.line = mouse.line_under_mouse = mouse.came_from = 0;
    screen->run_event(kHiddenEvent);
    game::pads()[0].flags |= kWaits;
    for (const char* name : kCommands) application()->remove_function(name);
    zge::go_on_with_physics();
    world::set_speeds(old::speed_before_menu());
    world::fade_game_sounds(1, 1, -1);
    game::subtitles_are_on() = 1;
    input::use_controls_of_hero();
    menus::original::page_takes_input() = 0;
    input::original::mode_of_main_program() = 0;
    old::note_tick();
}
int step(float dt) {
    world::stop_vibrating();
    if (game::controller_is_missing()) world::tell_controller_is_missing(1);
    const world::PadInput* const pad = world::menu_pad();
    const uint32_t pressed = pad->held & pad->wanted;
    if (find(find(root(), "Pause.Pause.Warning"), "Visible")->whole()) {
        if (!(pressed & kLeaveButtons)) return 1;
        world::tell_controller_is_missing(0);
        game::controller_is_missing() = 0;
        may_vibrate(settings()->vibration != 0);
        return 1;
    }
    if (old::key_sniffer_waits()) {
        const x87 left = x87(old::key_sniffer_time()) - x87(dt);
        old::key_sniffer_time() = float(left);
        if (left < x87(0.0f)) {
            find(find(root(), "Pause.KeySniffer"), "active")->set(int32_t(1));
            old::key_sniffer_waits() = 0;
        }
    }
    // the developers' keys of design mode set flags that the original answers here with dumps: nothing sets them
    return 1;
}

void get_hero(Ptr<Slot>* values) {
    Slot* const answer = values[0].get();
    if (sidecar::original::next_hero() != kNoHero) answer->set_text(port::virtual_call<const char*>(heroes::the_hero(), 9));
    else answer->set_text(menus::original::kNoHeroName);
}
void restart_level(Ptr<Slot>*) {
    old::hud()->run_event(kShownEvent);
    world::enter_state(uint32_t(world::State::Plays));
    world::stop_files(1, 1, 0);
    world::fade_game_sounds(0, 1, -1);
    world::ObjectiveManager::restart_level(static_cast<world::ObjectiveManager*>(game::objective_manager()));
}
void resume(Ptr<Slot>*) {
    if (old::page() != kFromText) {
        world::enter_state(uint32_t(world::State::Plays));
        old::hud()->run_event(kShownEvent);
        return;
    }
    world::enter_state(uint32_t(world::State::TextStops));
    old::hud()->run_event(kShownEvent);
    if (old::result_was_shown()) show_all_displays(false);
}
void quit(Ptr<Slot>*) {
    find(old::hud().get(), "HudElementsFore.Visible")->set(int32_t(1));
    find(old::hud().get(), "HudElementsFore.ScreenFade.Visible")->set(int32_t(1));
    if (old::has_left_level()) {
        world::forget_files_that_load();
        game::unknown_8bdd40() = 2;
        old::unknown_8bdd44() = 0;
        old::written_and_never_read() = 0;
        sidecar::original::enter_state(1);
    } else {
        sidecar::end_mission(0);
        game::asks_for_menu() = 1;
    }
}
void advance(Ptr<Slot>*) { game::asks_for_menu() = 1; }

void get_option(Ptr<Slot>* values) {
    Slot* const answer = values[0].get();
    int32_t value = 0;
    switch (name_hash(0, values[1]->text())) {
    case kMusicHeard: case kMusic: value = settings()->music_volume; break;
    case kEffectsHeard: case kEffects: value = settings()->effects_volume; break;
    case kSpeechHeard: case kSpeech: value = settings()->speech_volume; break;
    case kWideScreen: value = settings()->wide_screen; break;
    case kVibration: value = settings()->vibration; break;
    case kGameSubtitles: value = settings()->game_subtitles; break;
    case kInvertX: value = settings()->invert_x; break;
    case kInvertY: value = settings()->invert_y; break;
    case kInvertPitch: value = settings()->invert_pitch; break;
    case kFilmSubtitles: value = settings()->film_subtitles; break;
    default: break;
    }
    answer->set(value);
}
void set_option(Ptr<Slot>* values) {
    const uint32_t which = name_hash(0, values[1]->text());
    const int32_t value = values[0]->whole();
    const auto volume = [value] { return float(x87(value) * x87(0.01f)); };
    switch (which) {
    case kMusicHeard: case kMusic:
        settings()->music_volume = value;
        world::set_music_volume(volume());                   // the original hands on whether it is heard; nothing reads that
        break;
    case kEffectsHeard: case kEffects:
        settings()->effects_volume = value;
        world::set_effect_volume(volume(), which == kEffectsHeard);
        break;
    case kSpeechHeard: case kSpeech:
        settings()->speech_volume = value;
        world::set_voice_volume(volume(), which == kSpeechHeard);
        break;
    case kWideScreen: {
        settings()->wide_screen = value;
        Application* const a = application();
        a->canvas_width = options().canvas.width;
        a->canvas_height = options().canvas.height;           // the camera is told too, and does nothing with it
        break;
    }
    case kVibration:
        settings()->vibration = value;
        may_vibrate(value != 0);
        break;
    case kGameSubtitles: settings()->game_subtitles = value; break;
    case kInvertX:
        settings()->invert_x = value;
        sidecar::original::inverts_x() = value != 0;
        break;
    case kInvertY:
        settings()->invert_y = value;
        sidecar::original::inverts_y() = value != 0;
        break;
    case kInvertPitch: settings()->invert_pitch = value; break;
    case kFilmSubtitles: settings()->film_subtitles = value; break;
    case kStopHearing: old::stop_menu_sound(); break;
    default: break;
    }
}
void play_sound(Ptr<Slot>* values) {
    switch (name_hash(0, values[0]->text())) {
    case 0x4577a54: world::play_accept(); break;
    case 0x476279c: world::play_back(); break;
    case 0x47c62b5: old::play_menu_move(); break;
    default: break;
    }
}
} // namespace xmn::menus::pause
