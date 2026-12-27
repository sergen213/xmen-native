#include "menus/front_end.h"
#include "menus/original_sidecar.h"
#include "world/pads.h"
#include "world/game_state.h"
#include "zge/renderer.h"
#include "zge/text.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace xmn::menus::sidecar {
namespace names = original::names;
namespace {
constexpr int32_t kNoValue = -4200;                         // see saves.cpp: the real value follows
constexpr uint32_t kDevices = original::Input::kDevices;
// Numbers of the keys in DirectInput, for A to Z and 0 to 9.
constexpr uint8_t kLetters[] = {0x1e, 0x30, 0x2e, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32, 0x31, 0x18, 0x19, 0x10, 0x13, 0x1f, 0x14, 0x16, 0x2f, 0x11, 0x2d, 0x15, 0x2c};
constexpr uint8_t kDigits[] = {0xb, 2, 3, 4, 5, 6, 7, 8, 9, 0xa};
constexpr struct { uint8_t key; char16_t letter; } kOthers[] = {{0xc, u'-'}, {0x34, u'.'}, {0xe, 8}, {0x39, u' '}};
constexpr char16_t kDeletes = 8;

enum Method : uint32_t { Acquire = 7, Unacquire = 8, Poll = 25 };
int32_t call(addr device, Method m) { return port::Original<int32_t(addr)>::call(guest::ref<addr>(guest::ref<addr>(device) + m * 4), port::Convention::Stdcall, device); }
bool is_pressed_now(uint32_t key) { return original::key_is_down(original::input(), key) && !original::key_was_down(original::input(), key); }
} // namespace

// ---- pads and keyboard -----------------------------------------------------------------------------------------------------------------
bool Hardware::attach(Tree* t) {
    tree = zge::ptr_to(t);
    listen(names::kActiveScreen);
    return true;
}
void Hardware::changed(const char* name, int32_t screen) {
    enum Screen : int32_t { First = 1, Attract = 3, ProfileName = 5, KeyPage = 16, Last = 20, Fallback = 2, Unknown100 = 100 };
    if (!is(name, names::kActiveScreen)) return;
    WindowState& w = original::window_state();
    w.unknown_27 = screen == 19;
    w.unknown_01 = screen == 10 || screen == 11;
    if (screen == Attract) {
        screen_takes_input = 0;
        if (!original::play_film_by_itself(original::kAttractFilm)) set(names::kSwitchScreen, Fallback);
        return;
    }
    if (!(screen == First || (screen > Attract && screen <= Last) || screen == Unknown100)) {
        screen_takes_input = 0;
        return;
    }
    if (screen == ProfileName) w.types_text = !w.types_text;
    else if (screen == 4 || screen == 8) w.types_text = 0;
    if (screen == 4 || screen == 18) w.unknown_2a = 1;
    if (screen == KeyPage) {
        original::key_page_is_open() = 1;
        original::open_key_page(0);
    } else if (original::key_page_is_open()) original::close_key_page(original::key_page(), 1);
    screen_takes_input = 1;
}
void Hardware::look_for_pads() {
    uint32_t& is_lost = original::start_values().pad_is_lost;
    if (!screen_takes_input) {
        is_lost = 0;
        return;
    }
    constexpr uint8_t kIsThere = 1;
    constexpr uint32_t kAnyButton = 1 << 14;
    const auto* const pad = world::menu_pad();
    if (pad && !(reinterpret_cast<const uint8_t*>(pad)[4] & kIsThere)) is_lost = 1;
    else {
        if (is_lost) is_lost = !(original::pressed_buttons() & kAnyButton);
        if (!is_lost) return;
    }
    if (world::PadInput* const now = world::menu_pad()) set(names::kControllerPort, original::number_of_pad(now) + 1);
}
void Hardware::update() {
    look_for_pads();
    constexpr int32_t kLost = int32_t(0x8007001e);          // DIERR_INPUTLOST
    int32_t* const lost = original::lost_devices();
    uint8_t& any_lost = original::any_device_is_lost();
    any_lost = 0;
    if (lost[0] == -1) std::fill_n(lost, kDevices, 0);
    original::Input* const input = original::input();
    for (uint32_t i = 0; i < original::device_count(input); ++i)
        if (call(original::device(input, i), Poll) == kLost) {
            any_lost = 1;
            lost[i] = 1;
        }
    for (uint32_t i = 0; i < kDevices; ++i) {
        if (lost[i] != 1) continue;
        const addr device = original::device(input, i);
        call(device, Unacquire);
        if (const int32_t error = call(device, Acquire); !error) lost[i] = 0;
        else any_lost = 1;
    }
    set(names::kControllerIsThere, !any_lost);
    const auto shows = [this](int32_t popup) { return number(names::kActivePopup) == popup; };
    original::window_state().has_popup = shows(0x6b) || shows(0x163);
    if (original::window_state().types_text) type();
}
void Hardware::type() {
    const port::Temporary<std::array<uint8_t, 256>> keys;
    const port::Temporary<std::array<char16_t, 2>> typed;
    original::call_windows<int>(original::kReadKeyboard, keys->data());
    char16_t& letter = (*typed)[0];
    for (uint32_t i = 0; i < std::size(kLetters); ++i)
        if (is_pressed_now(kLetters[i])) original::call_windows<int>(original::kLetterOfKey, uint32_t('A' + i), 0u, keys->data(), &letter, 1, 0u);
    for (uint32_t i = 0; i < std::size(kDigits); ++i)
        if (is_pressed_now(kDigits[i])) letter = char16_t(u'0' + i);
    for (const auto& o : kOthers)
        if (is_pressed_now(o.key)) letter = o.letter;
    if (!letter || original::start_values().pad_is_lost) return;
    set(names::kKeyPressed, letter == kDeletes ? 0 : letter);
    original::window_state().key_was_typed = 1;
}

// ---- the mouse, with every picture -----------------------------------------------------------------------------------------------------
void Saves::update() {
    enum Pointer : uint32_t { Arrow, OverSomething, Pressed };
    enum Focus : int32_t { FocusMouse = 1, FocusPad = 2 };
    WindowState& w = original::window_state();
    if (const addr part = original::pressed_part_of_key_page(); !original::key_page_is_open() || (part && !original::takes_click(part))) set(names::kLeftButton, w.left_button);
    using zge::x87;
    set(names::kMouseX, int32_t(x87(w.mouse_x) / original::window_width() * 640.0f));
    set(names::kMouseY, int32_t(x87(w.mouse_y) / original::window_height() * 480.0f));
    uint8_t &pad_has_focus = original::pad_has_focus(), &focus_is_new = original::focus_is_new();
    if (focus_is_new) {
        set(names::kControllerFocus, pad_has_focus ? FocusPad : FocusMouse);
        focus_is_new = 0;
    } else {
        const uint8_t before = pad_has_focus;
        pad_has_focus = number(names::kControllerFocus) == FocusPad;
        if (before != pad_has_focus && original::key_page_is_open()) port::virtual_call<void>(guest::ptr(original::pressed_part_of_key_page()), 1);
    }
    const bool is_over = number(names::kMouseIsOver) != 0 || w.unknown_29;
    if (!original::pointer_is_hidden()) {
        const Pointer kind = w.left_button ? Pressed : is_over ? OverSomething : Arrow;
        original::pointer_kind() = kind;
        original::set_pointer_picture(original::pointer(), original::pointer_pictures()[kind]);
    }
    if (front_end->pictures_to_wait) return;
    if (shall_reset) {
        shall_reset = 0;
        start_empty(true);
        front_end->pictures_to_wait = 2;
    } else if (shall_load) {
        find_profiles();
        front_end->pictures_to_wait = 2;
    } else if (pictures_to_film != -1 && !original::start_values().pad_is_lost) {
        if (!pictures_to_film) original::show_film_or_enter(original::kIntroFilm, 1, 0, 0, 0, 0);
        --pictures_to_film;
    }
}

// ---- the menu with the settings --------------------------------------------------------------------------------------------------------
struct SettingsMenu::Volume {
    int32_t Settings::*setting;
    OriginalText name, quiet;                               // the second one changes it without a sound
    void set(float volume, bool is_audition) const {
        if (setting == &Settings::music_volume) original::set_music_volume(volume, is_audition);
        else if (setting == &Settings::effects_volume) original::set_effects_volume(volume, is_audition);
        else original::set_speech_volume(volume, is_audition);
    }
};
namespace {
bool set_if(const char* name, OriginalText wanted, int32_t Settings::*value, int32_t to) {
    if (!is(name, wanted)) return false;
    settings()->*value = to;
    return true;
}
}
bool SettingsMenu::attach(Tree* t) {
    constexpr int32_t kDarkest = 25, kBrightest = 75;
    const auto listen_to = [&](std::initializer_list<OriginalText> all) { return std::ranges::all_of(all, [&](const char* n) { return listen(n); }); };
    is_busy &= ~1;
    tree = zge::ptr_to(t);
    if (!listen_to({names::kMusicVolume, names::kEffectsVolume, names::kSpeechVolume, names::kSoundMode})) return false;
    for (const OriginalText n : {names::kQuietMusicVolume, names::kQuietEffectsVolume, names::kQuietSpeechVolume}) listen(n);
    if (!listen_to({names::kVibration, names::kStopVibration, names::kInvertX, names::kInvertY, names::kInvertPitch, names::kDifficulty})) return false;
    darkest = kDarkest;
    brightest = kBrightest;
    set(names::kDarkest, darkest);
    set(names::kBrightest, brightest);
    set(names::kBrightness, 50);
    return listen_to({names::kBrightness, names::kFilmSubtitles, names::kGameSubtitles, names::kWideScreen, names::kResolution, names::kSampling, names::kShadows, names::kQuitGame, names::kMouseSensitivity});
}
void SettingsMenu::change_volume(const Volume& v, int32_t value, bool is_quiet, bool in_menu) {
    if (is_busy & 1) return;
    is_busy |= 1;
    settings()->*v.setting = value;
    v.set(float(zge::x87(value) * 0.01f), in_menu && !is_quiet);
    set(v.name, value);
    set(v.quiet, value);
    is_busy &= ~1;
}
void SettingsMenu::choose_difficulty(int32_t difficulty) {
    settings()->difficulty = difficulty;
    SavedGames* const all = saved_games();
    read_back(this, all, all->chosen);
    const auto mission = uint8_t(number(names::kChosenLevel, 1) - 1);
    const MissionResult before = profile()->results[mission];
    const auto available = uint8_t(number(original::format_two_numbers(names::kMutationsAvailable, mission + 1u, uint32_t(difficulty))));
    Progress& now = original::progress();
    now.mutations = std::max(available, before.mutations);
    now.mutations_at_start = before.mutations;
    now.pickups = before.pickups;
    now.technology = before.technology;
    now.dossiers = before.dossiers;
    original::shows_bonus_prompt() = 0;
}
void SettingsMenu::changed(const char* name, int32_t value) {
    static constexpr Volume kVolumes[] = {{&Settings::music_volume, names::kMusicVolume, names::kQuietMusicVolume}, {&Settings::effects_volume, names::kEffectsVolume, names::kQuietEffectsVolume},
        {&Settings::speech_volume, names::kSpeechVolume, names::kQuietSpeechVolume}};
    enum Screen : int32_t { SoundScreen = 13, PadScreen = 15 };
    if (value == kNoValue) return;
    if (value == 1 && is(name, names::kQuitGame)) original::game_ends() = original::sounds_end() = 1;
    const int32_t screen = number(names::kActiveScreen);
    for (const Volume& v : kVolumes) {
        const bool is_quiet = is(name, v.quiet);
        if (is_quiet || is(name, v.name)) return change_volume(v, value, is_quiet, screen == SoundScreen);
    }
    const bool on = value != 0;
    WindowState& w = original::window_state();
    if (is(name, names::kSoundMode)) {
        if (value != 0 && value != 1) return;
        settings()->sound_mode = value;
        original::set_surround(uint32_t(value));
    } else if (set_if(name, names::kVibration, &Settings::vibration, value)) {
        set_vibration(on);
        if (screen == PadScreen && value == 1 && !number(names::kStopVibration)) original::vibrate(original::menu_pad_number(), 0, 0xffff, 400, 0);
    } else if (is(name, names::kStopVibration)) {
        if (value == 1) world::stop_vibrating();
    } else if (set_if(name, names::kInvertX, &Settings::invert_x, on)) original::inverts_x() = on;
    else if (set_if(name, names::kInvertY, &Settings::invert_y, on)) original::inverts_y() = on;
    else if (set_if(name, names::kInvertPitch, &Settings::invert_pitch, on)) return;
    else if (is(name, names::kDifficulty)) choose_difficulty(value - 1);
    else if (set_if(name, names::kBrightness, &Settings::brightness, value)) zge::set_picture(float(zge::x87(value) * 0.02f), 1, 1);
    else if (set_if(name, names::kFilmSubtitles, &Settings::film_subtitles, on) || set_if(name, names::kGameSubtitles, &Settings::game_subtitles, on)
        || set_if(name, names::kWideScreen, &Settings::wide_screen, on)) return;
    else if (is(name, names::kResolution)) {
        const char* const mode = original::screen_modes().mode(value - 1)->name;
        w.chosen_width = std::atoi(mode);
        const char* const height = std::strchr(mode, 'x');
        w.chosen_height = height ? std::atoi(height + 1) : 0;
        w.size_is_new = 1;
    } else if (is(name, names::kSampling)) {
        if (value > 0 && original::samplings()[value - 1].works) {
            w.sampling = value - 1;
            w.sampling_is_new = 1;
        }
    } else if (is(name, names::kShadows)) w.shadows = value == 1;
    else if (is(name, names::kMouseSensitivity)) original::mouse_sensitivity() = value;
}
} // namespace xmn::menus::sidecar
