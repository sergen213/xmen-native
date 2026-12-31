#pragma once
// The program around the levels: what it makes when it starts, and its modes. A mode is asked for and begins with the next step.
#include "world/original.h"
#include "zge/xml_loader.h"

namespace xmn::world {
struct ProgramMode {
    enum : uint32_t { Level, Menu, CutScene, Movie = 4, FirstPicture = 6, None }; // INFERENCE: names
    addr begin, step, end;
    uint32_t next;                                         // None: goes on
    addr objects;                                          // what 0x4cde30 gives; in a level the Game
};
static_assert(sizeof(ProgramMode) == 0x14);
enum ProgramFlags : uint8_t { MeasuresTime = 2, StartsTimeLog = 4, Unknown8 = 8 };

void start_program(uint32_t count, addr words);            // of the command line
void end_program();
int step_program(float dt);
void change_mode(uint32_t to);                             // now
void ask_for_mode(uint32_t);
void ask_for_menu();
int step_first_picture(float dt);                          // three seconds
int begin_first_picture();
int begin_menu();
int step_menu(float dt);
void end_menu();
void open_wanted_menu();                                   // after a level; perhaps with a movie before it
int update_pictures_of_effects();
addr objects_of_mode();
void set_objects_of_mode(addr);
LevelNames* names_of_levels();
uint32_t movie_goes_on();
uint32_t wants_movie();
void switch_movies_off(uint8_t);
void switch_movies_off_by_option();
uint32_t state_of_front_end();
void begin_reading(uint32_t mode);
void end_reading(uint32_t mode);
void create_effect_loaders();
void delete_effect_loaders();
void* tuning_table();

struct GameXmlLoader : zge::XmlScopes {                    // "XMLLoader": also a Loader, for elements that name an XML file
    addr loader[5];

    static uint32_t create();                              // the only one
    static void end();
    static void destruct(GameXmlLoader*);
    static GameXmlLoader* destroy(GameXmlLoader*, uint32_t with_memory);
    static uint8_t load(GameXmlLoader*, const char* path, void* target, uint32_t context);
    static uint8_t load_as_loader(addr inner, const char* path, void* target);
};
static_assert(sizeof(GameXmlLoader) == 0x20);
zge::XmlScope* delete_scope(zge::XmlScope*, uint32_t with_memory);
void destruct_scope(zge::XmlScope*);

struct NumberTable {                                       // xmenTuningTable
    static constexpr uint32_t kRoom = 0xa00;
    addr table;
    uint32_t values[kRoom];
    uint32_t count;

    static NumberTable* construct(NumberTable*);
    static void destruct(NumberTable*);
    static uint32_t size(NumberTable*);
    static uint32_t get(NumberTable*, uint32_t);
    static void set(NumberTable*, uint32_t, uint32_t value);
    static int32_t index_of(NumberTable*, uint32_t value); // -1: not in it
    static void remove(NumberTable*, uint32_t value);      // the first one
    static void add(NumberTable*, uint32_t value);
};
static_assert(offsetof(NumberTable, count) == 0x2804);

// ---- what the player gets for his missions; all in the saved game
void open_reward(uint32_t special, uint32_t reward);       // once every mission up to a special one is done
void count_collected(uint8_t mission);
void give_rewards();
} // namespace xmn::world
