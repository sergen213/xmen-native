#pragma once
// Voices of streams: music, speech and other long sounds. A file of streams has only a few players, which the most important voices get.
#include "sounds/streams.h"
#include "sounds/voices.h"

namespace xmn::sounds {
// Each number that lies outside of -size to size goes onto the nearest of the two, or to 0 when it is next to nothing.
void limit_to_box(float* to, const float* v, const zge::Vector* size);
struct Zone {                                              // a sound that comes from everywhere within
    enum Kind : uint32_t { Sphere = 1, RoughSphere, Box, UprightBox = 6 };
    zge::Vector size;                                      // half of it; a sphere has its radius in w
    zge::Vector unknown_10;
    zge::Matrix axes;                                      // 20
    uint32_t kind;                                         // 60
    void construct(const zge::Vector* size_, const zge::Matrix* axes_, uint32_t kind_);
    void closest(Place*) const;                            // leaves a point within as it is
};
static_assert(sizeof(Zone) == 0x64);
struct StreamSlot {
    addr player;
    Ptr<const Sample> sample;
    uint32_t sample_number;
    Ptr<const FileInfo> info;
    Ptr<Element> element;                                  // 10
    Link link;
};
static_assert(sizeof(StreamSlot) == 0x1c);
struct StreamFile {
    enum Change : uint32_t { HasEnded, HasBegun };
    Link slots_in_use, slots;                              // slots: that nobody uses
    uint16_t bank, unknown_12;
    uint32_t name;                                         // 14: the program of the game gives it
    Link voices;                                           // 18: the most important first
    addr on_change, context;                               // 20
    Link link;
    uint32_t number() const { return number_of(this, original::kFiles); }
};
static_assert(sizeof(StreamFile) == 0x30);
struct StreamVoice {
    enum Flag : uint16_t { HasPlace = 2, HasVelocity = 4, GivesBack = 8, Stays = 0x10, StopsAtOnce = 0x20, HasZones = 0x40, Sounds = 0x80, Wanted = 0x100, Held = 0x200, Used = 0x400 };
    Ptr<Stream> stream;
    uint32_t unknown_04[3];
    zge::Vector place, velocity;                           // 10
    zge::Ring zones;                                       // 30
    float side, front, until;                              // 40
    Ptr<StreamSlot> slot;
    Ptr<StreamFile> file;                                  // 50
    Link link;
    addr ended, context;                                   // 5c
    int16_t own_steps, doppler;                            // 64: worked out, but a stream always plays at its own height
    float pan, front_pan, own_volume, volume, loudness, rank, priority, priority_when_quiet; // 68
    uint32_t ends_with_scene;                              // 88
    uint16_t flags, unknown_8e;
    uint32_t number() const { return number_of(this, original::kStreamVoices); }
};
static_assert(sizeof(StreamVoice) == 0x90 && offsetof(StreamVoice, volume) == 0x74);
// Steps of the functions below that the original has as functions of their own.
void halt_stream(StreamVoice*);
bool take_player(StreamVoice*);                            // false: the file has none left
bool give_player_back(StreamVoice*, bool for_same_stream, bool in_any_case);
Element* choose_element(StreamVoice*);                     // by the order of its stream; nullptr: none may be played yet
Element* next_element(StreamVoice*);                       // and counts it as played
float random_volume(const Stream&);
int32_t random_steps(const Stream&);
bool wants_to_play(Stream*);                               // by chance, and not before its time
bool is_muted(const StreamVoice&);                         // its bus is silent
void hear_stream(StreamVoice*, float seconds);             // loudness, pan and rank
void apply_volume(const StreamVoice&);
void update_file(StreamFile*, float seconds);
uint32_t file_of_bank(uint16_t bank);                      // kNoVoice: none is open
StreamSlot* open_slot(uint32_t bank, uint32_t sample, uint32_t stays_empty, uint32_t buffer_bytes, Link* to); // nullptr: it failed
void close_slot(StreamSlot*);
uint32_t load_element(StreamSlot*, uint16_t bank, uint32_t sample, Element*, uint32_t stays_empty, StreamVoice*); // 0: it failed
void close_file(StreamFile*);
void close_all_files();
void start_stream_voices(addr take_zone_link, addr give_zone_link); // 0: the usual ones
void end_stream_voices();
void update_stream_voices(float seconds);
uint16_t open_stream_file(uint32_t bank, uint32_t sample, uint32_t stays_empty, uint32_t name, uint32_t buffer_bytes); // one more player for it; the number of the file, or kNoVoice
void on_file_change(uint32_t file, addr call, addr context);
void visit_voices(uint32_t file, addr visit, uint32_t argument);
uint16_t bank_of_file(uint32_t file);
uint16_t play_stream(Stream*, const Place*, const Place* velocity, uint32_t gives_back, uint32_t stays, uint32_t stops_at_once, addr ended, addr context);
void on_stream_end(uint32_t voice, addr ended, addr context);
void set_stream_state(uint32_t voice, uint32_t state);     // 0: goes on, 1: gives its player back, 2: is held
uint32_t stream_plays(uint32_t voice);
uint32_t stream_sounds(uint32_t voice);
uint32_t stream_stays(uint32_t voice);
void stop_stream(uint32_t voice);
void place_stream(uint32_t voice, const Place*);
const zge::Vector* place_of_stream(uint32_t voice);        // nullptr: it has none
void move_stream(uint32_t voice, const Place* velocity);
void add_zone(uint32_t voice, const Zone*);
uint32_t has_zone(uint32_t voice, const Zone*);
void remove_zone(uint32_t voice, const Zone*);
uint32_t has_any_zone(uint32_t voice);
void set_stream_volume(uint32_t voice, float);
void stop_stream_in(uint32_t voice, float seconds);
uint16_t voice_of_stream(const Stream*);
void end_with_scene(uint32_t voice, uint32_t on);
uint32_t ends_with_scene(uint32_t voice);
uint32_t may_start(const Stream*);
} // namespace xmn::sounds
