// What happens between a choice in the menu and the first step of a level, and behind its last one.
#include "zge/files.h"
#include "zge/renderer.h"
#include "zge/animation.h"
#include "world/program.h"
#include "zge/director.h"
#include "zge/physics_world.h"
#include "zge/fast_paths.h"
#include "zge/paths.h"
#include "zge/libraries.h"
#include "world/level_objects.h"
#include "world/functions.h"
#include "world/enemies.h"
#include "world/behavior_tree.h"
#include "world/cut_scene.h"
#include "world/definitions.h"
#include "world/game_state.h"
#include "world/level.h"
#include "world/loaders.h"
#include "world/loading_screen.h"
#include "world/mobile.h"
#include "world/pads.h"
#include "world/places.h"
#include "world/sights.h"
#include "world/teams.h"
#include "zge/runtime_types.h"

namespace xmn::world {
namespace {
namespace old = original;
constexpr float kPadStep = 0.0333000012f;
enum : uint32_t { Wolverine = 0, Nightcrawler = 2, Iceman = 7, HeroOfLevel = 9 };
constexpr uint32_t kGameKind = 0x1502;                     // of memory
void show_loading_step() { LoadingScreen::show(old::loading_screen(), 0, 0); }
void begin_loading(uint32_t has_hints) {
    LevelNames* const names = old::level_names();
    const uint32_t level = old::level_kind(), time = LevelNames::loading_time(names, level);
    LoadingScreen::begin(old::loading_screen(), text::kLoadingScreenFile, LevelNames::loading_picture(names, level, old::picture_of_loading()), time, has_hints, 0);
}
void open_page(old::GuiPage& page, const char* file) { page.gui = old::load_gui(old::screen(), page.root, old::gui_pack(), file); }
void close_page(old::GuiPage& page) {
    if (page.gui) port::virtual_call<void>(guest::ptr(page.gui), 0, 1);
    old::destruct_gui_root(page.root);
}
addr new_following_camera() {
    const addr camera = old::camera();
    switch (old::hero_kind()) {
    case Nightcrawler: {
        old::set_camera_kind(2);
        const addr memory = old::allocate(0x1e0);
        return memory ? old::construct_nightcrawler_camera(memory, camera, 0xc0) : 0;
    }
    case Iceman: {
        void* const hero = zge::dynamic_cast_to(old::player_character(0), old::kHeroType, old::kIcemanType);
        old::set_camera_kind(3);
        const addr memory = old::allocate(0x80);
        return memory ? old::construct_iceman_camera(memory, camera, hero) : 0;
    }
    default: {
        old::set_camera_kind(1);
        const addr memory = old::allocate(0xe0);
        return memory ? old::construct_wolverine_camera(memory, camera, old::player_character(0)) : 0;
    }
    }
}
}
int begin_level() {
    old::set_file_log(-1);
    if (!menu_pad()) set_menu_pad(old::input_of_pad(0));
    set_pad_input(0, menu_pad());
    old::controller_is_missing() = 0;
    // Left out: with an option on the command line the original wrote "tagfiles/<level>-tag" and "<level>usage.txt" for its developers.
    old::release_effects();
    old::create_common_table(old::effect_table(), 0x1e);
    old::shows_nothing_yet() = 1;
    zge::set_random_state(0xdeadbeef);
    zge::start_physics();
    start_level_objects();
    const addr camera = old::camera();
    old::asks_for_menu() = 0;
    old::next_level_mode() = 1;
    old::prepare_camera(camera, 0, 1);
    old::start_presentation();
    old::begin_gui_pictures();
    begin_loading(1);
    auto* game = guest::ptr<Game>(xmn::world::objects_of_mode());
    if (!game) {
        game = guest::ptr<Game>(old::allocate_named(sizeof(Game), kGameKind, text::kGameName));
        *game = {};
        xmn::world::set_objects_of_mode(guest::to_guest(game));
    }
    show_loading_step();
    auto* const memory = guest::ptr<Level>(old::allocate(sizeof(Level)));
    Level* const level = memory ? Level::construct(memory, old::level_kind()) : nullptr;
    game->level = guest::to_guest(level);
    Level::set_sectors(level);
    enum : uint32_t { Unknown1 = 1, Loads = 2 };           // of the game
    game->flags = (game->flags & ~Unknown1) | Loads;
    show_loading_step();
    show_loading_step();
    open_page(old::game_page(), text::kInGameFile);
    old::page_is_shown(old::game_page().gui) = 0;
    show_loading_step();
    show_loading_step();
    open_page(old::pause_page(), text::kPauseFile);
    show_loading_step();
    open_page(old::debug_page(), text::kDebugFile);
    show_loading_step();
    show_loading_step();
    open_page(old::pause_menu_page(), text::kPauseMenuFile);
    show_loading_step();
    old::find_pause_menu();
    old::start_score(old::score());
    show_loading_step();
    old::add_gui_command(old::screen(), text::kHideRadar, old::kHideRadar);
    old::add_gui_command(old::screen(), text::kShowRadar, old::kShowRadar);
    old::gui_event(old::screen_gui(), 0);
    old::end_gui_pictures();
    show_loading_step();
    old::find_game_page();
    show_loading_step();
    port::virtual_call<void>(old::radar_display(), 4, 0);
    show_loading_step();
    show_loading_step();
    show_loading_step();
    LoaderManager::load(old::loader_manager().get(), text::kCommonLoads, 0, 1);
    show_loading_step();
    xmn::zge::toggle_event_handler(0);
    xmn::zge::toggle_event_handler(old::kPassEventOn);
    old::add_load_hook(old::face_number_hook());
    show_loading_step();
    Level::open(level);
    show_loading_step();
    old::read_camera_of_level(camera);
    old::join_camera(camera);
    show_loading_step();
    old::finish_gui();
    old::following_camera() = new_following_camera();
    show_loading_step();
    old::use_camera(guest::ptr(camera), guest::ptr(old::following_camera()), 1);
    old::reset_camera(guest::ptr(camera));
    old::make_presentation();
    show_loading_step();
    show_loading_step();
    create_enemy_areas();
    show_loading_step();
    target_manager();
    ai_places();
    behavior_registry();
    behavior_library();
    shared_target_list();
    team_manager();
    create_definitions();
    show_loading_step();
    enter_state(uint32_t(State::Unknown0));
    show_loading_step();
    prepare_cut_scenes();
    show_loading_step();
    show_loading_step();
    guest::ref<Game>(xmn::world::objects_of_mode()).flags &= ~Loads;
    Globals::read();
    show_loading_step();
    show_loading_step();
    old::shows_nothing_yet() = 1;
    show_loading_step();
    show_loading_step();
    old::forget_gui_changes(old::screen());
    LoadingScreen::show(old::loading_screen(), 1, 0);
    game->skips_movies = 0;
    set_pad_input(0, menu_pad());
    old::controller_is_missing() = 0;
    uint32_t& pad_flags = old::pads()[0].flags;
    if (guest::ref<uint32_t>(old::game_settings() + 0x28)) pad_flags |= PadState::MayVibrate;
    else pad_flags &= ~PadState::MayVibrate;
    old::set_pad_of_gui(old::screen(), 0, menu_pad());
    for (uint32_t i = 1; i < 4; ++i) old::set_pad_of_gui(old::screen(), i, nullptr);
    for (uint32_t i = 0; i < 33; ++i) {                    // INFERENCE: so that nothing pressed in the menu counts
        update_pads(kPadStep);
        xmn::zge::release_all_thrown();
    }
    old::page_is_shown(old::game_page().gui) = 1;
    LoadingScreen::end(old::loading_screen());
    old::gui_event(old::screen_gui(), 1);
    old::set_mission_won(0);
    old::apply_picture_tuning();
    return 1;
}
void end_level() {
    old::release_effects();
    old::destroy_all_character_effects();
    const bool shows_bar = !second_text_of_level();
    const auto step = [shows_bar] { if (shows_bar) show_loading_step(); };
    if (shows_bar) begin_loading(0);
    if (old::picture_of_loading()) zge::close_input_record();
    auto* const game = guest::ptr<Game>(xmn::world::objects_of_mode());
    if (game->state) old::plain<void()>(game->state->end)(); // a loaded level has a game object; the original reads through address 0 below without one
    xmn::zge::toggle_event_handler(0);
    old::remove_load_hook(old::face_number_hook());
    end_level_objects();
    step();
    const addr camera = old::camera();
    old::part_camera(camera);
    const addr below = old::camera_below(camera, old::following_camera());
    while (old::camera_behavior(camera) != below) old::leave_camera(guest::ptr(camera));
    old::following_camera() = 0;
    old::end_camera_effects(camera);
    step();
    old::end_presentation();
    old::end_all_projectiles();
    old::destroy_projectile_pools();
    destroy_ai_places();
    shared_target_list();
    destroy_shared_targets();
    zge::forget_paths();
    zge::forget_fast_paths();
    step();
    if (Level* const level = guest::ptr<Level>(game->level)) {
        Level::close(level);
        zge::operator_delete(level);
    }
    game->level = 0;
    destroy_target_manager();
    delete_mobile_definitions();
    old::uncover_overlay(old::overlay());
    old::forget_game_page();
    step();
    old::forget_pause_menu();
    old::end_score(old::score());
    close_page(old::pause_menu_page());
    close_page(old::debug_page());
    close_page(old::pause_page());
    step();
    close_page(old::game_page());
    old::remove_gui_command(old::screen(), text::kHideRadar);
    old::remove_gui_command(old::screen(), text::kShowRadar);
    old::destroy_projectiles();
    if (shows_bar) LoadingScreen::show(old::loading_screen(), 1, 0);
    old::destroy_target_register();
    zge::end_physics();
    old::set_next_front_end(game->skips_movies ? 2 : 0x12);
    old::release_memory(game);
    xmn::world::set_objects_of_mode(0);
    old::hero_kind() = HeroOfLevel;
    destruct_registry();
    destroy_behavior_library();
    destroy_team_manager();
    if (shows_bar) LoadingScreen::end(old::loading_screen());
    update_pads(kPadStep);
    PadState& pad = old::pads()[0];
    if (pad.input->flags & 1) pad.flags |= PadState::IsThere;
    else pad.flags &= ~PadState::IsThere;
    old::go_to_front_end();
}
} // namespace xmn::world
