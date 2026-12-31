#pragma once
// A sound is named, and found in the files once they are loaded; a slot is where one plays.
#include "world/original_sound.h"

namespace xmn::world {
// A sound of something in a ring of those that are heard: out of the ring and silent.
void end_source(addr source);                              // of an event of a director
void stop_point_sound(addr point_sound);                   // also: it no longer plays
struct NamedSound {
    enum Kind : uint8_t { Unknown = 1, Sample, Cue, Table, Stream }; // Unknown: `value` is the name, 0: no sound
    enum Flag : uint8_t { KindMask = 7, Waits = 8 };       // Waits: is looked up again when all files are loaded
    uint32_t value;
    uint8_t flags, unknown_05[3];

    Kind kind() const { return Kind(flags & KindMask); }
    static NamedSound* construct(NamedSound*, int);
    static void destruct(NamedSound*);
    static uint32_t name(const NamedSound*);               // 0: none, or found already
    static uint8_t is_settled(const NamedSound*, uint32_t, uint32_t);
    static uint32_t length_place(const NamedSound*);       // INFERENCE: what the library knows of it
    static uint8_t settle(NamedSound*, uint32_t value, Kind, uint8_t stops_waiting);
    static void look_up(NamedSound*, uint32_t name, uint8_t waits, uint8_t loaded_only, uint8_t stops_waiting);
    static void set(NamedSound*, uint32_t name, uint8_t waits, uint8_t stops_waiting);
    static void set_by_text(NamedSound*, const char* name, uint8_t waits, uint8_t stops_waiting);
    static NamedSound* assign(NamedSound*, const NamedSound*);
    static uint32_t is_same(NamedSound*, const NamedSound*);
};
static_assert(sizeof(NamedSound) == 8);
uint8_t create_named_sounds();
void finish_named_sounds();
int look_up_again(NamedSound*, void* context);             // visitor
void wait_for_files(NamedSound*);
void set_all_wait(uint8_t);

struct VoiceSlot {
    enum Flag : uint32_t { Plays = 1, Once = 2, Flag4 = 4 }; // Flag4: meaning not known; the library gets 1 for a cue without it, and for a stream that plays once with it
    static constexpr uint16_t kNone = 0xffff;
    uint16_t voice;                                        // of the library
    uint8_t kind, padding_03;                              // of the sound
    uint32_t flags;

    bool has_voice() const { return (kind == NamedSound::Sample || kind == NamedSound::Cue || kind == NamedSound::Stream) && voice != kNone; }
    static VoiceSlot* construct(VoiceSlot*);
    static void destruct(VoiceSlot*);
    static uint32_t play(VoiceSlot*, const NamedSound*, const Vec* where, const Vec* velocity, uint32_t choice, uint8_t once, uint8_t flag_4, int32_t held);
    static uint8_t move(VoiceSlot*, const Vec* where, const Vec* velocity, const NamedSound* again);
    static void stop(VoiceSlot*);
    static void forget(VoiceSlot*);                        // it plays on
    static uint8_t is_playing(const VoiceSlot*);
    static void set_volume(VoiceSlot*, float);
    static void set_pitch(VoiceSlot*, float);
};
static_assert(sizeof(VoiceSlot) == 8);
uint8_t play_once(const NamedSound*, const Vec* where, const Vec* velocity, uint32_t choice, float volume);
void voice_ended(uint32_t, uint32_t goes_on, VoiceSlot*);  // called by the library

struct AttachedSource {                                    // a sound that an entity takes along; a component of it
    addr table;
    VoiceSlot slot;
    Ptr<Entity> entity;
    zge::Link link;                                        // itself: in no list
    NamedSound sound;

    static AttachedSource* construct(AttachedSource*);
    static void destruct(AttachedSource*);
    static AttachedSource* destroy(AttachedSource*, uint32_t with_memory);
    static void attach(AttachedSource*, Entity*);
    static void owner_goes(AttachedSource*, Entity*);      // the entity takes its components away
};
static_assert(sizeof(AttachedSource) == 0x20);
void create_attached_sources();
void forget_attached_sources();
uint8_t update_attached_sources();

struct Speech {                                            // what somebody says; he says one thing at a time
    uint32_t speaker;
    float time, lasts;
    zge::Link link;
    uint8_t variant, unknown_15[3];                        // which of the voices "_a" to "_c"
    VoiceSlot slot;

    static Speech* of(uint32_t speaker, float lasts);      // 0: too many speak
    static void begin(Speech*, uint32_t speaker, float lasts);
    static void end(Speech*);
    static void say(Speech*, uint32_t name, const Vec* where, const Vec* velocity, uint32_t choice); // not while another variant is heard
    // Somebody says something: with the speech of `slot` if he has one, else with the one by which he speaks already, else with a free one.
    // The slot that says it; 0: nobody was free.
    static VoiceSlot* speak(uint32_t speaker, uint32_t name, const Vec* where, const Vec* velocity, float lasts, uint32_t choice, VoiceSlot* slot);
};
static_assert(sizeof(Speech) == 0x20 && offsetof(Speech, slot) == 0x18);
void construct_speech_slots();                             // the slot of every speech, when the program starts
void destruct_speech_slots();                              // and when it ends
void create_speeches();
void forget_speeches();
void update_speeches(float dt);
VoiceSlot* create_speech(uint32_t speaker);
void delete_speech(VoiceSlot*);
void start_noting_variants();                              // so that the same speeches may be heard again
void end_noting_variants();

void create_source_lists();
void forget_sources();
void update_sources(float dt);
} // namespace xmn::world
