#pragma once
// Saved games: four profiles in one file. The front end shows them as named values, and reads the values back before it saves.
#include "menus/sidecar.h"
#include "zge/callback.h"
#include <cstddef>

namespace xmn::menus::sidecar {
struct FrontEnd;
enum HeroOfProfile : uint32_t { Wolverine, Iceman, Nightcrawler, kHeroes };
struct MissionResult {                                      // the best one
    uint8_t is_won, technology, dossiers, mutations, time, unknown_05[3];
    uint32_t pickups;                                       // a bit for each that is not there any more
};
struct Settings {
    int32_t music_volume, effects_volume, speech_volume, sound_mode, brightness; // volumes and brightness: 0 to 100
    int32_t film_subtitles, game_subtitles, wide_screen, default_difficulty, difficulty; // difficulty: 0 easy, 2 hard
    int32_t vibration, invert_x, invert_y, invert_pitch;
};
struct Profile {
    static constexpr uint32_t kMissions = 31, kUpgrades = 5, kCostumes = 3, kBonuses = 9;
    char name[32];
    uint8_t is_valid, mission, unknown_22[2];
    int32_t danger_room;
    uint8_t costumes[kHeroes], upgrades[kHeroes][kUpgrades], costume_is_locked[kHeroes][kCostumes], unknown_43;
    int32_t points;
    Settings settings;
    uint32_t unknown_80;
    MissionResult results[kMissions];
    uint8_t bonus_is_locked[kBonuses], spare[7];     // spare: cleared for a new one, all but the last

    void reset(uint32_t keeps_rest);                        // to the values of a new one; the settings of the pads change with it. Without keeps_rest also
                                                            // the name, the results and so on
};
static_assert(offsetof(Profile, points) == 0x44 && offsetof(Profile, settings) == 0x48 && offsetof(Profile, results) == 0x84 && sizeof(Profile) == 0x208);
struct SavedGames {                                         // the file
    static constexpr int32_t kProfiles = 4, kNone = -1;
    uint32_t kind;                                          // always the same number
    int32_t chosen;
    Profile profiles[kProfiles];

    bool is_sound() const;                                  // the original does not look: with a name that has no end it stops
};
static_assert(sizeof(SavedGames) == 0x828);

struct Progress {                                           // in the mission that runs
    uint32_t pickups;
    uint8_t technology, dossiers, mutations, mutations_at_start;
};
struct StartValues {                                        // what the front end finds when it starts again after a mission
    uint32_t pad_is_lost;
    uint8_t mission_is_won, unknown_05[3];
    uint32_t starts_fresh, only_cleared, debug_is_on, has_scenes; // nothing here reads the second
    int32_t first_screen;
};
static_assert(offsetof(StartValues, first_screen) == 0x18);

SavedGames* saved_games();
Profile* profile();                                         // the chosen one, or one that is not saved
Settings* settings();
uint8_t* profile_look();                                    // what the hero wears and has learned: costumes and upgrades
MissionResult* result_of_mission();
void end_mission(uint8_t is_won);
void set_checkpoint();
void clear_checkpoint();
void prepare_first_start();
uint32_t take_fresh_start();
void set_first_screen(int32_t);                             // -1: the usual one
void set_vibration(bool);

bool show(Listener*, SavedGames*, int32_t chosen);
void show_profile(Listener*, Profile*, int32_t chosen);
void show_missions(Listener*, int32_t* is_open, const MissionResult*);
void show_resolutions(Listener*);
void show_samplings(Listener*);
bool read_back(Listener*, SavedGames*, int32_t chosen);

struct ScreenMode { char name[32]; };                       // "640x480"
struct ScreenModes {
    int32_t room, count, step;                              // it grows by so many
    Ptr<ScreenMode> all;
    const ScreenMode* mode(int32_t) const;                  // an empty one if it does not exist
    int32_t push(const ScreenMode&);                        // its place; -1: there is no list
};

struct Saves : Listener {                                   // "CZgeSidecarLoadSave"
    uint32_t only_cleared[2];                               // nothing here reads them
    uint32_t shall_reset, shall_load;                       // with the next picture
    uint32_t card_is_in, watches_card;
    int32_t pictures_to_film;                               // the film at the start; -1: none
    Ptr<FrontEnd> front_end;

    bool attach(Tree*);
    void changed(const char* name, int32_t value);
    void update();
    void start_empty(uint8_t tells);
    void load();                                            // when the front end asks for it
    void find_profiles();
    void save();
    void delete_chosen();
    void replace_damaged();
    void tell_later(const char* name, int32_t value);       // and wait for the card again
};
static_assert(sizeof(Saves) == 0x28);
// Called by the card. result: 2 it worked, 9 the file is damaged
void saved(Saves*, int32_t result);
void found(Saves*, int32_t result);
void loaded(Saves*, int32_t result);
void deleted(Saves*, int32_t result);
void card_put_in(Saves*);
void card_taken_out(Saves*);

struct Card {
    enum State : int32_t { Idle, Saving, ShallSave, HasCancelled, ShallAskToCancel, ShallWrite, Loading, ShallLoad, HasRefused, ShallRead, Deleting, ShallDelete, HasKept, ShallErase, WasRemoved, Formatting,
        ShallFormat, Finding };
    enum Result : int32_t { Done = 2, Cancelled = 4, Removed = 8, Damaged = 9, Aborted = 0x15 };
    enum Choice : int32_t { Yes = 0, IsGone = -1, Abort = -2 };
    using Call = zge::Callback<void(Saves*, int32_t result)>;
    uint32_t only_cleared;                                  // nothing here reads it
    int32_t state;
    uint32_t id, icon_bytes;
    zge::AnyPtr icon;
    uint32_t asks_before_saving, asks_before_loading, asks_before_deleting;
    int32_t pictures_to_wait;                               // -1: nothing to do
    int32_t result;                                         // when the question is refused
    Call when_done;
    Ptr<Saves> user;
    zge::Callback<int()> hooks[3];                          // nothing here sets them; functions of the original call them
    char message[0x200];
    Ptr<SavedGames> memory;
    uint32_t is_last;
    zge::Callback<void(addr context, const char* message, const Ptr<char>* choices, uint32_t)> show;
    addr show_context;
    uint32_t unknown_24c;
    char game[0x100];

    void start();
    void stop();
    void begin(State, Call, Saves*);
    void find(Call, Saves*);
    void update();                                          // with every picture
    void finish(int32_t result);
    void library_is_done(int32_t result);
    void choose(int32_t);
    void say(const char*);
    void say_as_it_is(const char*);
    void ask(const char* choices, uint32_t);                // one in each line
    const char* name_of_game();
};
static_assert(offsetof(Card, message) == 0x3c && offsetof(Card, game) == 0x250);
int32_t split(Ptr<char>* to, int32_t room, char* text, const char* between); // writes 0 between the parts and returns their number

struct WindowState {                                        // of the main program
    uint8_t types_text, wheel_moves_choice, key_was_typed, has_popup, unknown_04, left_button, unknown_06[2];
    int32_t mouse_x, mouse_y, old_width, old_height, chosen_width, chosen_height;
    int32_t sampling;                                       // number in the list
    uint8_t sampling_is_new, shadows, size_is_new, accept_presses_fourth, unknown_28; // the fourth: a button of the pad
    uint8_t counts_as_over_choice;                          // the pointer, wherever it is
    uint8_t repeats_last_step;                              // what was pressed then counts once more
    uint8_t accept_presses_start;
};
static_assert(offsetof(WindowState, sampling) == 0x20 && offsetof(WindowState, repeats_last_step) == 0x2a);
struct Sampling { uint8_t works, unknown_01[11]; };
} // namespace xmn::menus::sidecar
