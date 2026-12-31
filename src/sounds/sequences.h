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
// What is read from a track, as its handler gets it. A command leaves the fields alone that it does not have.
struct Command {
    Ptr<Sequence> sequence;
    uint32_t time;                                         // of a note: how long it lasts. Skipping by chance: where the weights are
    union {                                                // the arguments
        uint8_t byte[4];
        uint16_t word[2];
        uint32_t offset;                                   // within the track
    };
    float volume;                                          // of a note
    addr handler;                                          // the original function that does it, 0: it does nothing
};
static_assert(sizeof(Command) == 0x14);
// What is heard: the number of a tone or of a sequence, shifted by two, and its kind in the lowest bits.
constexpr uint32_t kIsTone = 1, kIsSequence = 2;

int start_mixer();
void end_mixer();
void update_mixer();
uint8_t new_sequence(const Cue*, uint32_t flags);
void start_sequence(uint8_t number);                       // or goes on with a paused one
void stop_sequence(uint8_t number);
uint8_t state_of_sequence(uint8_t number);
void set_sequence_speed(uint8_t number, float);
uint32_t set_sequence_steps(uint8_t number, int16_t);      // 0 always
uint32_t set_sequence_place(uint8_t number, float volume, const zge::Vector*); // 0 always
void set_sequence_pan(uint8_t number, float volume, float pan, float front_pan);
// Where a sound in three dimensions is, how loud and how high; a sequence also plays at its usual speed again.
void move_sound(uint32_t handle, const zge::Vector* place, int16_t steps, float volume);

// ---- what a track is made of
uint32_t command_dword(const uint8_t*);                    // four bytes, wherever they lie
uint32_t read_command(Sequence*, Command*);                // and goes on to the next one. 0: no operation has this number
void insert_note(Sequence*, Note*);                        // by the time it ends
void forget_note(Note*);                                   // stops its tone
// The handlers, 1: done.
uint32_t play_note(Command*);
uint32_t set_value(Command*);                              // 0: a value that does not exist
uint32_t mark(Command*);
uint32_t jump(Command*);
uint32_t set_continue(Command*);
uint32_t skip_by_chance(Command*);
uint32_t repeat(Command*);
uint32_t set_priority(Command*);
} // namespace xmn::sounds
