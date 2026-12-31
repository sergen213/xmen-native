#pragma once
// Sounds and pictures of a character: those of its attacks, and events with a name, from assets/CharFX/*/character.xml.
#include "heroes/objects.h"
#include "zge/containers.h"

namespace xmn::zge { struct XmlDocument; }
namespace xmn::heroes {
struct Hero;
struct SoundRequest {
    uint32_t sounds;
    Ptr<const Vector> place, velocity;
    Ptr<const Vector> normal;
    uint32_t surface, which, model, other_model;
};
struct PictureRequest {
    uint32_t table;
    uint8_t unknown_04[0x1c];
    zge::HashEntry entry;
    uint8_t unknown_30[0x10];
    Matrix place;                                  // 40
    uint32_t always_0_at_80, name;
    Ptr<uint32_t> holder;                          // 88: of the thing the picture moves with
    uint32_t definition;
    uint16_t flags;                                // 90
    uint8_t unknown_92[0xe];
    PictureRequest* begin();                       // nothing special: no name, no holder, no place
};
static_assert(offsetof(PictureRequest, place) == 0x40 && offsetof(PictureRequest, flags) == 0x90 && sizeof(PictureRequest) == 0xa0);

void stand_along(Matrix* to, Vector* ahead);       // `ahead` becomes a unit vector; to is a turn whose third axis it is

struct CharacterEvent : zge::HashEntry { uint32_t picture, sound; };
struct CharacterEffects : zge::HashEntry {
    uint32_t combat, event_scenes, scope;          // 10: names made of the character's
    Ptr<uint8_t> last_picture;
    uint32_t set_only_20;
    zge::HashTable events;                         // 24
    uint32_t playing;
    CharacterEffects* create(uint32_t name, const char* file);
    void destroy();
    uint32_t find_sounds(uint32_t name) const;     // of an attack
    CharacterEvent* find_event(uint32_t name) const;
    uint32_t show_effect(uint32_t name, const SoundRequest*); // always 1
    uint32_t play(const SoundRequest*, bool shows);
    // What is heard when a hit is blocked: a table of sounds by the surface, or one sound.
    uint32_t play_blocked(const uint32_t* sound, const Vector* place, const Vector* velocity, uint32_t surface, uint32_t which);
    void play_sound(uint32_t sounds, const Vector* place, const Vector* velocity, const Vector* normal, uint32_t surface, uint32_t which);
    uint32_t show_event(const CharacterEvent*, uint32_t model, Ptr<uint8_t>* picture, uint32_t flags);
    uint32_t play_event(uint32_t name, uint32_t model, Ptr<uint8_t>* picture, uint32_t flags);
};
static_assert(offsetof(CharacterEffects, last_picture) == 0x1c && sizeof(CharacterEffects) == 0x30);
CharacterEffects* effects_of(const Hero*);
PictureRequest* request_picture(PictureRequest*, uint32_t name, uint32_t model); // 0: it stays where it is put
uint8_t* new_picture(const char* name, const Vector* place = nullptr);
void drop_picture(Ptr<uint8_t>*);                  // it lasts as long as somebody counts it
void destroy_all_character_effects();
bool read_character_events(uint32_t, zge::XmlDocument*, uint32_t target, uint32_t argument);
bool read_character_scenes(uint32_t, zge::XmlDocument*, uint32_t, uint32_t);
bool read_character_event(uint32_t, zge::XmlDocument*, uint32_t, uint32_t);

PictureRequest* request_defined_picture(PictureRequest*, const void* definition, uint32_t* holder);
bool show_footprint(const Vector* place, uint32_t ground, uint32_t who);

struct PictureFade { Ptr<uint8_t> picture; float left, from, now, to; }; // left: seconds
struct PictureFadeOrder { Ptr<uint8_t> picture; float seconds, from, to; };
void add_picture_fade(const PictureFadeOrder*);
void remove_picture_fades(), update_picture_fades(float seconds);
void update_beams(float seconds), forget_beams();
void apply_picture_tuning();

struct Blur {                                      // of the whole picture, that goes away
    uint32_t fades;
    float from, now, seconds;                      // 0 to 255
};
void make_blur(), destroy_blur(), start_blur(uint32_t strength), stop_blur(float seconds), update_blur(float seconds);
} // namespace xmn::heroes
