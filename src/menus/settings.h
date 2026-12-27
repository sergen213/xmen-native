#pragma once
// What the player chose: keys of the actions, size of the picture, speed of the mouse. It is kept in the registry, for every profile.
#include "menus/input.h"

namespace xmn::menus::input {
struct Registry {                                           // Software\COMPANY\GAME of the user, then of the machine
    char company[0x28], game[0x50];

    Registry* construct(const char* company_, const char* game_);
    bool store(const char* path, uint32_t kind, const void* data, uint32_t bytes);
    bool read(const char* path, uint32_t* kind, void* data, uint32_t* bytes);
    void store_number(const char* path, uint32_t);
    void store_flag(const char* path, bool);
    uint32_t number(const char* path, uint32_t otherwise);
    bool flag(const char* path, bool otherwise);
};
// False for a path that ends with a backslash, or if its last part has no room. Without a folder that one is empty.
bool split_path(const char* path, char* folder, uint32_t folder_room, char* name, uint32_t name_room);

struct TextFile {                                           // lines NAME=text; \n is a new line, \\ a backslash
    Ptr<char> text;
    Ptr<Ptr<char>> lines;
    int32_t bytes, count;

    TextFile* read(const char* path, const char* key);      // key: for a coded file, which ends in .dat
    const char* find(const char* name) const;               // null if it does not exist
};
void use_heap_of_c(uint32_t bytes);                         // as if there had been a copy of so many bytes
void set_extension(char* path, const char* extension);
TextFile* open_text_file(const char* path, const char* key); // null if there is nothing in it
void close_text_file(TextFile*);
const char* platform_text(const char* name);               // of the main program, in the language of the player

struct DisplayMode { uint32_t width, height, rate; int32_t format; };
int32_t compare(const DisplayMode*, const DisplayMode*);    // -1, 0 or 1
struct DisplayModes {                                       // of the graphics card
    uint8_t identifier[0x44c], capabilities[0x130];         // as Direct3D gives them; nothing here reads them
    Ptr<DisplayMode> all;                                   // each size once, sorted
    int32_t count;
    DisplayMode desktop;
    char name[40];                                          // of the size that was asked for last
    uint8_t works;                                          // the card can show 32 bits in full screen; nothing here reads it

    DisplayModes* construct();
    void destruct() const;
    bool has(uint32_t width, uint32_t height, uint32_t, uint32_t) const; // also true below 640x480
    bool is_offered(uint32_t number) const;                 // the original knows six sizes
    const char* name_of(uint32_t number);                   // WIDTHxHEIGHT
};
static_assert(offsetof(DisplayModes, all) == 0x57c && offsetof(DisplayModes, name) == 0x594 && offsetof(DisplayModes, works) == 0x5bc && sizeof(DisplayModes) == 0x5c0);

// ---- actions of the heroes -------------------------------------------------------------------------------------------------------------
enum class KeyPageOf : uint32_t { Shared = 0, Iceman = 1, Nightcrawler = 2, Wolverine = 3 };
struct Action {
    struct Key { int16_t code; uint16_t device; };          // stored as one number
    char name[0x28];
    int32_t row, needed_row, action;                        // rows on the page for keys
    Key keys[4][5];                                         // sets of keys, of each two places; only the first set is used
    uint8_t is_fixed[4][5];
};
static_assert(sizeof(Action) == 0x98 && offsetof(Action, keys) == 0x34 && offsetof(Action, is_fixed) == 0x84);
constexpr uint32_t kShared = 4, kNightcrawlers = 13, kWolverines = 12, kIcemans = 9;
struct DefaultActions { Action shared[kShared], nightcrawler[kNightcrawlers], wolverine[kWolverines], iceman[kIcemans]; }; // for one kind of pad

bool first_pad_is_xbox();                                   // of the 360
const Action* default_actions(uint32_t page);               // for the first pad that is connected
void copy_actions(Action* to, const Action* own, uint32_t count); // the shared ones in front
void reset_actions();
void use_actions();                                         // puts them into the controls
void use_controls_of_hero();
uint32_t key_page_of_hero();                                // 0: none
bool is_key_without_name(uint32_t key);

void store_actions(const char* profile, const char* hero, const Action*, int32_t count);
void read_actions(const char* profile, const char* hero, Action*, int32_t count);
void read_keys();
void read_settings();
void store_settings();
void set_mouse_speed();
void prepare_settings();                                    // lists the sizes of the picture and names mouse and pads
void end_settings();
} // namespace xmn::menus::input
