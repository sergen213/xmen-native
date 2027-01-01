#pragma once
// All sound of the game: its memory, the volumes that the player chooses, music and speech that fade, and the start and end of a mode.
#include "world/original_sound.h"
#include "zge/xml_loader.h"
#include "zge/xml.h"

namespace xmn::world {
struct BusScope : zge::XmlScope {                          // an element that names the buses of a group
    Ptr<uint32_t> count, names;
    uint32_t room;
    char short_name[4];
    addr audition;                                         // the sound that shows how loud it is

    static uint8_t read(BusScope*, zge::XmlDocument*, void* target, void* context);
};
static_assert(sizeof(BusScope) == 0x28);
struct Ears {                                              // of one player: where he hears from
    addr objects[3];                                       // INFERENCE: a cut scene exchanges them
    uint32_t padding_0c, last_place[4];                     // where the first of them was in the last step, a Vec
    zge::Link link;
    uint8_t number, flags, padding_2a[6];                  // number: of the player, for the library
};
static_assert(sizeof(Ears) == 0x30 && offsetof(Ears, link) == 0x20);

// ---- memory of its own
void create_sound_memory();
void end_sound_memory();
addr allocate_sound(uint32_t bytes);
void* allocate_for_sounds(uint32_t bytes);
void release_sound(void*);
void* allocate_voice();
void release_voice(void*);

// ---- the program and its modes
void add_scope(zge::XmlScope*, uint32_t tag, addr table); // a reader for one kind of element
uint8_t start_sounds();
void end_sound_program();
void load_sounds_of_mode();
void finish_sounds_of_mode();
void forget_sounds_of_mode();
void update_sounds(float dt);
uint32_t sound_runs();
Ears* new_ears_of_pad(uint8_t pad);
Ears* ears_of_pad(uint8_t pad);
uint32_t material_of_kind(uint8_t kind);
void start_ears();
void end_ears();

// ---- volumes
void set_music_volume(float);
void set_voice_volume(float, uint8_t lets_hear);
void set_effect_volume(float, uint8_t lets_hear);
void set_auditions(uint8_t on);
void fade_effects(float to, int stays, float seconds);     // stays: what plays goes on, unheard
void fade_speech(float to, int stays, float seconds);
void fade_scene_speech(float to, int stays, float seconds);
bool effects_fade();
bool game_sounds_fade();
bool scene_speech_fades();
void end_fade_of_menu_sounds();
uint8_t play_accept();
uint8_t play_back();
uint8_t play_third_menu_sound();                           // its name is lost
void stop_audition();                                      // of the volume settings, and no new one
void fade_game_sounds(float to, int stays, float seconds); // to 0: the files that play go on unless `stays` is 0
x87 film_volume();                                         // 0 to 1
x87 level_of_buses(Ptr<original::Bus>* buses, uint32_t count); // their average; 0 without any
void set_level_of_buses(Ptr<original::Bus>* buses, int32_t count, float level, const void* audition, uint8_t* lets_hear);
uint32_t find_buses(Ptr<original::Bus>* to, const uint32_t* names, uint32_t count);
void fade_buses(uint32_t count, Ptr<original::Bus>* buses, float to, float seconds);
} // namespace xmn::world
