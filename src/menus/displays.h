#pragma once
// The displays during play ("HUD"): each belongs to a part of the menu script InGame, whose slots it sets in every step.
#include "menus/options.h"

namespace xmn::menus {
struct Display {                                            // "HUDElement"
    enum SlotOfTable : uint32_t { Destroy, Restart, Show, IsShown, Enable, IsEnabled, Closed, Update };
    enum class Fade : uint32_t { In, Out, None };
    addr table;
    float time_left, fade_time;
    uint8_t alpha, unknown_0d[3];
    Ptr<Slot> visible;
    uint8_t shown, enabled, unknown_16[2];                  // both are needed to see it
    Fade fade;

    static Display* construct(Display*);
    static Display* destroy(Display*, uint32_t with_memory);
    void restart(uint32_t enabled);
    void show(uint8_t on);
    void enable(uint8_t on);
    uint8_t is_shown() { return shown; }
    uint8_t is_enabled() { return enabled; }
    void update();                                          // the fade
    void fade_in(float seconds);                            // if it is shown at all
    void fade_out(float seconds);

    // Through its table: other displays have versions of their own.
    void call_restart(uint32_t on) { port::virtual_call<void>(this, Restart, on); }
    void call_show(uint32_t on) { port::virtual_call<void>(this, Show, on); }
    void call_enable(uint32_t on) { port::virtual_call<void>(this, Enable, on); }
    bool asks_shown() { return port::virtual_call<bool>(this, IsShown); }
    bool asks_enabled() { return port::virtual_call<bool>(this, IsEnabled); }
    void call_closed() { port::virtual_call<void>(this, Closed); }
    void call_update() { port::virtual_call<void>(this, Update); }

    void fade_corners_of(Slot*);                            // give a part the alpha of the fade: pictures have a colour for each corner,
    void fade_colour_of(Slot*);                             // texts one
    static void set_alpha_of_corners(Slot*, uint32_t alpha);
    static void set_alpha_of_colour(Slot*, uint32_t alpha);
    static void mix_corners(Slot*, const Colour* from, const Colour* to, float part);
protected:
    bool step_fade(void (*at_end)());                       // true when it has just gone out; at_end runs before the part disappears
};
static_assert(sizeof(Display) == 0x1c);

struct Pulse {                                              // a number that swings between 0 and 1
    uint8_t on, rising, was_rising, turns;
    float value, step;
    void start(float by) { on = 1, value = 0, step = by, rising = 1; }
    void stop() { on = 0, value = 0; }
    void advance();
    bool blinks_on();                                       // advances; after two turns it is off
};
static_assert(sizeof(Pulse) == 12);
void advance_pulse(float* value, float step, uint8_t* rising);

struct HeroDisplay : Display {                              // "PlayerHUD"
    Ptr<Slot> health_scale, potential_scale, power_time, state_material; // potential: up to there health comes back by itself
    Ptr<Slot> background, health, potential, power_preview, power, state, power_pulse, health_middle, health_end;
    float shown_health, shown_potential, shown_power;
    Colour power_colour, pulse_colour, health_colour, potential_colour;
    uint8_t has_power_picture, unknown_6d[3];
    float middle_width, end_place, potential_width, health_width; // as the script gives them, for the usual health
    Pulse low, healing, hurt;
    uint32_t teleport_ready;
    Pulse ready, fury, shadow;

    static HeroDisplay* construct(HeroDisplay*);
    static HeroDisplay* destroy(HeroDisplay*, uint32_t with_memory);
    void update();
    void choose_power_picture();
    void show_state(uint32_t state);
    void set_length_of_health(float factor);                // of the bar; at least 1
    void set_health(float health, float potential);         // 0 to 1
    void set_power(float);
    void start_low();
    void stop_low();
    void start_healing();
    void stop_healing();
    void stop_fury();
    void start_shadow();
    void stop_shadow();
    void show_teleport_ready(uint32_t ready);
private:
    void mix_health(Colour, float part);
};
static_assert(sizeof(HeroDisplay) == 0xcc && offsetof(HeroDisplay, health_middle) == 0x48 && offsetof(HeroDisplay, middle_width) == 0x70 && offsetof(HeroDisplay, low) == 0x80 &&
              offsetof(HeroDisplay, teleport_ready) == 0xa4 && offsetof(HeroDisplay, shadow) == 0xc0);

struct BossDisplay : Display {                              // "BossHUD"
    Ptr<Slot> health_scale, potential_scale, power_time, background, health, potential, power, picture;
    static BossDisplay* construct(BossDisplay*);
    static BossDisplay* destroy(BossDisplay*, uint32_t with_memory);
    void update();
    void set_health(float health, float potential);         // 0 to 1
};
static_assert(sizeof(BossDisplay) == 0x3c);
void show_bars_of_boss(uint32_t unused, uint32_t has_power);

struct AllyDisplay : Display {                              // "AllyHUD"
    Ptr<Slot> health_scale, power_time;
    static AllyDisplay* construct(AllyDisplay*);
    static AllyDisplay* destroy(AllyDisplay*, uint32_t with_memory);
};
static_assert(sizeof(AllyDisplay) == 0x24);
void show_bars_of_ally(uint32_t has_health, uint32_t has_power);

struct RadarDisplay : Display {                             // "RadarHUD": switches the radar on and off, see radar.h
    void restart(uint32_t enabled);
    void show(uint8_t on);
    void enable(uint8_t on);
    void update();
};

struct MessageDisplay : Display {                           // "InfoPopUpHUD"
    enum Kind : uint32_t { NewObjective = 1, FailedObjective = 3, CompleteObjective = 4 };
    static constexpr uint32_t kMostLetters = 0x3ff;
    Ptr<Slot> text, prompt, frame, text_box, prompt_box, title;
    float time_left_of_text;                                // milliseconds
    uint32_t letters_per_step, letters;                     // letters: shown so far, of the page or the text
    int8_t input_pause, unknown_41[3];                      // steps
    addr font;
    uint32_t start_of_page;                                 // in the message
    char message[0x401];
    char page[0x12d];
    uint8_t stops_game;                                     // then it has pages, and the player goes on with a key
    uint8_t wants_page, is_done, is_last_page;
    uint8_t hid_ally, hid_radar, radar_waits, unknown_581[3];
    addr done;                                              // void()
    uint32_t unknown_588, is_centred;

    static MessageDisplay* construct(MessageDisplay*);
    static MessageDisplay* destroy(MessageDisplay*, uint32_t with_memory);
    void restart(uint32_t enabled);
    void update();
    void closed();
    void show_message(const char* text, uint32_t stops_game, uint32_t time, addr done, uint32_t kind, uint32_t is_centred);
    void next_page();
    uint32_t finish_page();                                 // whether nothing is left to read
    void fit_frame(const char* text);                       // to the number of lines
    void break_lines(char* text);
};
static_assert(sizeof(MessageDisplay) == 0x590 && offsetof(MessageDisplay, page) == 0x44d && offsetof(MessageDisplay, stops_game) == 0x57a && offsetof(MessageDisplay, done) == 0x584);
void cut_incomplete_control(char* text);                    // at the end of a text that has only been shown in part: "#BTN{Ju"
x87 width_of_letter(uint8_t letter, addr font, float scale, float spacing, int32_t tracking);

struct SubtitleDisplay : Display {                          // "SubtitleHUD"
    Ptr<Slot> text, film_text, background, text_box;        // film_text: in films that the game computes
    uint8_t only_cleared, unknown_2d[3];
    static SubtitleDisplay* construct(SubtitleDisplay*);
    static SubtitleDisplay* destroy(SubtitleDisplay*, uint32_t with_memory);
    void update();
    void set_text(const char*);
    void clear_text();
};
static_assert(sizeof(SubtitleDisplay) == 0x30);

struct HelpDisplay : Display {                              // "ButtonHelpHUD"
    uint32_t unknown_1c, control;                           // control: what the hero can do here
    uint8_t is_active, unknown_25[0x38 - 0x25];
    uint8_t get_control(uint32_t* to);                      // 1 if there is one
};
static_assert(sizeof(HelpDisplay) == 0x38);

struct PickupDisplay : Display {                            // "CollectibleHUD": dossiers and pieces of technology that have been found
    enum Kind : uint32_t { Dossier, Technology };
    Ptr<Slot> dossier_background, technology_background, dossier, technology, count;
    uint32_t unknown_30[6];
    float scale;                                            // the background grows and disappears
    uint8_t scale_alpha, unknown_4d[3];
    float time;
    uint8_t runs, unknown_55[3];
    uint32_t kind;

    static PickupDisplay* construct(PickupDisplay*);
    static PickupDisplay* destroy(PickupDisplay*, uint32_t with_memory);
    void update();
    void show_count(uint32_t kind, uint32_t count);
};
static_assert(sizeof(PickupDisplay) == 0x5c && offsetof(PickupDisplay, scale) == 0x48);

struct ClockDisplay : Display {                             // "TimerHUD"
    Ptr<Slot> background, change_background, time, change;  // change: seconds that were won or lost
    uint32_t unknown_2c[3];
    float change_time, scale;
    uint8_t scale_alpha, change_alpha, unknown_42[2];

    static ClockDisplay* construct(ClockDisplay*);
    static ClockDisplay* destroy(ClockDisplay*, uint32_t with_memory);
    void update();
    void set_time(uint32_t milliseconds);
    void show_change(int32_t milliseconds);
};
static_assert(sizeof(ClockDisplay) == 0x44 && offsetof(ClockDisplay, change_time) == 0x38);

struct ResultDisplay : Display {                            // "MissionFinishHUD"
    enum Answer : uint32_t { None, Again, Leave };
    Ptr<Slot> frame, status, retry;
    uint8_t waits, unknown_29[3];
    Answer answer;
    uint32_t is_lost;

    static ResultDisplay* construct(ResultDisplay*);
    void update();
    void show_result(uint32_t lost);
    void close();                                           // at once
private:
    void take_answer(Answer);
};
static_assert(sizeof(ResultDisplay) == 0x34);

using DisplayList = ArrayMap<Display, 12>;
struct DisplayManager {                                     // "HUDManager"
    addr table;
    DisplayList list;
    float shown_for;                                        // seconds; the display of the hero would go when they are over, but every step sets them again
    static DisplayManager* destroy(DisplayManager*, uint32_t with_memory);
    void update(float seconds);
};
static_assert(sizeof(DisplayManager) == 0x40);

// What the parts of the program share. The rest of the game finds the displays here.
struct Displays {
    Ptr<Component> objectives_page, screen_of_level;        // of the pause menu; both screens are "InGame"
    Ptr<HeroDisplay> hero;
    Ptr<BossDisplay> boss;
    Ptr<AllyDisplay> ally;
    Ptr<RadarDisplay> radar;
    Ptr<MessageDisplay> message;
    Ptr<SubtitleDisplay> subtitles;
    Ptr<HelpDisplay> help;
    Ptr<ResultDisplay> result;
    Ptr<PickupDisplay> pickups;
    Ptr<ClockDisplay> clock;
    Ptr<Component> screen;                                  // 30
    Ptr<DisplayManager> manager;
    float time;                                             // since the last step of the displays
    uint32_t inputs;                                        // how many steps of input came meanwhile
    uint8_t runs, unknown_41[3];
    uint32_t pressed[10], changed[10];                      // of each: keys that are down, keys that are new
};
static_assert(offsetof(Displays, screen) == 0x30 && offsetof(Displays, pressed) == 0x44 && offsetof(Displays, changed) == 0x6c);
bool player_accepts();                                      // with a sound
bool player_goes_back();

void create_displays();                                     // for a level
void destroy_displays();
void begin_displays();                                      // when a level starts
void restart_displays();
void place_displays();                                      // for the shape of the window
void move_parts(Size from, Size to);                        // when that changes
void stretch_covers();

void cover_screen(bool on);                                 // black
void show_all_displays(bool on);
void show_radar(bool on);
void show_boss(uint32_t on);                                // 1: on. These fade
void show_ally(uint32_t on);
void show_health_of_boss(float percent, float possible);
void show_power_of_boss(float percent);
void show_health_of_ally(float percent);
void show_power_of_ally(float percent);
void show_picture_of_boss(const char* material);
void show_picture_of_ally(const char* material);
void show_health_of_hero(uint8_t what, float percent, float possible); // what: 0 health, 1 power
void show_fury(uint8_t on);

void show_objective(uint32_t row, uint32_t status, const char* text); // in the pause menu; status as in objectives.h
void clear_objectives();
} // namespace xmn::menus
