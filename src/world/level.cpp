#include "world/level.h"
#include "world/behavior_tree.h"
#include "world/objectives.h"
#include "zge/text.h"
#include <cstdio>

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
LevelNames* LevelNames::construct(LevelNames* n) {
    n->group_of = {};
    n->lines = {};
    n->next_text = 0;
    number_own(n);
    old::number_other_levels(n);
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
    auto* const memory = guest::ptr<ObjectiveManager>(old::allocate(0x90));
    ObjectiveManager* const m = memory ? ObjectiveManager::construct(memory) : nullptr;
    old::objective_manager_place() = guest::to_guest(m);
    m->time = 0;
    m->status = name_hash(0, "ACTIVE");
    m->fade_effect = 0;
    ObjectiveManager::reset(m);
    old::join_objects(old::named_objects(), m);
}
void create_proxy_listener() {
    const addr memory = old::allocate(0x120);
    old::proxy_listener() = memory ? old::construct_proxy_listener(memory) : 0;
    old::join_objects(old::named_objects(), guest::ptr(old::proxy_listener()));
    old::proxy_listener_used() = 0;
}
int found_death_plane(addr, void*) {
    old::has_death_plane() = 1;
    return 0;
}
uint32_t hero_of_spawn(uint32_t hero) {
    constexpr uint32_t kByLevel = 9;
    if (hero != kByLevel) return hero;
    const addr spawn = old::find_level_object(name_hash(0, "SPAWN"), 0x6da4725, 0);
    if (!spawn || !guest::ref<addr>(spawn + 0x38)) return hero;
    return old::byte_property(guest::ref<addr>(spawn + 0x38), 2, 0);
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
addr spawned_player() { return guest::ref<Level>(guest::ref<addr>(old::game_objects() + 0xc)).player; }
} // namespace xmn::world
