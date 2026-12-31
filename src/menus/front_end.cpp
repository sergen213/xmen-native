#include "zge/director.h"
#include "zge/libraries.h"
#include "menus/front_end.h"
#include "heroes/scenes.h"
#include "heroes/camera.h"
#include "menus/original_sidecar.h"
#include "core/log.h"
#include "world/game_state.h"
#include "world/level.h"
#include "zge/animation_player.h"
#include "zge/memory.h"
#include "zge/renderer.h"
#include "zge/text.h"
#include <cfloat>
#include <cstdio>
#include <string_view>

namespace xmn::menus::sidecar {
namespace names = original::names;
namespace {
void give_back(zge::ClassPool* pool, void* p) {
    *static_cast<zge::AnyPtr*>(p) = pool->unused;
    pool->unused = {guest::to_guest(p)};
}
constexpr uint32_t kUsualHero = 9;                          // the one the level names
constexpr uint32_t kZone = 0x802;
constexpr int32_t kConsoleFrontEnd = 32;                    // the level "Fes.Fes"
enum State : uint32_t { Launch = 0, Menu = 1 };
enum Screen : int32_t { TitleScreen = 2, ThirdScreen = 3, LevelScreen = 0x14 };
uint32_t hash(const char* text) { return zge::name_hash(0, text); }
const void* find_scene(uint32_t name) { return zge::find_library_script(hash(original::kFrontEndLibrary), name); }
void start_scene(void* s) { port::virtual_call<void>(s, zge::Director::Start, 0u); }
void end_scene(zge::Director* s) {
    s->finish();
    port::virtual_call<void>(s, zge::Director::Update, 1.0f);
}
void show_progress(uint32_t a = 0, uint32_t b = 0) { original::show_loading(original::loading_screen(), a, b); }
} // namespace

// ---- start and end ---------------------------------------------------------------------------------------------------------------------
int32_t language_of_tree(uint32_t language) {
    static constexpr int32_t kNumbers[] = {0, 0, 1, 4, 3, 2, 5};
    return language < std::size(kNumbers) ? kNumbers[language] : 0;
}
FrontEnd* FrontEnd::construct() {
    original::construct_front_end_base(this);
    table = original::kFrontEndTable;
    hardware.table = original::kHardwareTable;
    hardware.front_end = zge::ptr_to(this);
    hardware.screen_takes_input = 1;
    hardware.tree = {};
    settings_menu.table = original::kSettingsMenuTable;
    settings_menu.tree = {};
    saves.table = original::kSavesTable;
    saves.tree = {};
    saves.front_end = zge::ptr_to(this);
    saves.only_cleared[0] = saves.only_cleared[1] = saves.shall_reset = saves.shall_load = saves.card_is_in = saves.watches_card = 0;
    saves.pictures_to_film = -1;
    unused[0] = {original::kUnusedListenerTable, {}};
    unused[1] = {original::kUnusedListenerTable2, {}};
    for (world::SoundSlot& s : sounds) original::make_sound(&s, 0);
    for (world::SoundSlot& s : voices) original::make_slot(&s);
    script = {};
    script_is_over = only_cleared[1] = only_cleared[0] = 0;
    music = {};
    next_voice = 0;
    return this;
}
void FrontEnd::destruct() {
    table = original::kFrontEndTable;
    for (uint32_t i = kSounds; i-- > 0;) original::destroy_slot(&voices[i]);
    for (uint32_t i = kSounds; i-- > 0;) original::destroy_sound(&sounds[i]);
    unused[1].table = unused[0].table = saves.table = settings_menu.table = hardware.table = original::kListenerTable;
    original::destruct_front_end_base(this);
}
bool FrontEnd::start() {
    static constexpr OriginalText kPackages[] = {original::kEnglishPackage, original::kEnglishPackage, original::kFrenchPackage, original::kSpanishPackage, original::kGermanPackage,
        original::kItalianPackage, original::kDutchPackage};
    const uint32_t language = original::language();
    if (!original::open_packages(this, original::kMainPackage, language < std::size(kPackages) ? kPackages[language] : original::kEnglishPackage)) return false;
    show_progress();
    set(names::kLanguage, language_of_tree(original::language()));
    set(names::kPreUi, 0);
    list_levels();
    show_progress();
    set_text(names::kGameVersion, original::game_version());
    set(names::kPressStart, 0);
    for (const OriginalText n : {names::kPressStart, names::kLaunchMission, names::kScriptTells, names::kScriptIsDone, names::kSkipScript}) listen(n);
    set(names::kSkipScript, 0);
    listen(names::kCurrentProfile);
    listen(names::kScript);
    show_progress();
    for (uint32_t i = 0; i < kSounds; ++i) {
        const char* const name = names::sounds()[i].get();
        add(name, 0);
        listen(name);
    }
    show_progress();
    add(names::kKillSound, 0);
    listen(names::kKillSound);
    hardware.attach(tree.get());
    settings_menu.attach(tree.get());
    saves.attach(tree.get());
    unused[0].tree = tree;
    listen(names::kActiveScreen);
    show_progress();
    if (starts_fresh) {
        saves.start_empty(true);
        set_first_screen(1);
    } else {
        SavedGames* const all = saved_games();
        show(this, all, all->chosen);
        set(names::kCurrentProfile, all->chosen + 1);
    }
    show_progress();
    music = {original::take_music(original::kMenuMusic)};
    if (music) {
        const port::Temporary<world::SoundSlot> sound;
        original::make_sound(&*sound, 0);
        original::name_sound(&*sound, original::kMenuMusic, 0, 1);
        original::set_music(music.value, &*sound);
        auto& m = *static_cast<original::Music*>(music.get());
        m.cleared_first = 0;
        m.first_limit = m.second_limit = FLT_MAX;
        m.volumes[0] = m.volumes[1] = m.volumes[2] = 1;
        m.cleared_last = 0;
        original::destroy_sound(&*sound);
        if (original::start_values().first_screen != 1) original::play_music(music.value);
    }
    original::load_scenes(this);
    run_script(hash(original::kBlankCamera), false, true);
    show_progress(1, 0);
    original::end_loading(original::loading_screen());
    original::prepare_camera(this);
    set(names::kSwitchScreen, original::start_values().first_screen);
    set_first_screen(-1);
    original::front_end_runs() = 1;
    return true;
}
int FrontEnd::update(float seconds) {
    hardware.update();
    saves.update();
    original::update_front_end_base(this, seconds);
    zge::update_directors(seconds);
    if (script_is_over) {
        set(names::kScriptIsDone, 1);
        script_is_over = 0;
    }
    zge::update_all_animations(seconds);
    return 1;
}
void enter_front_end() {
    zge::release_all_thrown();
    auto* const f = static_cast<FrontEnd*>(original::allocate(sizeof(FrontEnd), kZone, original::kNew));
    f->construct();
    f->starts_fresh = take_fresh_start();
    f->has_scenes = original::start_values().has_scenes;
    original::set_level(f);
    f->start();
}
int update_front_end(float seconds) {
    if (original::film_runs()) {
        original::update_film(seconds);
        return 1;
    }
    if (original::film_is_over()) {
        original::end_film();
        auto* const f = original::the_level();
        heroes::reset_view_camera();
        original::prepare_camera(f);
        original::film_is_over() = 0;
        f->set(names::kSwitchScreen, TitleScreen);
        if (f->music) original::play_music(f->music.value);
    }
    return original::the_level()->update(seconds);
}
void leave_front_end() {
    auto* const f = original::the_level();
    original::close_packages(f);
    if (f) {
        f->destruct();
        original::release(f);
    }
    zge::release_all_thrown();
}
void FrontEnd::set_later(const char* name, int32_t value) { original::set_later(this, name, value); }
void FrontEnd::set_much_later(const char* name, int32_t value, uint32_t pictures) {
    much_later = pictures;
    zge::copy_text(much_later_name, name);
    much_later_value = value;
}

// ---- scenes behind the menus -----------------------------------------------------------------------------------------------------------
Script* Script::construct(const void* scene, FrontEnd* f) {
    reinterpret_cast<heroes::SceneInstance*>(this)->construct_base(scene, 1);
    table = original::kScriptTable;
    listener_table = original::kScriptListenerTable;
    front_end = zge::ptr_to(f);
    return this;
}
void Script::destruct() {
    table = original::kScriptTable;
    listener_table = original::kScriptListenerTable;
    if (front_end) {
        front_end->script = {};
        front_end->script_is_over = 1;
    }
    reinterpret_cast<heroes::SceneInstance*>(this)->destroy_base();
}
Script* Script::destroy(uint32_t with_memory) {
    destruct();
    if (with_memory & 1) give_back(&original::scripts(), this);
    return this;
}
void FrontEnd::run_script(uint32_t name, uint32_t tells, uint32_t is_over) {
    set(names::kScriptIsDone, 0);
    if (!has_scenes) {
        if (!tells) return;
        script = {};
        script_is_over = 1;
        return;
    }
    const void* const scene = find_scene(name);
    if (!scene) return;
    zge::Director* running = nullptr;
    if (tells) {
        script = zge::ptr_to(static_cast<Script*>(original::scripts().take())->construct(scene, this));
        running = script->director();
    } else {
        void* const made = original::new_scene(sizeof(heroes::SceneInstance));
        running = reinterpret_cast<zge::Director*>(static_cast<heroes::SceneInstance*>(made)->construct_base(scene, 1));
    }
    start_scene(running);
    if (is_over) end_scene(running);
}

// ---- values that change ----------------------------------------------------------------------------------------------------------------
void FrontEnd::number_changed(const char* name, int32_t value) {
    if (is(name, names::kActiveScreen)) {
        if (value != TitleScreen && value != ThirdScreen && value != LevelScreen) return;
        if (value == TitleScreen) run_script(hash(original::kBlankCamera), false, false);
        use_first_pad();
        set_later(nullptr, 0);
    } else if (value && is(name, names::kPressStart)) {
        use_pad_that_starts();
        set(name, 0);
    } else if (is(name, names::kCurrentProfile)) saved_games()->chosen = value - 1;
    else if (is(name, names::kSkipScript)) {
        if (value != 1) return;
        set(names::kSkipScript, 0);
        if (script) script->director()->finish();
    } else if (is(name, names::kLaunchMission)) launch_mission();
}
void FrontEnd::launch_mission() {
    constexpr uint32_t kChases[] = {0x10, 0xe, 0xf};        // the levels behind the last mission
    SavedGames* const all = saved_games();
    read_back(this, all, all->chosen);
    const auto mission = uint8_t(number(original::format_two_numbers(names::kChosenMission, uint32_t(saved_games()->chosen + 1), 0)) - 1);
    profile()->mission = mission;
    void* const missions = original::missions();
    original::next_level() = world::level_of_mission(missions, mission);
    original::next_hero() = world::hero_of_spawn(kUsualHero);
    const uint32_t last = uint8_t(world::mission_count() - 1);
    if (mission > last && mission - last <= std::size(kChases)) {
        original::next_level() = kChases[mission - last - 1];
        settings()->difficulty = 1;
    }
    original::show_film_or_enter(world::first_text_of_level(), 0, 0, 0, 0, 0);
}
void FrontEnd::launch_level() {
    const port::Temporary<std::array<char, 0x200>> mission, stage;
    original::start_values().debug_is_on = 1;
    text(names::kMissionToLaunch, mission->data(), original::kNoText);
    text(names::kStageToLaunch, stage->data(), original::kNoText);
    const int32_t level = world::LevelNames::number_of(guest::ptr<world::LevelNames>(original::levels()), mission->data(), stage->data());
    if (level < 0 || level == kConsoleFrontEnd) { // the original goes on, with a level without a character or none
        log::warn(log::Cat::Missions, "the front end of the console version cannot be started as a level; the list opens again");
        original::enter_state(Menu);                        // after a choice the list accepts no input
        return;
    }
    original::next_level() = uint32_t(level);
    original::next_hero() = world::hero_of_spawn(kUsualHero);
    settings()->difficulty = 1;
    profile()->mission = world::mission_of_level(original::missions(), uint32_t(level));
    original::enter_state(Launch);
}
void FrontEnd::text_changed(const char* name, const char16_t* text) {
    constexpr uint32_t kHeardSounds = 4;                    // the original looks for no more of the ten
    const uint32_t changed = hash(name);
    if (changed == hash(names::kScript)) {
        if (!*text) return;
        char script_name[0x200];
        narrow(script_name, text);
        set_text(names::kScript, original::kNoText);
        const bool tells = number(names::kScriptTells) != 0;
        set(names::kScriptTells, 0);
        run_script(hash(script_name), tells, false);
        return;
    }
    if (changed == hash(names::kStageToLaunch)) return launch_level();
    if (!*text) return;
    for (uint32_t i = 0; i < kHeardSounds; ++i)
        if (changed == hash(names::sounds()[i].get())) {
            const port::Temporary<std::array<char, 0x200>> sound;
            narrow(sound->data(), text);
            play(i, sound->data());
        }
    if (changed == hash(names::kKillSound)) {
        char sound[0x200];
        narrow(sound, text);
        set_text(names::kKillSound, original::kNoText);
        stop_sound(sound);
    }
}
void FrontEnd::play(uint32_t value, const char* name) {
    constexpr uint32_t kPlays = 1;
    for (uint32_t tries = 0; tries < kSounds && voices[next_voice].flags & kPlays; ++tries) next_voice = (next_voice + 1) % kSounds;
    original::name_sound_by_text(&sounds[next_voice], name, 0, 1);
    original::release_slot(&voices[next_voice]);
    original::play_in_slot(&voices[next_voice], &sounds[next_voice], nullptr, 0, 0, 0, 1, -1);
    set_text(names::sounds()[value].get(), original::kNoText);
}
void FrontEnd::stop_sound(const char* name) {
    const port::Temporary<world::SoundSlot> wanted;
    original::make_sound(&*wanted, 0);
    original::name_sound(&*wanted, hash(name), 0, 1);
    for (uint32_t i = 0; i < kSounds; ++i)
        if (original::is_same_sound(&*wanted, &sounds[i])) original::stop_slot(&voices[i]);
    original::destroy_sound(&*wanted);
}

// ---- the list of levels for the developers -----------------------------------------------------------------------------------------------
void FrontEnd::add_level(int32_t level, const char* title, const Ptr<const char>* stages, int32_t count) {
    const port::Temporary<int32_t> folder;
    tree->call(Tree::KindOf, static_cast<const char*>(names::kDebug), &*folder);
    add(names::kLevels, *folder);
    const port::Temporary<std::array<char, 0x80>> name;
    const auto path = [&](OriginalText t, int32_t stage = 0) { std::snprintf(name->data(), name->size(), t, level, stage); return name->data(); };
    add(path(names::kLevel), *folder);
    add(path(names::kLevelName), 0);
    set_text(name->data(), title);
    add(path(names::kStages), *folder);
    for (int32_t i = 0; i < count; ++i) {
        add(path(names::kStage, i + 1), *folder);
        add(path(names::kStageName, i + 1), 0);
        set_text(name->data(), stages[i].get());
        add(path(names::kStageDescription, i + 1), 0);
        set_text(name->data(), world::no_level_name());
    }
}
void FrontEnd::list_levels() {
    // A title, then its stages: these begin with a dot. "!!" in front of a title hides them.
    tree->call(Tree::Remove, static_cast<const char*>(names::kLevels));
    listen(names::kStageToLaunch);
    uint32_t left = world::level_name_count();
    const Ptr<const char>* name = original::level_name_table();
    for (int32_t number = 1; left;) {
        const char* const title = (name++)->get();
        --left;
        if (!title) break;
        Ptr<const char> stages[0x100];
        int32_t count = 0;
        for (; left && name->get()[0] == '.'; ++name, --left) stages[count++] = zge::ptr_to(name->get() + 1);
        if (!std::string_view(title).starts_with("!!")) add_level(number++, title, stages, count);
    }
    set(names::kDebugOn, int32_t(original::start_values().debug_is_on));
}
} // namespace xmn::menus::sidecar
