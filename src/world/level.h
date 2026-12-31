#pragma once
// A level while it runs: its files, its registry of things, and what is made and ended with it. Also the names of the levels.
#include "world/original.h"

namespace xmn::world {
constexpr int32_t kNoProgram = 0x95;
struct LevelNames {                                        // the only one lies behind 0x4cde50
    static constexpr uint32_t kOwn = 0x22;                 // levels of the program itself; others come from a list on the disc
    static constexpr uint32_t kTexts = 4, kNames = 0x2b;
    Ptr<uint8_t> group_of, name_of;                        // of the others
    Ptr<char> list;
    Ptr<Ptr<char>> lines;
    uint32_t other_count;
    int32_t list_bytes;
    uint8_t own_group[kOwn], own_name[kOwn];
    char texts[kTexts][0x40];                              // the last four answers
    uint32_t next_text;

    static LevelNames* construct(LevelNames*);
    static void destruct(LevelNames*);
    static void number_own(LevelNames*);
    static void number_others(LevelNames*);
    static const char* loading_picture(LevelNames*, uint32_t level, addr); // by the hero of the level, else any
    static const char* folder(LevelNames*, uint32_t level); // of the objectives
    static const char* directory(LevelNames*, uint32_t level);
    static const char* short_name(LevelNames*, uint32_t level);
    static int32_t number_of(LevelNames*, const char* mission, const char* stage); // -1: there is none
    static uint32_t loading_time(LevelNames*, uint32_t level); // milliseconds, about
    static int32_t program(LevelNames*, int32_t level);    // kNoProgram
};
static_assert(sizeof(LevelNames) == 0x160 && offsetof(LevelNames, texts) == 0x5c && offsetof(LevelNames, own_name) == 0x3a);
const char* const* all_level_names();
uint32_t level_name_count();
const char* no_level_name();
const char* short_name_of_level(uint32_t level);

struct LevelScripts {                                      // a file of directors
    char path[0x40];
    uint32_t name;
    addr director;                                         // that runs because the level was loaded
};
static_assert(sizeof(LevelScripts) == 0x48);
struct Level {
    static constexpr uint32_t kScripts = 20;
    uint32_t number;
    uint8_t registry[0x34];                                // zge::ComponentRegistry, its hub behind it
    uint8_t hub[0x40];
    uint32_t unknown_78[9];
    uint8_t tasks[0x10];                                   // zge::TaskList
    addr player;                                           // ac
    float death_height;
    uint32_t has_death_height;
    uint8_t is_loaded, unknown_b9[3];
    addr textures[4];                                      // INFERENCE: library, Common, of the level, of its effects
    uint32_t loads_textures;
    LevelScripts scripts[kScripts];
    uint32_t script_count;

    static Level* construct(Level*, uint32_t number);
    static void set_sectors(Level*);
    static void add_scripts(Level*, uint32_t name, const char* path);
    static void load_scripts(Level*);
    static void forget_scripts(Level*);
    static void delete_directors(Level*);
    static void read_tuning(Level*, const char* path);
    static void open(Level*);
    static void close(Level*);
};
static_assert(sizeof(Level) == 0x674 && offsetof(Level, player) == 0xac && offsetof(Level, textures) == 0xbc && offsetof(Level, scripts) == 0xd0);
void register_classes(addr registry, addr tasks);
void forget_classes(addr registry, addr tasks);
void create_objective_manager();
void create_proxy_listener();
int found_death_plane(addr, void*);                        // visitor
uint32_t hero_of_spawn(uint32_t hero);                     // 9: what the level says
void choose_collisions(addr group_filter);                 // which layers of bodies touch
void pass_event_on(addr object, uint32_t, uint32_t context, uint32_t event); // an event of an animation, to the thing that owns the figure
addr spawned_player();
int begin_level();                                         // everything between a choice in the menu and the first step
void end_level();
} // namespace xmn::world
