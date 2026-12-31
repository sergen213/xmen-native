#include "zge/program_exit.h"
#include "zge/director.h"
#include "zge/frame.h"
#include "zge/scene_effects.h"
#include "zge/animation_script.h"
#include "zge/animation_player.h"
#include "zge/memory.h"
#include "zge/engine.h"
#include "zge/renderer.h"
#include "zge/draw_list.h"
#include "zge/loading_picture.h"
#include "world/sound_files.h"
#include "world/sound_program.h"
#include "world/engine_hooks.h"
#include "world/program.h"
#include "world/character_proxy.h"
#include "world/game_state.h"
#include "world/hero_values.h"
#include "world/level.h"
#include "world/loaders.h"
#include "world/loading_screen.h"
#include "world/pads.h"
#include "world/subtitles.h"
#include "zge/cloth.h"
#include "zge/fast_paths.h"
#include "zge/text.h"
#include "zge/xml.h"

namespace xmn::world {
namespace {
namespace old = original;
using Mode = ProgramMode;
constexpr float kPadStep = 0.0333000012f;
uint32_t mode() { return uint32_t(old::program_mode()); }
bool reads_files(uint32_t mode) { return int32_t(mode) >= 0 && (mode <= Mode::CutScene || mode == 5); }
void delete_object(addr object) { if (object) port::virtual_call<void>(guest::ptr(object), 0, 1); }
void end_what_a_mode_leaves() {
    if (int32_t(mode()) >= 0 && mode() <= Mode::CutScene) {
        forget_sounds_of_mode();
        reset_subtitles();
    }
    old::end_all_scenes();
    xmn::zge::release_all_thrown();
    xmn::zge::forget_scene();
    xmn::zge::release_class_pools();
}
bool end_mode() {                                          // false: there was nothing to end
    if (mode() == Mode::None) return false;
    const addr end = old::program_modes()[mode()].end;
    if (!end) return false;
    old::plain<void()>(end)();
    end_what_a_mode_leaves();
    return true;
}
}
// ---- modes
addr objects_of_mode() { return old::program_mode() < int32_t(Mode::None) ? old::program_modes()[old::program_mode()].objects : 0; }
void set_objects_of_mode(addr objects) { old::program_modes()[old::program_mode()].objects = objects; }
void begin_reading(uint32_t mode) {
    old::program_reads_files() = 1;
    if (!reads_files(mode)) return;
    GameXmlLoader::create();
    LoaderManager* const files = LoaderManager::create();
    auto* const xml = guest::ptr<GameXmlLoader>(old::xml_loader_place());
    LoaderManager::join(files, xml ? reinterpret_cast<Loader*>(xml->loader) : nullptr);
    load_sounds_of_mode();
    old::start_script_scope();
    create_effect_loaders();
    create_subtitle_loader();
    new_ears_of_pad(0)->objects[0] = port::virtual_call<addr>(guest::ptr(old::camera()), 6);
}
void end_reading(uint32_t mode) {
    old::program_reads_files() = 0;
    if (!reads_files(mode)) return;
    old::end_script_scope();
    delete_effect_loaders();
    GameXmlLoader::end();
    LoaderManager::end();
    finish_sounds_of_mode();
    delete_subtitle_loader();
    reinterpret_cast<uint8_t*>(ears_of_pad(0))[0x29] |= 2;
}
void change_mode(uint32_t to) {
    if (end_mode()) xmn::zge::end_draw_heap();
    Mode& m = old::program_modes()[to];
    old::program_mode() = int32_t(to);
    m.next = Mode::None;
    if (!m.begin) return;
    begin_reading(to);
    old::plain<void()>(m.begin)();
    end_reading(to);
}
void ask_for_mode(uint32_t to) {
    if (mode() == Mode::None) change_mode(to);
    else old::program_modes()[mode()].next = to;
}
void ask_for_menu() { ask_for_mode(Mode::Menu); }          // the original asks 0x611ce0 first and then does the same either way
int step_program(float dt) {
    uint8_t& flags = old::program_flags();
    if (flags & MeasuresTime) {
        const char* const level = short_name_of_level(old::level_kind());
        if (flags & StartsTimeLog) {
            StepLog::start(old::formatted(text::kTimeLog, level), 0);
            flags &= ~StartsTimeLog;
        }
        float& rest = old::time_to_quit();
        if (rest < 0) {
            if (mode() == Mode::Menu) {
                flags &= ~(MeasuresTime | StartsTimeLog);
                rest = 0;
            }
        } else {
            const x87 left = rest - x87(dt);
            rest = left;
            if (left < 0) {
                old::asks_for_menu() = 1;
                StepLog::finish();
            }
        }
    }
    if (uint32_t& next = old::program_modes()[mode()].next; next != Mode::None) {
        const uint32_t to = next;
        next = Mode::None;
        change_mode(to);
    }
    const auto step = old::plain<int(float)>(old::program_modes()[mode()].step);
    if (mode() == Mode::FirstPicture) return step(dt);
    if (mode() != Mode::Movie) {
        update_sounds(dt);
        update_subtitles(dt);
    }
    const int result = step(dt);
    old::step_camera(old::camera(), float(time_step()));
    old::update_console(dt);
    return result;
}
int begin_first_picture() {
    old::time_of_first_picture() = 0;
    return 1;
}
int step_first_picture(float dt) {
    constexpr float kSeconds = 3;
    float& time = old::time_of_first_picture();
    const x87 now = dt + x87(time);
    time = now;
    if (!(now > kSeconds)) return 1;
    if (xmn::zge::loading_picture_shown()) {
        xmn::zge::set_loading_picture_shown(0);
        zge::end_loading_picture();
    }
    if (old::level_kind()) {
        old::hero_kind() = hero_of_spawn(old::hero_kind());
        change_mode(Mode::Level);
    } else ask_for_menu();
    return 1;
}
int begin_menu() {
    LoadingScreen* const screen = old::loading_screen();
    LoadingScreen::begin(screen, text::kLoadingScreenFile, LevelNames::loading_picture(names_of_levels(), old::level_kind(), old::picture_name()), 1000, 0, 0);
    LoadingScreen::show(screen, 0, 0);
    LoaderManager::load(old::loader_manager().get(), text::kShellLoads, 0, 1);
    LoadingScreen::show(screen, 0, 0);
    LoadingScreen::show(screen, 0, 0);
    const int result = old::create_menu();
    for (uint32_t i = 0; i < 33; ++i) {
        update_pads(kPadStep);
        xmn::zge::release_all_thrown();
    }
    return result;
}
int step_menu(float dt) { return old::step_menu(dt); }
void end_menu() { old::end_menu(); }
void open_wanted_menu() {
    forget_files_that_load();
    if (old::shows_movies() && !guest::ref<Game>(objects_of_mode()).skips_movies) old::play_movie(second_text_of_level(), Mode::Menu, 0, 0, 0, 0);
    else ask_for_mode(Mode::Menu);
}
uint32_t movie_goes_on() {
    if (old::running_movie()) return old::movie_runs(old::running_movie()) != 0;
    return old::movie_has_begun() ? 0 : old::movie_is_wanted();
}
uint32_t wants_movie() { return old::movie_is_wanted(); }
void switch_movies_off(uint8_t v) { old::movies_are_off() = v; }
void switch_movies_off_by_option() { switch_movies_off(1); }
uint32_t state_of_front_end() { return old::front_end_state(); }
int update_pictures_of_effects() {
    const auto step = float(time_step());
    port::call_at_depth(8);
    old::update_effects(step);
    return 1;
}
LevelNames* names_of_levels() { return old::level_names_place().get(); }

// ---- its beginning and its end
void* tuning_table() {
    auto* const table = static_cast<NumberTable*>(old::tuning_of_program());
    if (!(old::tuning_is_made() & 1)) {
        old::tuning_is_made() |= 1;
        NumberTable::construct(table);
        zge::at_exit(old::kDestroyTuning);
    }
    return table;
}
void start_program(uint32_t count, addr words) {
    constexpr uint32_t kUsualMode = 2, kPictureOrder = 10, kPictureKinds = 0x3f, kLine = 0x38f, kSounds = 0x190;
    old::exchange_default_mode(kUsualMode);
    xmn::zge::start_directors();
    xmn::zge::start_scene_effects();
    zge::register_fast_path_readers();
    zge::register_cloth_readers();
    start_hero_values();
    old::language_of_program() = old::language();
    old::start_gui();
    old::start_front_end();
    old::load_tuning(tuning_table(), text::kTuningFile, nullptr);
    prepare_pads();
    start_sounds();
    make_subtitle_lines();
    old::start_effects();
    old::frame_call_of_program() = old::add_frame_call(kPictureOrder, old::kUpdateEffectPictures, 0, kPictureKinds, old::kCoreFile, kLine);
    old::create_common_table(old::sound_table(), kSounds);
    old::program_mode() = Mode::None;
    old::level_kind() = 0;
    old::hero_kind() = 9;                                  // the one that the level names
    old::program_flags() = (old::program_flags() & ~(MeasuresTime | StartsTimeLog)) | Unknown8;
    old::time_to_quit() = 0;
    old::unknown_flags_8bd9f8() &= 0x80;
    old::picture_name() = 0;
    old::program_text() = {};
    old::controller_is_missing() = 0;
    old::unknown_8bdd40() = 1;
    const addr camera = old::allocate(0x130);
    old::camera_place() = camera ? old::construct_camera(camera, nullptr) : 0;
    xmn::zge::start_animation_scripts();
    xmn::zge::start_players();
    for (const old::ActionClass& c : old::kActionClasses) old::add_action_class(c.name, c.create);
    for (const old::ActionClass& c : old::kReplacedActionClasses) {
        old::remove_action_class(c.name);
        old::add_action_class(c.name, c.create);
    }
    old::add_effect_classes();
    auto* const names = guest::ptr<LevelNames>(old::allocate(sizeof(LevelNames)));
    old::level_names_place() = to_ptr(names ? LevelNames::construct(names) : nullptr);
    Local<old::CommandLine> line;
    *line = {old::kCommandOptions, 0x1a};
    old::read_command_line(&*line, count, words);
    xmn::zge::start_design_readers();
    change_mode(Mode::FirstPicture);
}
void end_program() {
    end_mode();
    if (LevelNames* const names = old::level_names_place().get()) {
        LevelNames::destruct(names);
        zge::operator_delete(names);
    }
    old::level_names_place() = {};
    xmn::zge::end_players();
    if (old::camera_place()) port::virtual_call<void>(guest::ptr(old::camera_place()), 7, 1);
    old::camera_place() = 0;
    xmn::zge::end_animation_scripts();
    if (char* const text = old::program_text().get()) {
        old::release_block(text, uint32_t(std::strlen(text)) + 1);
        old::program_text() = {};
    }
    forget_subtitle_lines();
    end_sound_program();
    old::end_gui();
    end_hero_values();
    xmn::zge::end_scene_effects();
    if (old::frame_call_of_program()) xmn::zge::remove_frame_call(guest::ptr<zge::FrameCall>(old::frame_call_of_program()));
    old::frame_call_of_program() = 0;
    old::end_effects();
}

// ---- readers of files
void destruct_scope(zge::XmlScope* s) {
    s->table = old::kScopeTable;
    if (s->flags & Loader::IsKnown) zge::remove(s);
}
zge::XmlScope* delete_scope(zge::XmlScope* s, uint32_t with_memory) {
    destruct_scope(s);
    if (with_memory & 1) old::release_memory(s);
    return s;
}
void create_effect_loaders() {
    for (const old::ScopeClass& c : old::kEffectLoaders) {
        auto* const s = guest::ptr<zge::XmlScope>(allocate_scope(sizeof(zge::XmlScope)));
        if (s) {
            s->table = old::kScopeTable;
            s->tag = c.tag;
            s->flags &= ~Loader::IsKnown;
            guest::ptr<zge::XmlScopes>(old::xml_loader_place())->add(s);
            s->table = c.table;
        }
        old::effect_loaders()[c.place] = guest::to_guest(s);
    }
}
void delete_effect_loaders() { for (uint32_t i : {0u, 1u, 3u, 2u}) delete_object(old::effect_loaders()[i]); }
uint32_t GameXmlLoader::create() {
    auto* const x = guest::ptr<GameXmlLoader>(old::allocate(sizeof(GameXmlLoader)));
    if (x) {
        x->scopes.next = x->scopes.previous = to_ptr(&x->scopes);
        Loader::construct(reinterpret_cast<Loader*>(x->loader), zge::name_hash(0, "XML"), 0);
        x->loader[0] = old::kXmlLoaderInnerTable;
        guest::ref<addr>(guest::to_guest(x)) = old::kXmlLoaderTable;
    }
    old::xml_loader_place() = guest::to_guest(x);
    return x != nullptr;
}
void GameXmlLoader::end() {
    delete_object(old::xml_loader_place());
    old::xml_loader_place() = 0;
}
void GameXmlLoader::destruct(GameXmlLoader* x) {
    guest::ref<addr>(guest::to_guest(x)) = old::kXmlLoaderTable;
    x->loader[0] = old::kXmlLoaderInnerTable;
    Loader::destruct(reinterpret_cast<Loader*>(x->loader));
    guest::ref<addr>(guest::to_guest(x)) = old::kXmlScopesTable;
    while (x->scopes.next.get() != &x->scopes) zge::remove(reinterpret_cast<zge::XmlScope*>(reinterpret_cast<char*>(x->scopes.next.get()) - offsetof(zge::XmlScope, link)));
}
GameXmlLoader* GameXmlLoader::destroy(GameXmlLoader* x, uint32_t with_memory) {
    destruct(x);
    if (with_memory & 1) zge::operator_delete(x);
    return x;
}
uint8_t GameXmlLoader::load(GameXmlLoader* x, const char* path, void* target, uint32_t context) {
    Local<zge::XmlDocument> xml;
    xml->create();
    xml->load(path);
    while (xml->next(nullptr))
        if (!x->read(&*xml, const_cast<char*>(path), xml->hashed_name(), guest::to_guest(target), context & 0xff)) break;
    xml->destroy();
    return 1;
}
uint8_t GameXmlLoader::load_as_loader(addr inner, const char* path, void* target) {
    return port::virtual_call<uint8_t>(guest::ptr(inner - addr(offsetof(GameXmlLoader, loader))), 2, path, target, 1);
}

// ---- numbers of the tuning file
int32_t NumberTable::index_of(NumberTable* t, uint32_t value) {
    for (int32_t i = 0; i < int32_t(t->count); ++i)
        if (port::virtual_call<uint32_t>(t, 2, i) == value) return i;
    return -1;
}
void NumberTable::remove(NumberTable* t, uint32_t value) {
    int32_t i = port::virtual_call<int32_t>(t, 6, value);
    if (i == -1) return;
    for (++i; i < int32_t(t->count); ++i) t->values[i - 1] = t->values[i];
    --t->count;
}
NumberTable* NumberTable::construct(NumberTable* t) {
    t->table = old::kTuningTable;
    return t;
}
void NumberTable::destruct(NumberTable* t) { t->table = old::kEmptyTuningTable; }
uint32_t NumberTable::size(NumberTable* t) { return t->count; }
uint32_t NumberTable::get(NumberTable* t, uint32_t i) { return t->values[i]; }
void NumberTable::set(NumberTable* t, uint32_t i, uint32_t value) { t->values[i] = value; }
void NumberTable::add(NumberTable* t, uint32_t value) { port::virtual_call<void>(t, 3, t->count++, value); }

// ---- rewards
namespace {
struct SavedGame {
    uint8_t unknown_00[0x84];
    struct { uint8_t is_done, first, second, unknown_03[9]; } missions[kMissions]; // the numbers: how much was found there
    uint8_t unknown_1d4[0x1f8 - 0x1d4];
    uint8_t is_closed[9];                                  // rewards
    uint8_t firsts[3], seconds[3];                         // found by each hero
};
static_assert(offsetof(SavedGame, is_closed) == 0x1f8 && offsetof(SavedGame, seconds) == 0x204);
SavedGame& game() { return guest::ref<SavedGame>(old::saved_games()); }
void open(uint32_t reward) {
    if (!game().is_closed[reward]) return;
    game().is_closed[reward] = 0;
    old::collected()->is_new = 1;
}
}
void open_reward(uint32_t special, uint32_t reward) {
    constexpr uint8_t kNone = 0xff;
    const SavedGame& saved = game();
    const auto now = int8_t(mission_of_level(nullptr, old::level_kind()));
    const uint8_t last = special_mission(nullptr, special);
    if (last == kNone) return;
    for (uint32_t i = 0; i <= last; ++i) if (!saved.missions[i].is_done && int32_t(i) != now) return;
    open(reward);
}
void count_collected(uint8_t mission) {
    enum : uint32_t { Wolverine, Iceman, Nightcrawler };   // INFERENCE: the order
    struct Prize { uint8_t firsts, by_first, seconds, by_second; };
    static constexpr Prize kPrizes[] = {{0x37, 3, 0xb, 0}, {0x23, 4, 7, 1}, {0x23, 5, 7, 2}};
    SavedGame& saved = game();
    const old::Collected& found = *old::collected();
    const uint32_t hero = hero_of_mission(nullptr, mission);
    const auto& before = saved.missions[int8_t(mission)];
    if (found.first > before.first) saved.firsts[hero] += uint8_t(found.first - before.first);
    if (found.second > before.second) saved.seconds[hero] += uint8_t(found.second - before.second);
    if (hero >= std::size(kPrizes)) return;
    const Prize& p = kPrizes[hero];
    if (saved.firsts[hero] >= p.firsts) open(p.by_first);
    if (saved.seconds[hero] >= p.seconds) open(p.by_second);
}
void give_rewards() {
    const uint32_t level = old::level_kind();
    const uint8_t mission = mission_of_level(nullptr, level);
    if (mission == 0xff) return;
    switch (level) {
    case 3: case 7: open_reward(1, 7); break;
    case 21: open_reward(3, 8); break;
    case 29: open_reward(2, 6); break;
    }
    count_collected(mission);
}
} // namespace xmn::world
