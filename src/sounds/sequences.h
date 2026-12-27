#pragma once
// Sequences: cues that play. Each runs a track of small commands, which play notes, change values, jump and wait.
#include "sounds/channels.h"

namespace xmn::sounds {
constexpr uint8_t kNoSequence = 0xff;
constexpr uint32_t kForever = 0x7fffffff;
struct Note {
    enum Flag : uint8_t { Used = 1, Silent = 2 };          // Silent: counts, but has no tone
    uint8_t flags, unknown_01;
    int16_t steps, lowest, highest;                        // hundredths of a half tone
    float volume, pan, front_pan;
    uint8_t priority, unknown_15[3];
    Ptr<const Tone> tone;                                  // 18
    uint8_t number, unknown_1d[3];                         // of the tone that plays
    uint32_t time;                                         // 20: updates after the note before it in the list
    Ptr<Note> next;
};
static_assert(sizeof(Note) == 0x28);
struct Sequence {
    enum State : uint8_t { Ended = 1, Playing, Paused };
    enum Flag : uint16_t { Mode = 3, ForgetsItself = 4, WasCut = 0x400, Repeats = 0x800, SilentAtTimes = 0x1000, IsSilent = 0x2000, RunsOn = 0x4000, Used = 0x8000 };
    uint16_t flags;
    uint8_t state, unknown_03;
    float note_volume, volume;                             // 04: of the last note; what the voice asks for
    float unknown_0c;
    zge::Vector place;                                     // 10
    float own_volume, pan, front_pan;                      // 20
    int8_t bend; uint8_t unknown_2d;
    int16_t steps;                                         // 2e
    Ptr<const Cue> cue;
    uint32_t registers[4];                                 // 34
    Ptr<const Tone> tone;                                  // 44: every note plays it, at its own height
    Ptr<const ToneMap> map;                                // 48: or each note has its tone
    Ptr<const uint8_t> start, at, continue_at;             // 4c
    uint32_t wait, tick, beat;                             // 58: 4096 for one unit of time
    Ptr<Note> notes;                                       // 64
    addr on_mark, context;
    uint16_t bank, unknown_72;                             // 70
    uint32_t order;                                        // 74: how many have been started before it
    uint8_t lowest, highest;                               // 78: half tones below and above a note
    int8_t side, front;
    uint8_t priority, unknown_7d[3];
};
static_assert(sizeof(Sequence) == 0x80 && offsetof(Sequence, start) == 0x4c && offsetof(Sequence, bank) == 0x70);
struct Command {
    uint32_t operation;                                    // the upper five bits of the first byte; kNone: of no meaning
    uint32_t time;                                         // for a note: how long it lasts
    uint16_t a, b;
    uint32_t offset;                                       // within the track
    float volume;
    const uint8_t* weights;
};
int start_mixer();
void end_mixer();
void update_mixer();
uint8_t new_sequence(const Cue*, uint32_t flags);
void start_sequence(uint8_t number);                       // or goes on with a paused one
void stop_sequence(uint8_t number);
uint8_t state_of_sequence(uint8_t number);
void set_sequence_speed(uint8_t number, float);
void set_sequence_steps(uint8_t number, int16_t);
void set_sequence_place(uint8_t number, float volume, const zge::Vector*);
void set_sequence_pan(uint8_t number, float volume, float pan, float front_pan);
} // namespace xmn::sounds
