#pragma once
// Files of sounds (".zsd" loaded, ".zss" streamed) and the buses that mix what is in them.
#include "sounds/original.h"

namespace xmn::sounds {
struct Named { uint32_t name, index; };                    // sorted by name; index -1: none
struct SampleData { uint32_t bytes; addr memory; };
struct Sample {
    enum Flag : uint16_t { Loops = 1, Bytes8 = 4 };        // Bytes8: samples of 8 bits, not of 16
    uint16_t file, flags;                                  // file 0xffff: none
    uint32_t rate;
    Ptr<SampleData> data;                                  // 08: decoded, only in a bank that is loaded with its samples
    uint32_t unknown_0c[3];
    uint8_t channels, unknown_19;
    uint16_t bank;                                         // 1a
};
static_assert(sizeof(Sample) == 0x1c);
struct SampleFile { uint32_t offset, bytes, codec; uint32_t unknown_0c[2]; char name[64]; };
static_assert(sizeof(SampleFile) == 0x54);
struct Tone {                                              // a sample as something plays it
    uint16_t sample, pitch;                                // pitch: 4096 is as it was recorded
    uint8_t volume;                                        // 0 to 127
    int8_t pan;
    uint8_t reach;                                         // 06: how far it can be heard
    uint8_t unknown_07[15];
    uint16_t bank;                                         // 16
};
static_assert(sizeof(Tone) == 0x18);
struct Bus;
struct Falloff {                                           // how loud something is at a distance
    float near_curve, near, full, far, far_end, far_curve; // louder than usual below `near` never happens: it fades in there, is full up to `full` and silent from `far`
    float doppler;
};
struct Settings {                                          // of a cue
    zge::AnyPtr cue;
    Falloff falloff;                                       // 04
    float pause, varies_pause, next_time;                  // 20: next_time: it does not start again before
    uint16_t priority, priority_when_quiet;                // 2c
    Ptr<Bus> bus;                                          // 30: a name until buses are connected
    float volume, varies_volume, pitch, varies_pitch;
};
static_assert(sizeof(Settings) == 0x44 && offsetof(Settings, volume) == 0x34);
struct ToneMap { uint8_t first, count; uint16_t bank; struct { uint8_t tone; int8_t note; } tones[1]; }; // one tone for each note
struct Cue {                                               // a sequence of commands
    uint8_t volume;
    int8_t pan;
    uint8_t tone, map;                                     // 0xff: none
    uint32_t unknown_04;
    Ptr<const uint8_t> track;                              // 08: "ZTRK"
    uint16_t unknown_0c, bank;
};
static_assert(sizeof(Cue) == 0x10);
struct Element { uint16_t sample, repeats; uint32_t chance; float pause, varies_pause, next_time; uint32_t used; };
static_assert(sizeof(Element) == 0x18);
struct Stream {                                            // music, speech and long sounds, read while they play
    enum Order : uint8_t { AnyPlace, ByChance, LeastUsed, InOrder };
    float pitch, varies_pitch, volume, varies_volume;
    uint32_t chance;                                       // 10
    float pause, varies_pause;
    Falloff falloff;                                       // 1c
    uint32_t count;                                        // 38: of the elements
    Ptr<Element> elements;
    float next_time;                                       // 40
    uint16_t bank;
    uint8_t unknown_46, order;
    uint16_t priority, priority_when_quiet;                // 48
    Ptr<Bus> bus;                                          // 4c
    int32_t last;                                          // 50: element
};
static_assert(sizeof(Stream) == 0x54);
struct BusData { uint32_t name, parent; float volume; uint32_t quiets; float amount, seconds_down, seconds_up; }; // quiets: name of a bus that gets quieter while something plays here
static_assert(sizeof(BusData) == 0x1c);
struct Tables {                                            // begins as in the file; offsets become addresses
    uint32_t magic, platform, reserved, end;
    uint32_t tone_count; Ptr<Named> tone_names; Ptr<Tone> tones;
    uint32_t sample_count; Ptr<Named> sample_names; Ptr<Sample> samples;
    uint32_t file_count; Ptr<Named> file_names; Ptr<SampleFile> files;
    uint32_t track_count; addr track_names; Ptr<Ptr<uint8_t>> tracks;
    uint32_t cue_count; Ptr<Named> cue_names; Ptr<Cue> cues;
    uint32_t unknown_4c[3];
    uint32_t map_count; addr map_names; Ptr<Ptr<ToneMap>> maps;
    uint32_t settings_count; Ptr<Settings> settings;       // 64
    uint32_t stream_count; Ptr<Named> stream_names; Ptr<Stream> streams; Ptr<Element> elements;
    uint32_t bus_count; Ptr<BusData> buses;                // 7c
};
static_assert(offsetof(Tables, cues) == 0x48 && offsetof(Tables, settings) == 0x68 && offsetof(Tables, buses) == 0x80);
struct Bank {
    enum Flag : uint32_t { Used = 1, HasSamples = 2, OwnsMemory = 4 };
    static constexpr uint32_t kMost = 16, kAll = 0xfffe;
    uint32_t flags;
    Ptr<Tables> tables;
    char path[64];
};
static_assert(sizeof(Bank) == 0x48);
inline Bank& bank(uint32_t number) { return guest::ptr<Bank>(original::kBanks)[number]; }
inline Tables& tables_of(uint32_t number) { return *bank(number).tables; }
struct FileInfo { Ptr<const char> path; uint32_t offset, bytes; }; // where the samples lie; there is one for all
FileInfo* file_info(uint32_t file, uint16_t bank);         // of the file with the samples; the same object every time
const Sample* sample_of(const Tone&);                      // nullptr: it has none

uint32_t open_bank(const char* path, uint32_t with_samples, uint16_t* number); // 0, or 1: no file, 2: cannot read it, 3: empty or no memory
void close_bank(uint32_t number);                          // kAll: every one
void close_loaded_bank(uint16_t number);
uint32_t take_bank_number(uint32_t has_samples);           // 0xffff: all are taken
void forget_play_times(uint16_t number);                 // of its settings and streams: all of them may start again, in any order
void link_bank_tables(uint16_t number);                    // the offsets of the file become places, and what is in it is counted
void uncount_bank(uint16_t number);                        // and its number is free again
Stream* find_stream(uint32_t bank, uint32_t name);
Tone* find_tone(uint32_t bank, uint32_t name);
uint32_t name_of_sample(uint32_t bank, uint32_t index);
Cue* find_cue(uint32_t bank, uint32_t name);
Tone* checked_tone(uint32_t bank, Tone*);                  // nullptr when it is not one of the bank
Cue* checked_cue(uint32_t bank, Cue*);
Stream* checked_stream(uint32_t bank, Stream*);
Settings* settings_of(const Cue*);
const Falloff* falloff_of(uint32_t sound);                 // the lowest bit says that it is a tone

// ---- buses
struct Fade {
    float from, to, seconds, time;
    float level() const;
    void begin(float to_, float seconds_);                 // from where it is
};
struct Bus {
    float volume, level;                                   // level: with everything above it
    Ptr<BusData> data;
    Ptr<Bus> parent, quieted;                              // quieted: what gets quieter while something plays here
    Fade fade, quiet;                                      // 14
    Link link;                                             // 34: within the parent
    Link children;                                         // 3c
    int32_t users, quieters;                               // 44
    static Bus* of(Link* l) { return reinterpret_cast<Bus*>(guest::ptr<uint8_t>(guest::to_guest(l) - offsetof(Bus, link))); }
};
static_assert(sizeof(Bus) == 0x4c);
Bus* master_bus();
Bus* find_bus(uint32_t name, Bus* within);
float level_of_fade(const Fade*);
void connect_bus(Bus*, BusData*);                          // below the parent that the data names
Bus* create_bus(BusData*);
void connect_buses();                                      // when banks have been loaded
void forget_buses();
void release_bus(Bus*, uint32_t with_memory);
void update_bus(Bus*, float seconds);
void update_buses(float seconds);
void begin_use(Bus*);
void end_use(Bus*);
} // namespace xmn::sounds
