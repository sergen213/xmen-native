#pragma once
// Tones: samples in memory that DirectSound plays. A tone has a number that stays; one of 24 slots plays it, and the most important ones win.
#include "sounds/banks.h"

namespace xmn::sounds {
constexpr uint8_t kNoTone = 0xff;
struct Cached {                                            // buffers that wait for the same sample
    Ptr<const Sample> sample;
    uint8_t is_used, unknown_05[3];
    uint32_t last_used;                                    // milliseconds
    addr buffer, buffer_3d;                                // IDirectSoundBuffer, IDirectSound3DBuffer
};
static_assert(sizeof(Cached) == 0x14);
struct Slot {
    enum State : uint8_t { Free, Ended, Playing };
    enum Flag : uint8_t { FreesTone = 1 };                 // nobody sets it
    uint8_t state, flags, priority, tone_number;
    uint32_t unknown_04;
    Ptr<const Tone> tone;
    Ptr<Cached> cached;
    addr buffer, buffer_3d;                                // 10
};
static_assert(sizeof(Slot) == 0x18);
int open_sound_library(addr* settings);                    // window, then flags: 1: 8 bits, 2: mono. 0: it runs
void close_sound_library();
void reset_sound_library();                                // stops everything
void update_sound_library();
void set_in_3d(uint32_t on);
void reset_tones_and_slots();                              // no tone, no slot in use
addr find_listener();                                      // IDirectSound3DListener of a primary buffer, 0: none
void flatten_listener(const addr* listener);               // no rolloff, no Doppler: the library works both out itself

// ---- buffers
Cached* idle_buffer_of(const Sample*);                     // one that waits for this sample, or nullptr
bool give_buffer(Slot*, const Tone*, const Sample*);       // false: none could be made
void clear_slot(Slot*);                                    // its buffer waits for the next tone
void count_slots();                                        // that have a buffer
void forget_old_buffers();                                 // that have waited for ten seconds
void release_cached();                                     // all buffers that wait
void stop_slots_of(const Tone*);

uint8_t new_tone(const Tone*, uint8_t priority);           // kNoTone: no slot, or no buffer
void start_tone(uint8_t number);
void stop_tone(uint8_t number);
uint8_t state_of_tone(uint8_t number);                     // Slot::State; Playing when it has none
uint32_t set_volume(uint8_t number, float);                // 0 always
void set_pan(uint8_t number, float);
void set_pitch(uint8_t number, int16_t cents);
uint32_t set_place(uint8_t number, const Place*);          // 0 always
int32_t decibels(float volume);                            // hundredths, 0 to -10000
void place_listener(const Place* where, const Place* front, const Place* top); // and makes all places of this step count
bool is_in_3d();
} // namespace xmn::sounds
