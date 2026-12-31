#include "zge/animation_script.h"
#include "zge/draw_list.h"
#include "zge/animation_player.h"
#include "world/program.h"
#include "zge/cloth.h"
#include "zge/physics_world.h"
#include "zge/director.h"
#include "zge/libraries.h"
#include "world/enemies.h"
#include "world/animation_names.h"
#include "world/character_proxy.h"
#include "world/level.h"
#include "world/behavior_tree.h"
#include "world/definitions.h"
#include "world/game_state.h"
#include "world/level_things.h"
#include "world/loaders.h"
#include "world/loading_screen.h"
#include "world/mission.h"
#include "world/objectives.h"
#include "world/pads.h"
#include "world/player.h"
#include "zge/components.h"
#include "zge/renderer.h"
#include "zge/string.h"
#include "zge/xml.h"
#include "zge/text.h"
#include "core/c_library.h"
#include <cstdio>
#include <strings.h>

namespace xmn::world {
using zge::name_hash;
namespace { namespace old = original; }

// ---- names. The table of the program holds groups and, with a point in front, the names of their levels; so does the list on the disc.
namespace {
char* fresh_text(LevelNames* n) {
    char* const text = n->texts[n->next_text];
    if (++n->next_text >= LevelNames::kTexts) n->next_text = 0;
    return text;
}
const char* own_text(uint32_t i) { return guest::ptr<const char>(old::level_name_table()[i]); }
const char* put(char* to, const char* format, auto... parts) {
    char text[0x100];
    const int length = std::snprintf(text, sizeof text, format, parts...);
    std::memcpy(to, text, uint32_t(length) + 1);
    return to;
}
struct Name { const char *group, *level; };
Name name_of_own(const LevelNames* n, uint32_t level) { return {own_text(n->own_group[level]), own_text(n->own_name[level]) + 1}; }
Name name_of_other(const LevelNames* n, uint32_t level) {
    const Ptr<char>* const lines = n->lines.get();
    level -= LevelNames::kOwn;
    return {lines[n->group_of.get()[level]].get(), lines[n->name_of.get()[level]].get() + 1};
}
bool is_own(uint32_t level) { return int32_t(level) < int32_t(LevelNames::kOwn); }
const char* base() { return guest::ptr<const char>(old::level_directory()); }
}
const char* const* all_level_names() { return guest::ptr<const char* const>(guest::to_guest(old::level_name_table())); }
uint32_t level_name_count() { return LevelNames::kNames; }
const char* no_level_name() { return text::kNoLevelName; }
int32_t LevelNames::program(LevelNames*, int32_t level) { return level < int32_t(kOwn) ? old::programs_of_levels()[level] : 0x95; }
uint32_t LevelNames::loading_time(LevelNames*, uint32_t level) {
    constexpr uint32_t kFirst = 6, kCount = 0x13;
    static constexpr uint32_t kTimes[] = {13000, 80000, 10000, 10000};
    return level - kFirst < kCount ? kTimes[old::loading_time_kinds()[level - kFirst]] : 10000;
}
void LevelNames::number_own(LevelNames* n) {
    uint32_t group = 0, count = 0;
    for (uint32_t i = 0; i < kNames; ++i) {
        if (*own_text(i) != '.') {
            group = i;
            continue;
        }
        n->own_group[count] = uint8_t(group);
        n->own_name[count++] = uint8_t(i);
    }
}
void LevelNames::number_others(LevelNames* n) {            // the list on the disc: this version has none, the original would write its lines nowhere
    n->group_of = n->name_of = {};
    n->lines = {};
    n->other_count = 0;
}
const char* LevelNames::loading_picture(LevelNames* n, uint32_t level, addr) {
    static constexpr const char* kPictures[] = {"LoadingBobby%s.bmp", "LoadingKurt%s.bmp", "LoadingLogan%s.bmp"};
    enum : uint8_t { B, K, L, Any };
    static constexpr uint8_t kPictureOf[] = {K, K, K, K, L, L, L, Any, K, K, B, B, B, Any, Any, Any, Any, Any, Any, Any, Any, B, B, B, L, L, L, L, L};
    char* const to = fresh_text(n);
    uint32_t picture = level - 1 < std::size(kPictureOf) ? kPictureOf[level - 1] : uint32_t(Any);
    if (picture == Any) {
        const uint32_t before = zge::random_state();
        zge::set_random_state(zge::clock_time());
        picture = next_random() % 3;
        zge::set_random_state(before);
    }
    return put(to, kPictures[picture], "-XBox");
}
LevelNames* LevelNames::construct(LevelNames* n) {
    n->group_of = {};
    n->lines = {};
    n->next_text = 0;
    number_own(n);
    number_others(n);
    return n;
}
void LevelNames::destruct(LevelNames* n) {
    if (n->group_of) old::release_text(reinterpret_cast<const char*>(n->group_of.get()));
    if (n->lines) old::release_text(reinterpret_cast<const char*>(n->lines.get()));
}
const char* LevelNames::folder(LevelNames* n, uint32_t level) {
    char* const to = fresh_text(n);
    if (is_own(level)) {
        const Name name = name_of_own(n, level);
        return put(to, "%s%s\\%s", base(), name.group, name.level);
    }
    const uint32_t length = uint32_t(std::strlen(put(to, "%s", base())));
    to[length - 1] = 0;                                    // without the last stroke
    return to;
}
const char* LevelNames::directory(LevelNames* n, uint32_t level) {
    char* const to = fresh_text(n);
    const Name name = is_own(level) ? name_of_own(n, level) : name_of_other(n, level);
    return put(to, "%s%s\\%s", base(), name.group, name.level);
}
namespace {
// The number of a stage in a list of names, where behind the name of a mission come those of its stages, each with a dot in front.
int32_t stage_in(const Ptr<char>* names, uint32_t count, const char* mission, const char* stage) {
    int32_t number = 0;
    for (uint32_t i = 0; i < count; ++i) {
        if (*names[i].get() == '.') {
            ++number;
            continue;
        }
        if (strcasecmp(names[i].get(), mission) != 0) continue;
        for (uint32_t k = i + 1; k < count; ++k, ++number)
            if (strcasecmp(names[k].get() + 1, stage) == 0) return number;
    }
    return -1;
}
} // namespace
int32_t LevelNames::number_of(LevelNames* l, const char* mission, const char* stage) {
    const int32_t own = stage_in(guest::ptr<Ptr<char>>(original::kOwnLevelNames), kNames, mission, stage);
    if (own >= 0) return own;
    const int32_t other = stage_in(l->lines.get(), l->other_count, mission, stage);
    return other >= 0 ? other + int32_t(kOwn) : -1;
}
const char* LevelNames::short_name(LevelNames* n, uint32_t level) {
    char* const to = fresh_text(n);
    if (is_own(level)) return put(to, "%s", name_of_own(n, level).level);
    const Name name = name_of_other(n, level);
    return put(to, "%s.%s", name.group, name.level);
}
const char* short_name_of_level(uint32_t level) { return LevelNames::short_name(old::level_names(), level); }

// ---- a level
Level* Level::construct(Level* l, uint32_t number) {
    l->number = number;
    old::construct_registry_of_level(l->registry, 1);
    old::construct_task_list(l->tasks);
    l->player = 0;
    l->is_loaded = 0;
    l->textures[0] = 0;
    l->loads_textures = 0;
    l->death_height = 100;
    return l;
}
void Level::set_sectors(Level*) {
    enum : uint32_t { Alkali = 6, SamuraiFirst = 0xb, SamuraiLast = 0xd, Bridge = 0x11, NuclearFirst = 0x16, NuclearLast = 0x18, Statue = 0x1d }; // INFERENCE: names
    old::set_draw_distance(10000);
    const uint32_t number = old::level_kind();
    float side = 50;
    if (number == Alkali) {
        side = 25;
        old::set_draw_distance(80);
    } else if ((number >= SamuraiFirst && number <= SamuraiLast) || number == Bridge) side = 80;
    else if (number == Statue) side = 12;
    else if (number >= NuclearFirst && number <= NuclearLast) side = 75;
    Local<Vec> size;
    size->x = size->z = side;
    size->y = 4000;
    old::set_sector_size(&*size);
}
void Level::add_scripts(Level* l, uint32_t name, const char* path) {
    LevelScripts& s = l->scripts[l->script_count];
    s.name = name;
    s.director = 0;
    old::copy_some_text(s.path, path, sizeof s.path);
    ++l->script_count;
}
void Level::load_scripts(Level* l) {
    std::memset(l->scripts, 0, sizeof l->scripts);
    l->script_count = 0;
    std::snprintf(l->scripts[0].path, sizeof l->scripts[0].path, "%8s\\director.xml", LevelNames::directory(old::level_names(), l->number));
    l->scripts[0].name = name_hash(0, "LEVEL");
    static constexpr char kCommon[] = "assets/levels/Common/Common/director.xml";
    std::memcpy(l->scripts[1].path, kCommon, sizeof kCommon);
    l->scripts[1].name = name_hash(0, "Common");
    l->script_count = 2;
    for (uint32_t i = 0; i < 2; ++i) {
        port::Temporary<uint32_t> bytes;
        *bytes = 0;
        old::file_exists(l->scripts[i].path, &*bytes, 0);
        if (*bytes) old::load_script_file(l->scripts[i].path, l->scripts[i].name, 0, 0);
    }
}
void Level::forget_scripts(Level* l) {
    for (uint32_t i = 0; i < l->script_count; ++i) if (l->scripts[i].name) old::forget_script_file(l->scripts[i].name);
    std::memset(l->scripts, 0, sizeof l->scripts);
    l->script_count = 0;
}
void Level::delete_directors(Level* l) {
    for (uint32_t i = 0; i < l->script_count; ++i) {
        if (!l->scripts[i].director) continue;
        old::delete_effect(l->scripts[i].director);
        l->scripts[i].director = 0;
    }
}

// ---- what every level knows: classes of things, actions and behaviours
void register_classes(addr registry, addr tasks) {
    for (const old::ClassOfThings& c : old::classes_of_things()) {
        old::add_class(registry, c.name, c.create, c.unknown_08);
        if (c.begin) old::plain<void()>(c.begin)();
    }
    for (uint32_t i = 0; i < old::task_class_count(); ++i) old::add_task_class(tasks, old::task_classes()[i].name, old::task_classes()[i].create);
    for (const old::ClassOfBehaviors& b : old::classes_of_behaviors()) register_behavior(behavior_registry(), guest::ptr<const char>(b.name), b.create, b.condition, b.create_record);
}
void forget_classes(addr registry, addr tasks) {
    for (uint32_t i = 0; i < old::task_class_count(); ++i) old::remove_task_class(tasks, old::task_classes()[i].name);
    for (const old::ClassOfBehaviors& b : old::classes_of_behaviors()) unregister_behavior(behavior_registry(), guest::ptr<const char>(b.name));
    for (const old::ClassOfThings& c : old::classes_of_things()) {
        if (c.end) old::plain<void()>(c.end)();
        old::remove_class(registry, c.name);
    }
}
void create_objective_manager() {
    ObjectiveManager* const m = ObjectiveManager::construct(guest::ptr<ObjectiveManager>(old::allocate(0x90)));
    old::objective_manager_place() = guest::to_guest(m);
    m->time = 0;
    m->status = name_hash(0, "ACTIVE");
    m->fade_effect = 0;
    ObjectiveManager::reset(m);
    old::join_objects(old::named_objects(), m);
}
void create_proxy_listener() {
    const addr memory = old::allocate(0x120);
    old::proxy_listener() = memory ? guest::to_guest(ProxyListener::construct(guest::ptr<ProxyListener>(memory))) : 0;
    old::join_objects(old::named_objects(), guest::ptr(old::proxy_listener()));
    old::clock_of_proxies() = 0;
}
int found_death_plane(addr, void*) {
    old::has_death_plane() = 1;
    return 0;
}
uint32_t hero_of_spawn(uint32_t hero) {
    constexpr uint32_t kByLevel = 9;
    if (hero != kByLevel) return hero;
    const zge::ScenePoint* const spawn = zge::find_place(name_hash(0, "SPAWN"), 0x6da4725, 0);
    if (!spawn || !spawn->values) return hero;
    return zge::flag_property(spawn->values, 2, 0);
}
void choose_collisions(addr filter) {
    struct Pair { uint32_t layers, with; };
    old::refuse_collisions(filter, 0xfffffffe, 0xfffffffe);
    static constexpr Pair kTouch[] = {{1, 0xffffffff}, {4, 0x1076}, {8, 0x1002}, {0x10, 0x14f6}, {0x20, 0x576}, {0x40, 0x1236}, {0x20000, 0x1006}, {0x40000, 0x500}, {0x80000, 0x556},
        {0x4000, 0x81836}, {0x100000, 0x1816}, {0x8000, 0x814a6}, {0x10000, 0x1482}};
    for (const Pair& p : kTouch) old::allow_collisions(filter, p.layers, p.with);
}
void pass_event_on(addr object, uint32_t, uint32_t context, uint32_t event) {
    void* const entity = guest::ptr(old::entity_of_object(object));
    if (!entity) return;
    struct Words { uint32_t context, event; };
    port::Temporary<Words> w;
    *w = {context, event};
    port::virtual_call<int>(entity, 8, old::name_of_event(event), &*w);
}
addr spawned_player() { return guest::ref<Level>(guest::ref<addr>(xmn::world::objects_of_mode() + 0xc)).player; }

// ---- it opens and closes
namespace {
struct Path { char text[0x100]; };
zge::ComponentRegistry* registry_of(Level* l) { return reinterpret_cast<zge::ComponentRegistry*>(l->registry); }
void show_loading_step() { LoadingScreen::show(old::loading_screen(), 0, 0); }
// A script of a level that is there under a fixed name.
addr play_script(uint32_t library, uint32_t name, uint32_t value_3c) {
    constexpr uint32_t kBytes = 0xb0;
    const addr script = guest::to_guest(zge::find_library_script(library, name));
    if (!script) return 0;
    const addr memory = old::effect_memory(kBytes);
    if (!memory) return 0;                                 // the original writes to address 0x3c then
    const addr director = old::construct_effect(memory, script, 1);
    guest::ref<uint32_t>(director + 0x3c) = value_3c;
    return director;
}
void begin_script(addr director, uint32_t argument) { port::virtual_call<void>(guest::ptr(director), 3, argument); }
bool file_is_there(const char* format, const char* folder, Path* to) {
    std::snprintf(to->text, sizeof to->text, format, folder);
    port::Temporary<uint32_t> bytes;
    *bytes = 0;
    old::file_exists(to->text, &*bytes, 0);
    return *bytes != 0;
}
void open_pictures(Level* l) {
    LevelNames* const names = old::level_names();
    const addr set = l->textures[0];
    l->textures[1] = guest::to_guest(zge::add_picture_file(guest::ptr<zge::PictureSet>(set), text::kCommon));
    l->textures[2] = guest::to_guest(zge::add_picture_file(guest::ptr<zge::PictureSet>(set), LevelNames::short_name(names, l->number)));
    const char* const folder = LevelNames::folder(names, l->number);
    Local<Path> path;
    const auto add_if_there = [&](const char* file, const char* kind) {
        if (!file_is_there(file, folder, &*path)) return;
        std::snprintf(path->text, sizeof path->text, "%s.%s", kind, LevelNames::short_name(names, l->number));
        l->textures[3] = guest::to_guest(zge::add_picture_file(guest::ptr<zge::PictureSet>(set), path->text));
    };
    add_if_there("%s\\Design.ZIT", "Design");
    add_if_there("%s\\VFX.ZIT", "VFX");
}
void end_member(addr& component) {                         // a component that the level made itself
    guest::ptr<zge::ComponentHub>(old::named_objects())->remove(guest::ptr<zge::Component>(component));
    if (component) port::virtual_call<void>(guest::ptr(component), 7, 1);
    component = 0;
}
}
void Level::read_tuning(Level*, const char* path) {
    enum : uint32_t { Wolverine = 0, Nightcrawler = 2, Iceman = 7 };
    struct Costs { int32_t points[3]; };
    struct Radii { float first, second; };
    Local<Costs> costs;
    *costs = {{25000, 40000, 50000}};
    old::set_upgrade_costs(old::score(), costs->points);
    if (old::hero_kind() == Iceman) old::set_radar_radius(150, 150);
    else if (old::hero_kind() == Wolverine || old::hero_kind() == Nightcrawler) old::set_radar_radius(18, 18);
    port::Temporary<uint32_t> bytes;
    *bytes = 0;
    old::file_exists(path, &*bytes, 0);
    if (!*bytes) return;
    Local<zge::XmlDocument> xml;
    xml->create();
    xml->load(path);
    xml->next("LevelData");
    const auto read = [&xml](const char* name, const char* format, void* to) {
        Local<zge::String> value;
        xml->attribute(&*value, name);
        const bool is_there = value->length >= 1;
        if (is_there) c_library::scan(value->text.get(), format, to);
        value->destroy();
        return is_there;
    };
    if (xml->into()) do {
        const uint32_t name = xml->hashed_name();
        if (name == name_hash(0, "PointsToMutantUpgrade")) {
            read("one", text::kWholeNumber, &costs->points[0]);
            read("two", text::kWholeNumber, &costs->points[1]);
            read("three", text::kWholeNumber, &costs->points[2]);
            old::set_upgrade_costs(old::score(), costs->points);
        } else if (name == name_hash(0, "RadarWorldRadiusSetting")) {
            Local<Radii> radii;
            read("radius", text::kNumber, &radii->first);
            if (!read("secondaryRadius", text::kNumber, &radii->second)) radii->second = radii->first;
            old::set_radar_radius(radii->first, radii->second);
        }
    } while (xml->next(nullptr));
    xml->destroy();
}
void Level::open(Level* l) {
    LevelNames* const names = old::level_names();
    zge::ComponentRegistry* const registry = registry_of(l);
    zge::ComponentHub* const hub = &registry->hub;
    old::hold_new_effects();
    hub->for_listeners = 0;
    LoaderManager::load(old::loader_manager().get(), old::formatted(text::kLoadsOfLevel, LevelNames::short_name(names, l->number)), 0, 1);
    show_loading_step();
    if (!l->textures[0]) {
        l->textures[0] = guest::to_guest(zge::create_picture_set());
        l->loads_textures = 1;
    }
    show_loading_step();
    if (l->loads_textures == 1) {
        open_pictures(l);
        show_loading_step();
        old::hero_kind() = hero_of_spawn(old::hero_kind());
    }
    show_loading_step();
    read_tuning(l, old::formatted(text::kTuningOfLevel, LevelNames::directory(names, l->number)));
    show_loading_step();
    old::give_geometries();
    create_proxy_listener();
    zge::create_physics_world(old::kChooseCollisions);
    show_loading_step();
    {
        Local<Path> path;
        old::level_animations() = file_is_there("%s\\lvlanim.zal", LevelNames::directory(names, l->number), &*path) ? xmn::zge::open_library(path->text) : 0;
    }
    show_loading_step();
    load_scripts(l);
    show_loading_step();
    xmn::zge::start_draw_heap();
    old::make_definition_vertices();
    start_enemy_updates();
    register_classes(guest::to_guest(registry), guest::to_guest(l->tasks));
    show_loading_step();
    auto* const player = guest::ptr<Player>(old::allocate(sizeof(Player)));
    l->player = guest::to_guest(player ? Player::construct(player, old::hero_kind(), 0, old::camera()) : nullptr);
    show_loading_step();
    prepare_walls();
    show_loading_step();
    const int32_t program = LevelNames::program(names, int32_t(l->number));
    if (program != kNoProgram) open_program(uint32_t(program));
    show_loading_step();
    registry->make_for_level();
    old::create_projectiles();
    show_loading_step();
    old::make_projectile_pools();
    show_loading_step();
    zge::finish_picture_set(guest::ptr<zge::PictureSet>(l->textures[0]));
    if (const addr globals = guest::to_guest(old::level_globals())) {
        l->death_height = float(-x87(zge::number_property(globals, 5, 0x60)));
        l->has_death_height = 1;
    }
    old::has_death_plane() = 0;
    hub->visit(name_hash(0, "TriggerDeathPlane"), old::kFoundDeathPlane, nullptr);
    if (old::has_death_plane()) l->has_death_height = 0;
    l->is_loaded = 1;
    enum : uint32_t { Starts = 1, LevelIsLoaded = 0x49bd240 }; // messages
    hub->send(LevelIsLoaded, nullptr);
    show_loading_step();
    old::link_animation_scripts(old::kTellComponentOfLevel, guest::to_guest(registry));
    show_loading_step();
    create_objective_manager();
    ObjectiveManager::load(guest::ptr<ObjectiveManager>(old::objective_manager_place()), old::formatted(text::kObjectivesOfLevel, LevelNames::folder(names, l->number)));
    hub->send(Starts, nullptr);
    show_loading_step();
    if (program != kNoProgram) start_program(uint32_t(program));
    else provide_level_functions();
    show_loading_step();
    xmn::zge::run_start_scripts();
    for (LevelScripts& s : l->scripts)
        if (const addr director = play_script(s.name, name_hash(0, "OnLevelLoaded"), 1)) {
            s.director = director;
            begin_script(director, 0);
        }
    show_loading_step();
    forget_numbered_animations();
    show_loading_step();
    old::prepare_score_display();
    old::set_registry_of_gui(guest::to_guest(registry), guest::to_guest(hub));
    old::start_new_effects_at_once();
}
void Level::close(Level* l) {
    constexpr uint32_t kNightcrawler = 2, kEnds = 2;       // a hero; a message
    LevelNames* const names = old::level_names();
    zge::ComponentRegistry* const registry = registry_of(l);
    xmn::zge::end_draw_heap();
    stop_vibrating();
    if (const addr director = play_script(l->scripts[0].name, name_hash(0, "OnLevelShutdown"), 0)) begin_script(director, 1);
    end_member(old::proxy_listener());
    end_member(old::objective_manager_place());
    xmn::zge::remove_all_animations();
    registry->hub.send(kEnds, nullptr);
    forget_numbered_animations();
    delete_directors(l);
    const int32_t program = LevelNames::program(names, int32_t(l->number));
    if (program != kNoProgram) end_program(uint32_t(program));
    else withdraw_level_functions();
    delete_clocks();
    registry->end_made();
    if (l->player) port::virtual_call<void>(guest::ptr(l->player), 0, 1);
    l->player = 0;
    forget_scripts(l);
    if (old::level_animations()) {
        xmn::zge::close_library(old::level_animations());
        old::level_animations() = 0;
    }
    old::delete_effect_directors();
    registry->end_all();
    end_enemy_updates();
    forget_classes(guest::to_guest(registry), guest::to_guest(l->tasks));
    if (program != kNoProgram) close_program(uint32_t(program));
    xmn::zge::delete_animation_scripts();
    zge::close_picture_set(guest::ptr<zge::PictureSet>(l->textures[0]));
    for (addr& t : l->textures) t = 0;
    zge::forget_cloth_descriptions();
    zge::destroy_physics_world();
    destroy_definitions();
    if (old::hero_kind() == kNightcrawler) old::end_grab_targets();
    xmn::zge::close_libraries();
    old::end_score_display();
    xmn::zge::reset_directors();
    old::destroy_task_list(l->tasks);
    registry->destroy();
}
} // namespace xmn::world
