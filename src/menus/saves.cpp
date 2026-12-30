#include "menus/front_end.h"
#include "menus/original_input.h"
#include "menus/saves.h"
#include "menus/save_workers.h"
#include "world/game_state.h"
#include "zge/files.h"
#include "zge/memory.h"
#include "zge/text.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <span>
#include <utility>

namespace xmn::menus::sidecar {
namespace names = original::names;
namespace {
constexpr int32_t kNoValue = -4200;                         // set first, so that the next value counts as a change
constexpr uint32_t kMayVibrate = 0x20, kPads = 4;
struct Row { OriginalText name; int32_t Settings::*value; };
constexpr Row kSounds[] = {{names::kSpeechVolume, &Settings::speech_volume}, {names::kMusicVolume, &Settings::music_volume}, {names::kEffectsVolume, &Settings::effects_volume},
    {names::kSoundMode, &Settings::sound_mode}};
constexpr Row kPicture[] = {{names::kBrightness, &Settings::brightness}, {names::kGameSubtitles, &Settings::game_subtitles}, {names::kFilmSubtitles, &Settings::film_subtitles}};
constexpr Row kPlay[] = {{names::kWideScreen, &Settings::wide_screen}, {names::kVibration, &Settings::vibration}, {names::kInvertX, &Settings::invert_x}, {names::kInvertY, &Settings::invert_y},
    {names::kInvertPitch, &Settings::invert_pitch}};

const char* path(OriginalText t, uint32_t a = 0, uint32_t b = 0) { return original::format_two_numbers(t, a, b); } // valid until the fourth one after it
bool is_there(OriginalText file) {
    const port::Temporary<int32_t> found;
    zge::exists(file, &*found);
    return *found != 0;
}
void set_inversion(const Settings& s) {
    original::inverts_x() = s.invert_x != 0;
    original::inverts_y() = s.invert_y != 0;
}
} // namespace

// ---- profiles --------------------------------------------------------------------------------------------------------------------------
SavedGames* saved_games() { return &original::saved_games(); }
Profile* profile() {
    SavedGames& all = original::saved_games();
    return all.chosen == SavedGames::kNone ? &original::profile_without_save() : &all.profiles[all.chosen];
}
Settings* settings() { return &profile()->settings; }
uint8_t* profile_look() { return profile()->costumes; }
MissionResult* result_of_mission() { Profile* const p = profile(); return &p->results[p->mission]; }
void end_mission(uint8_t is_won) {
    original::start_values().mission_is_won = is_won;
    if (!is_won) return;
    const Progress& now = original::progress();
    MissionResult& r = *result_of_mission();
    r.pickups = now.pickups;
    r.technology = now.technology;
    r.dossiers = now.dossiers;
    r.mutations = now.mutations;
    r.is_won = 1;
}
void set_checkpoint() {
    const Progress& now = original::progress();
    Progress& kept = original::checkpoint();
    kept.pickups = now.pickups;
    kept.technology = now.technology;
    kept.dossiers = now.dossiers;
}
void clear_checkpoint() {
    Progress& kept = original::checkpoint();
    kept.pickups = 0;
    kept.technology = kept.dossiers = 0;
}
void prepare_first_start() {
    StartValues& v = original::start_values();
    v.has_scenes = v.starts_fresh = 1;
    v.only_cleared = v.debug_is_on = 0;
    v.first_screen = 2;
}
uint32_t take_fresh_start() { return std::exchange(original::start_values().starts_fresh, 0) != 0; }
void set_first_screen(int32_t s) { original::start_values().first_screen = s == -1 ? 2 : s; }
void set_vibration(bool on) {
    for (uint32_t i = 0; i < kPads; ++i) {
        uint32_t& flags = *original::pad_flags(i);
        flags = on ? flags | kMayVibrate : flags & ~kMayVibrate;
    }
}

void Profile::reset(uint32_t keeps_rest) {
    if (!keeps_rest) zge::fill_bytes(this, 0, sizeof *this);
    std::ranges::fill(bonus_is_locked, uint8_t(1));
    for (auto& hero : costume_is_locked) hero[0] = 0, hero[1] = hero[2] = 1;
    std::fill_n(spare, 6, uint8_t(0));
    Settings& s = settings;
    s.music_volume = s.effects_volume = s.speech_volume = 100;
    s.sound_mode = 1;
    s.brightness = 50;
    s.film_subtitles = s.game_subtitles = is_there(original::kEuropeFile) || is_there(original::kFrenchFile);
    s.wide_screen = 0;                                      // the original copies a mark that is 0 in this edition
    s.vibration = s.default_difficulty = s.difficulty = s.invert_x = 1;
    s.invert_y = s.invert_pitch = 0;
    set_vibration(true);
    set_inversion(s);
}

// ---- from the profile to the front end -------------------------------------------------------------------------------------------------
void show_missions(Listener* l, int32_t* is_open, const MissionResult* results) {
    for (uint32_t i = 0; i < Profile::kMissions; ++i) is_open[i] = results[i].is_won;
    int32_t next[3];
    world::next_missions(reinterpret_cast<const world::MissionProgress*>(results), next);
    for (uint32_t i = 0; i < std::size(next); ++i) {
        if (next[i] == -1) continue;
        is_open[next[i]] = 1;
        l->set(path(names::kUnlockedMission, i + 1), next[i] + 1);
    }
}
void show_profile(Listener* l, Profile* p, int32_t) {
    const Settings& s = p->settings;
    const auto show_twice = [&](const Row& r) {
        const int32_t value = s.*r.value;
        l->set(r.name, kNoValue);
        l->set(r.name, value);
    };
    l->set(names::kDefaultDifficulty, s.default_difficulty + 1);
    original::set_audition(0);
    for (const Row& r : kSounds) show_twice(r);
    original::set_audition(1);
    for (const Row& r : kPicture) show_twice(r);
    for (const Row& r : kPlay) l->set(r.name, s.*r.value);
    set_vibration(s.vibration != 0);
    set_inversion(s);
    for (uint32_t hero = 0; hero < kHeroes; ++hero) {
        const uint32_t name = original::kHeroNames[hero].at;
        l->set(path(names::kCostume, name), p->costumes[hero] + 1);
        for (uint32_t i = 0; i < Profile::kUpgrades; ++i) l->set(path(names::kUpgrade, name, i + 1), p->upgrades[hero][i]);
        for (uint32_t i = 0; i < Profile::kCostumes; ++i) l->set(path(names::kCostumeIsLocked, name, i + 1), p->costume_is_locked[hero][i]);
    }
    for (uint32_t i = 0; i < Profile::kBonuses; ++i) l->set(path(names::kBonusIsLocked, i + 1), p->bonus_is_locked[i]);
    int32_t is_open[Profile::kMissions];
    show_missions(l, is_open, p->results);
    for (uint32_t i = 0; i < Profile::kMissions; ++i) {
        const MissionResult& r = p->results[i];
        l->set(path(names::kMissionTechnology, i + 1), r.technology);
        l->set(path(names::kMissionDossiers, i + 1), r.dossiers);
        l->set(path(names::kMissionMutations, i + 1), r.mutations);
        l->set(path(names::kMissionTime, i + 1), r.time);
        l->set(path(names::kMissionIsLocked, i + 1), !is_open[i]);
    }
    if (p->mission >= Profile::kMissions || !is_open[p->mission]) p->mission = 0; // a damaged file can name any
}
const ScreenMode* ScreenModes::mode(int32_t i) const {
    if (all && i >= 0 && i < count) return all.get() + i;
    return original::no_screen_mode();
}
int32_t ScreenModes::push(const ScreenMode& mode) {
    if (!all) return -1;
    if (count == room) {
        room += step;
        auto* const more = static_cast<ScreenMode*>(zge::original::c_malloc(uint32_t(room) * sizeof(ScreenMode)));
        std::copy_n(all.get(), count, more);
        zge::original::c_free(all.get());
        all = zge::ptr_to(more);
    }
    all.get()[count] = mode;
    return count++;
}
void show_resolutions(Listener* l) {
    char now[32];
    std::snprintf(now, sizeof now, "%dx%d", original::window_width(), original::window_height());
    const port::Temporary<std::array<char, 0x100>> name;
    zge::copy_text(name->data(), names::kResolutions);
    l->tree->call(Tree::Remove, name->data());
    l->add(name->data(), 0);
    const ScreenModes& all = original::screen_modes();
    for (int32_t i = 0, count = all.count; i < count; ++i) {
        std::snprintf(name->data(), name->size(), "%s%d", static_cast<const char*>(names::kResolutionOfList), i + 1);
        const char* const mode = all.mode(i)->name;
        l->add(name->data(), 0);
        l->set_text(name->data(), mode);
        if (std::strcmp(now, mode) == 0) l->set(names::kResolution, i + 1);
    }
}
void show_samplings(Listener* l) {
    const port::Temporary<std::array<char, 0x100>> name;
    const Sampling* const all = original::samplings();
    for (int32_t i = 0; i < 3; ++i) {
        if (all[i].works) continue;
        std::snprintf(name->data(), name->size(), "%s%d", static_cast<const char*>(names::kSamplingOfList), i + 1);
        l->tree->call(Tree::Remove, name->data());
    }
    const int32_t chosen = original::window_state().sampling;
    l->set(names::kSampling, all[chosen].works ? chosen + 1 : 0);
}
bool show(Listener* l, SavedGames* all, int32_t chosen) {
    const port::Temporary<std::array<char16_t, 0x200>> wide;
    for (int32_t i = 0; i < SavedGames::kProfiles; ++i) {
        const Profile& p = all->profiles[i];
        const char* const name = path(names::kProfileName, uint32_t(i + 1));
        const uint32_t length = widen(wide->data(), p.name);
        l->tree->call(Tree::SetText, name, wide->data(), length);
        l->set(path(names::kProfileIsValid, uint32_t(i + 1)), p.is_valid);
        l->set(path(names::kProfileMission, uint32_t(i + 1)), p.is_valid ? p.mission + 1 : 0);
        l->set(path(names::kProfileDangerRoom, uint32_t(i + 1)), p.is_valid ? p.danger_room : 0);
    }
    if (chosen == SavedGames::kNone) {
        Profile fresh;
        fresh.reset(false);
        show_profile(l, &fresh, chosen);
        return true;
    }
    show_profile(l, &all->profiles[chosen], chosen);
    input::read_settings();
    show_resolutions(l);
    show_samplings(l);
    input::original::registry()->store_number(original::kLastProfile, uint32_t(chosen));
    l->set(names::kShadows, original::window_state().shadows != 0);
    l->set(names::kMouseSensitivity, original::mouse_sensitivity());
    return true;
}

// ---- from the front end to the profile -------------------------------------------------------------------------------------------------
bool read_back(Listener* l, SavedGames* all, int32_t chosen) {
    for (int32_t i = 0; i < SavedGames::kProfiles; ++i) {
        l->text(path(names::kProfileName, uint32_t(i + 1)), all->profiles[i].name, original::kNoText);
        all->profiles[i].is_valid = l->number(path(names::kProfileIsValid, uint32_t(i + 1))) != 0;
    }
    if (chosen >= 0 && chosen < SavedGames::kProfiles) {
        Profile& p = all->profiles[chosen];
        const auto n = uint32_t(chosen + 1);
        const auto mission = uint8_t(l->number(path(names::kProfileMission, n)));
        p.mission = mission ? mission - 1 : 0;
        p.danger_room = l->number(path(names::kProfileDangerRoom, n));
        for (const auto& table : {std::span<const Row>(kSounds), std::span<const Row>(kPicture), std::span<const Row>(kPlay)})
            for (const Row& r : table) p.settings.*r.value = l->number(r.name);
        p.points = l->number(path(names::kProfilePoints, n));
        for (uint32_t i = 0; i < Profile::kMissions; ++i) {
            p.results[i].technology = uint8_t(l->number(path(names::kMissionTechnology, i + 1)));
            p.results[i].dossiers = uint8_t(l->number(path(names::kMissionDossiers, i + 1)));
            p.results[i].mutations = uint8_t(l->number(path(names::kMissionMutations, i + 1)));
        }
        for (uint32_t hero = 0; hero < kHeroes; ++hero) {
            const uint32_t name = original::kHeroNames[hero].at;
            p.costumes[hero] = uint8_t(l->number(path(names::kCostume, name)) - 1);
            for (uint32_t i = 0; i < Profile::kUpgrades; ++i) p.upgrades[hero][i] = uint8_t(l->number(path(names::kUpgrade, name, i + 1)));
            for (uint32_t i = 0; i < Profile::kCostumes; ++i) p.costume_is_locked[hero][i] = uint8_t(l->number(path(names::kCostumeIsLocked, name, i + 1)));
        }
        for (uint32_t i = 0; i < Profile::kBonuses; ++i) p.bonus_is_locked[i] = uint8_t(l->number(path(names::kBonusIsLocked, i + 1), 1));
    }
    WindowState& w = original::window_state();
    int32_t &width = original::window_width(), &height = original::window_height();
    if (w.size_is_new) {
        w.old_width = width;
        w.old_height = height;
        width = w.chosen_width;
        height = w.chosen_height;
        if (w.old_width != width || w.old_height != height) original::device_is_outdated() = original::views_are_outdated() = 1;
        w.size_is_new = 0;
    }
    if (w.sampling_is_new) {
        original::device_is_outdated() = original::views_are_outdated() = 1;
        w.sampling_is_new = 0;
    }
    input::set_mouse_speed();
    input::store_settings();
    return true;
}

// ---- loading and saving ----------------------------------------------------------------------------------------------------------------
bool Saves::attach(Tree* t) {
    tree = zge::ptr_to(t);
    for (const OriginalText name : {names::kActiveScreen, names::kNewProfile, names::kCurrentProfile, names::kSaving, names::kLoading, names::kDeleting, names::kCheckCard, names::kDialogResponse})
        if (!listen(name)) return false;
    set(names::kUpdateProfile, 0);
    const int32_t mutations = original::progress().mutations_at_start;
    set(path(names::kMutationsAtStart), mutations);
    const bool prompts = original::shows_bonus_prompt() != 0;
    set(path(names::kShowBonus), prompts);
    set(path(names::kAllowCheats), 0);
    return true;
}
void Saves::tell_later(const char* name, int32_t value) {
    front_end->set_later(name, value);
    if (!watches_card) return;
    card_is_in = 0;
    save_library::watch_card(guest::to_guest(this), original::kCardPutIn, original::kCardTakenOut);
}
void Saves::start_empty(uint8_t tells) {
    SavedGames& all = *saved_games();
    zge::fill_bytes(&all, 0, sizeof all);
    for (Profile& p : all.profiles) p.reset(true);
    all.chosen = SavedGames::kNone;
    show(this, &all, SavedGames::kNone);
    if (tells) set(names::kUpdateProfile, 1);
}
void Saves::find_profiles() {
    shall_load = 0;
    set(names::kLoadingProfiles, 1);
    original::card().find({original::kFound}, this);
}
void Saves::load() {
    saved_games()->chosen = SavedGames::kNone;
    set(names::kCurrentProfile, 0);
    if (!original::forgets_profiles()) return;
    start_empty(false);
    find_profiles();
}
void Saves::save() {
    SavedGames* const all = saved_games();
    read_back(this, all, all->chosen);
    zge::copy_bytes(original::card().memory.get(), all, sizeof *all);
    original::card().begin(Card::ShallSave, {original::kSaved}, this);
}
void Saves::delete_chosen() {
    SavedGames* const file = original::card().memory.get();
    zge::copy_bytes(file, saved_games(), sizeof *file);
    file->profiles[file->chosen].reset(false);
    original::card().is_last = !std::ranges::any_of(file->profiles, [](const Profile& p) { return p.is_valid != 0; });
    original::card().begin(Card::ShallDelete, {original::kDeleted}, this);
}
void Saves::replace_damaged() {
    set(names::kLoadingProfiles, 2);
    original::saving_failed() = 1;
    set(names::kCorruptProfile, 1);
    SavedGames& all = *saved_games();
    all.chosen = 0;
    set(names::kCurrentProfile, 1);
    for (Profile& p : all.profiles) p.reset(false);
    zge::copy_text(all.profiles[0].name, original::kNoName);
    all.profiles[0].is_valid = 1;
    show(this, &all, 0);
    set(names::kCheckCard, 0);
    tell_later(names::kSwitchScreen, 8);
}
void saved(Saves* s, int32_t result) {
    if (result == Card::Damaged) original::saving_failed() = 1;
    s->tell_later(names::kSaving, 2);
}
void found(Saves* s, int32_t result) {
    if (result != Card::Done) return loaded(s, result);
    original::card().begin(Card::ShallRead, {original::kLoaded}, s);
}
bool SavedGames::is_sound() const {
    return std::ranges::all_of(profiles, [](const Profile& p) { return std::ranges::contains(p.name, 0) && p.mission < Profile::kMissions; });
}
void loaded(Saves* s, int32_t result) {
    if (result == Card::Damaged || (result == Card::Done && !original::card().memory->is_sound())) return s->replace_damaged();
    if (result == Card::Done) {
        SavedGames* const all = saved_games();
        zge::copy_bytes(all, original::card().memory.get(), sizeof *all);
        all->chosen = SavedGames::kNone;
        s->set(names::kCurrentProfile, 0);
        show(s, all, SavedGames::kNone);
    }
    s->tell_later(names::kLoadingProfiles, 2);
    if (result == Card::Done) original::forgets_profiles() = 0;
}
void deleted(Saves* s, int32_t result) {
    constexpr uint32_t kCurrentUser = 0x80000001, kMayDelete = 0x10000;
    if (result == Card::Cancelled) return s->tell_later(names::kDeleting, -1);
    if (result == Card::Removed && s->card_is_in) {
        s->set(names::kDeleting, -1);
        return s->find_profiles();
    }
    if (result == Card::Done) {
        SavedGames& all = *saved_games();
        const port::Temporary<std::array<char, 400>> key;
        const port::Temporary<std::array<char, 100>> name;
        const port::Temporary<addr> opened;
        std::snprintf(key->data(), key->size(), "Software\\%s\\%s", static_cast<const char*>(original::kCompany), static_cast<const char*>(original::kGameKey));
        std::snprintf(name->data(), name->size(), "Profile%d", all.chosen);
        original::call_windows<int>(original::kOpenKey, kCurrentUser, key->data(), 0u, kMayDelete, &*opened);
        original::call_windows<int>(original::kDeleteKey, *opened, name->data());
        original::call_windows<int>(original::kCloseKey, *opened);
        all.profiles[all.chosen].reset(false);
        show(s, &all, SavedGames::kNone);
        all.chosen = SavedGames::kNone;
        s->set(names::kCurrentProfile, 0);
        s->tell_later(names::kDeleting, 2);
    } else {
        s->shall_reset = 1;
        s->tell_later(names::kDeleting, -1);
    }
    s->set(names::kDeleting, 0);
}
void card_put_in(Saves* s) {
    s->card_is_in = 1;
    if (!s->watches_card || original::card().state == Card::WasRemoved) return;
    s->set(names::kLoadingProfiles, 1);
    s->shall_reset = s->shall_load = 1;
}
void card_taken_out(Saves* s) {
    s->card_is_in = 0;
    if (!s->watches_card) return;
    s->shall_load = 0;
    s->shall_reset = 1;
    s->set(names::kLoadingProfiles, 2);
    if (original::card().state == Card::ShallDelete) original::card().choose(Card::IsGone);
}

void Saves::changed(const char* name, int32_t value) {
    enum Screen : int32_t { Start = 1, Press = 2, Menu = 4 };
    if (front_end->asks && is(name, names::kDialogResponse)) {
        if (!value) return;
        original::card().choose(value - 1);
        set(names::kDialogResponse, 0);
    } else if (is(name, names::kCheckCard)) {
        watches_card = value != 0;
        if (value) load();
    } else if (is(name, names::kActiveScreen)) {
        if (value == Start) pictures_to_film = 3;
        else if (value == Press) {
            set(names::kLoadingProfiles, 2);
            original::saving_failed() = 0;
            original::forgets_profiles() = 1;
        } else if (value == Menu) original::saving_failed() = 0;
    } else if (is(name, names::kNewProfile) && value) {
        const int32_t chosen = number(names::kCurrentProfile) - 1;
        saved_games()->chosen = chosen;
        profile()->reset(uint32_t(chosen));                 // so only the first one is empty before
        text(path(names::kProfileName, uint32_t(chosen + 1)), profile()->name, original::kNoText);
        show(this, saved_games(), chosen);
        set(name, 0);
        save_library::set_card_is_busy(1);
    } else if (is(name, names::kCurrentProfile)) saved_games()->chosen = value - 1;
    else if (value != 1) return;
    else if (is(name, names::kSaving)) {
        profile()->is_valid = 1;
        if (original::saving_failed()) front_end->set_much_later(name, 2, 1);
        else save();
    } else if (is(name, names::kDeleting)) {
        if (original::saving_failed()) front_end->set_much_later(name, 2, 1);
        else delete_chosen();
    } else if (is(name, names::kLoading)) set(names::kLoading, show(this, saved_games(), saved_games()->chosen) ? 2 : -1);
}
} // namespace xmn::menus::sidecar
