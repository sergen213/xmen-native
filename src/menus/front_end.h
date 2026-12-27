#pragma once
// The front end: menus outside of the game, which the library "Sidecar" shows out of a package. This class ties their named values to the game.
#include "menus/saves.h"
#include "menus/sidecar_library.h"
#include "world/anim_object.h"
#include "zge/director.h"

namespace xmn::menus::sidecar {
struct FrontEnd;

struct Hardware : Listener {                                // "CZgeSidecarHardware": pads and keyboard
    Ptr<FrontEnd> front_end;
    uint32_t screen_takes_input;

    bool attach(Tree* t);
    void changed(const char* name, int32_t value);
    void update();
private:
    void look_for_pads();
    void type();
};
struct SettingsMenu : Listener {                            // "CZgeSidecarOptionMenu"
    uint32_t unknown_08;
    int32_t brightest, darkest;
    uint8_t is_busy;                                        // bit 0; what it sets itself does not count as a change
    uint8_t unknown_15[3];

    bool attach(Tree* t);
    void changed(const char* name, int32_t value);
private:
    struct Volume;
    void change_volume(const Volume&, int32_t value, bool is_quiet, bool in_menu);
    void choose_difficulty(int32_t);
};
static_assert(sizeof(Hardware) == 0x10 && sizeof(SettingsMenu) == 0x18);

struct Script {                                             // "zgeSidecarDirectorScript", a heroes::SceneInstance: tells the front end that it is over
    addr table;
    uint8_t unknown_04[0x8c];
    addr listener_table;
    uint8_t unknown_94[0x1c];
    Ptr<FrontEnd> front_end;

    Script* construct(const void* scene, FrontEnd*);
    void destruct();
    Script* destroy(uint32_t with_memory);
    zge::Director* director() { return reinterpret_cast<zge::Director*>(this); }
};
static_assert(sizeof(Script) == 0xb4);

struct FrontEnd : Listener {                                // "zgeSidecarMenu"
    static constexpr uint32_t kSounds = 10;
    addr unknown_08, unknown_0c, animations;
    Host host;
    uint32_t unknown_88, has_scenes;
    int32_t pictures_to_wait;
    uint32_t unknown_94, asks;                              // asks: a question of the memory card is on the screen
    char later_name[0x100];
    int32_t later_value;
    uint32_t unknown_1a0;
    uint8_t unknown_1a4[0x504];
    uint32_t spare;
    char much_later_name[0x100];
    int32_t much_later_value;
    uint32_t much_later;                                    // in pictures
    zge::AnyPtr music;
    Hardware hardware;
    SettingsMenu settings_menu;
    Saves saves;
    Listener unused[2];
    uint32_t unknown_818;
    world::SoundSlot sounds[kSounds], voices[kSounds];
    uint32_t next_voice;
    uint32_t starts_fresh, only_cleared[2], script_is_over; // nothing here reads the two in the middle
    Ptr<Script> script;

    FrontEnd* construct();
    void destruct();
    bool start();
    int update(float seconds);
    void set_later(const char* name, int32_t value);
    void set_much_later(const char* name, int32_t value, uint32_t pictures);
    void run_script(uint32_t name, uint32_t tells, uint32_t is_over); // is_over: goes to its end at once
    void number_changed(const char* name, int32_t value);
    void text_changed(const char* name, const char16_t* text);
    void list_levels();                                     // for the developers
    void add_level(int32_t number, const char* title, const Ptr<const char>* stages, int32_t count);
private:
    void play(uint32_t sound, const char* name);
    void stop_sound(const char* name);
    void launch_level();
    void launch_mission();
};
static_assert(offsetof(FrontEnd, has_scenes) == 0x8c && offsetof(FrontEnd, later_name) == 0x9c && offsetof(FrontEnd, spare) == 0x6a8 && offsetof(FrontEnd, much_later) == 0x7b0
    && offsetof(FrontEnd, saves) == 0x7e0 && offsetof(FrontEnd, sounds) == 0x81c && offsetof(FrontEnd, next_voice) == 0x8bc && sizeof(FrontEnd) == 0x8d4);

void enter_front_end();                                     // the state "menu" of the program
int update_front_end(float seconds);
void leave_front_end();
int32_t language_of_tree(uint32_t language);
} // namespace xmn::menus::sidecar
