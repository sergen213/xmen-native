#pragma once
// What the player has to do in a mission (xmenObjectiveManager): files under Assets list the objectives and what they are in each state of the mission.
#include "world/trigger.h"
#include "world/xml.h"

namespace xmn::world {
namespace objective {
enum Type : uint32_t { Mission = zge::name_hash(0, "MISSION"), Training = zge::name_hash(0, "training"), Hidden = zge::name_hash(0, "hidden"), Message = zge::name_hash(0, "Message") };
enum Status : uint32_t { Active = zge::name_hash(0, "ACTIVE"), Inactive = zge::name_hash(0, "Inactive"), Complete = zge::name_hash(0, "Complete"), Failed = zge::name_hash(0, "Failed"),
    NoChange = zge::name_hash(0, "nochange") };
constexpr uint32_t kRequired = zge::name_hash(0, "REQUIRED");
}
struct ObjectiveMark;
struct Objective {
    uint32_t name, type, relevance, status, first_status;
    uint32_t priority;                                     // in the menu: small ones come first
    uint32_t shows_start, shows_failure, shows_end, shows_count; // on the screen
    uint32_t stops_game;                                   // while its text is there
    uint32_t wanted, count;                                // how often something has to happen
    struct Text { uint32_t name, words; };
    Text start;                                            // 34
    uint32_t menu_start;
    Text end;                                              // 40
    uint32_t menu_end;
    Text progress;                                         // 4c
    uint32_t menu_progress;
    float reminder;                                        // seconds between two of them; 0: none
    float since;                                           // when a text of it was shown
    uint32_t has_changed, was_counted;
    uint32_t complete_effect, failure_effect, start_effect, count_effect, reminder_effect; // names
    char shown_in_menu[0x400];
    Trigger::Array<Ptr<ObjectiveMark>> marks;              // on the radar

    static Objective* construct(Objective*);
    static void destruct(Objective*);
    static void read(Objective*, zge::XmlDocument*);
    static const char* menu_text(Objective*);              // in the pause menu, kept in the objective
    static const char* fill_in(Objective*, const char* text); // $n: count, $N: wanted, $r: the rest; in static memory
};
static_assert(sizeof(Objective) == 0x488 && offsetof(Objective, start) == 0x34 && offsetof(Objective, reminder) == 0x58 && offsetof(Objective, complete_effect) == 0x68);
struct ObjectiveMark {                                     // xmenObjectiveScenePointRadarBlip
    addr table;
    uint8_t is_listed, unknown_05[3];
    Ptr<Objective> objective;
    uint32_t is_shown, place;                              // place: name of a point of the level
    static ObjectiveMark* construct(ObjectiveMark*, uint32_t place);
    static ObjectiveMark* destroy(ObjectiveMark*, uint32_t with_memory);
    static int is_on_radar(ObjectiveMark*);
    static void get_place(ObjectiveMark*, float* to);
};
struct ObjectiveChange {                                   // xmenObjectiveStateDatum
    addr table;
    uint32_t objective, status, count;
    static ObjectiveChange* destroy(ObjectiveChange*, uint32_t with_memory);
};
struct MissionState {                                      // xmenObjectiveState
    addr table;
    Trigger::Array<Ptr<ObjectiveChange>> changes;
    uint32_t name, number;
    static void read(MissionState*, zge::XmlDocument*);
    static void destruct(MissionState*);
    static MissionState* destroy(MissionState*, uint32_t with_memory);
};
struct ScreenText {                                        // xmenObjectiveUIData
    addr table;
    char text[0x400];
    uint32_t words;                                        // it stays longer the more there are
    uint32_t stops_game, status;
    addr done;                                             // void()
    Ptr<Objective> about;
    uint32_t is_replaced;                                  // by the next one about the same objective
    uint32_t kind;
    static ScreenText* construct(ScreenText*, const char* text, uint32_t words, uint32_t stops_game, uint32_t status, addr done, Objective* about, uint32_t is_replaced, uint32_t kind);
    static ScreenText* destroy(ScreenText*, uint32_t with_memory);
};
static_assert(sizeof(ScreenText) == 0x420);
struct ObjectiveManager {
    enum Fade : int32_t { OutAfterVictory, OutAfterDefeat, Out, In };
    addr table;
    uint8_t unknown_04[0x28 - 4];
    Trigger::Array<Ptr<Objective>> all, in_menu;           // 28
    Trigger::Array<Ptr<ScreenText>> texts;                 // 40
    Trigger::Array<Ptr<MissionState>> states;              // 4c
    float time;                                            // 58
    uint32_t status;                                       // of the mission
    addr fade_effect, after_fade;                          // after_fade: void(kind, 1)
    int32_t fade_kind;
    uint32_t leaves_play;                                  // 6c
    uint32_t has_next;                                     // while texts are shown the next state waits
    Ptr<MissionState> next;
    uint32_t won;                                          // 78
    float time_after_end;
    uint32_t is_dark, wanted_dark, dark_delay;             // 80: the screen
    uint32_t fade_is_over;

    static ObjectiveManager* construct(ObjectiveManager*);
    static void destruct(ObjectiveManager*);
    static ObjectiveManager* destroy(ObjectiveManager*, uint32_t with_memory);
    static void load(ObjectiveManager*, const char* path);
    static void reset(ObjectiveManager*);
    static Objective* find(ObjectiveManager*, uint32_t name);
    static void show_in_menu(ObjectiveManager*, Objective*);
    static void show_all(ObjectiveManager*);               // for developers
    static void restart(ObjectiveManager*);                // the mission, after the hero has died
    static void enter_state(ObjectiveManager*, MissionState*);
    static void enter_numbered_state(ObjectiveManager*, uint32_t number); // the last one that is not above it
    static void update(ObjectiveManager*, float dt);
    static int message(ObjectiveManager*, uint32_t name, void* data);
    static void add_text(ObjectiveManager*, ScreenText*);
    static void clear_texts(ObjectiveManager*);
    static void fail(ObjectiveManager*);                   // the mission is lost: says so, and the next state waits
    static void fail_at_once(ObjectiveManager*);           // and drops what is still on the screen
    static void show_text(ObjectiveManager*, const char* text, uint32_t stops_game, uint32_t kind);
    static void show_named_text(ObjectiveManager*, uint32_t name, uint32_t stops_game, uint32_t kind);
    static void play(ObjectiveManager*, uint32_t effect);
    static void fade(ObjectiveManager*, int32_t kind, addr done);
    static void darken(ObjectiveManager*, uint32_t on);
    static void restart_level(ObjectiveManager*);          // fades out, then starts the mission again
    static void restart_after_fade(int32_t kind, uint32_t faded); // the end of that fade
    static uint32_t status_of(ObjectiveManager*, uint32_t row); // of the objectives in the menu
    static const char* menu_text_of(ObjectiveManager*, uint32_t row);
};
static_assert(offsetof(ObjectiveManager, time) == 0x58 && offsetof(ObjectiveManager, won) == 0x78 && offsetof(ObjectiveManager, fade_is_over) == 0x8c);
uint32_t count_words(const char*);
void show_message(const char* text, uint32_t stops_game); // on the screen, as the objectives' texts
const char* name_of_control(const char* action);           // what the player set for it
const char* with_controls(const char* text);               // "#BTN{Jump}" becomes the name of the key; in static memory
void next_end_step();
void text_was_shown();
} // namespace xmn::world
