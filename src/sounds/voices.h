#pragma once
// Voices: cues that something in the world plays. Only the loudest of them have a sequence and are heard.
#include "sounds/channels.h"
#include "zge/math.h"

namespace xmn::sounds {
constexpr uint16_t kNoVoice = 0xffff;
constexpr uint8_t kNoEars = 0xff;
struct Ears {
    zge::Matrix axes;
    zge::Vector place, old_place, velocity;                // 40
    Link link;                                             // 70
    uint8_t on, is_steady, unknown_7a[6];                  // is_steady: did not jump, so Doppler makes sense
};
static_assert(sizeof(Ears) == 0x80);
struct Voice {
    enum Flag : uint16_t { StaysAlive = 1, WaitsWhenSilent = 2, HasNoPlace = 0x4000, FindsVelocity = 0x2000, Used = 0x8000 }; // StaysAlive: silent now, heard again later
    uint16_t flags, handle;                                // handle: what plays; its lowest two bits say whether a tone or a sequence
    uint32_t sound;                                        // the address of a cue; with 1 of a tone
    Ptr<Settings> settings;
    uint32_t unknown_0c;
    zge::Vector place, last_place, velocity;               // 10
    float side, front;                                     // 40: how much each axis counts for the pan
    addr ended, context;                                   // 48
    Link link;                                             // 50
    float loudness, volume, own_volume;                    // 58: by distance and bus; what the game wants; what chance gave it
    float pan, front_pan, rank;                            // 64: rank: 0 is most important, 1 is not heard
    float priority, priority_when_quiet, unknown_78;       // 70
    int16_t doppler, steps, own_steps;                     // 7c
    uint8_t unknown_82[14];
    uint32_t number() const { return number_of(this, original::kVoices); }
};
static_assert(sizeof(Voice) == 0x90 && offsetof(Voice, own_steps) == 0x80);
int start_voices();
void end_voices();
void forget_movement();                                    // the ears have jumped
void stop_all_voices(uint32_t with_ears);
void update_voices(float seconds);
// One voice, as update_voices() does it: first how loud it is heard, later the rest.
void update_one_voice(Voice*, float seconds, uint32_t only_loudness, float per_second);
uint16_t play(uint32_t sound, const Place*, uint32_t flags, addr ended, addr context); // kNoVoice: too quiet or too soon
uint16_t play_cue(uint32_t cue, const Place*, uint32_t flags, addr ended, addr context);
uint16_t play_tone(uint32_t tone, const Place*, uint32_t flags, addr ended, addr context);
void on_voice_end(uint32_t voice, addr ended, addr context);
void stop_voice(uint32_t voice);
void place_voice(uint32_t voice, const Place*);            // nullptr: it is everywhere
void move_voice(uint32_t voice, const Place* velocity);    // nullptr: it finds out itself
void set_voice_steps(uint32_t voice, uint32_t);
void set_voice_volume(uint32_t voice, float);
uint32_t voice_plays(uint32_t voice);

float fast_distance(float x, float y, float z);            // a few percent off
x87 logarithm(float);                                      // by a table, up to 4
uint8_t nearest_ears(const Place*, bool fast, float* distance);
struct Heard { float *loudness, *pan, *front_pan; int16_t* steps; }; // what is nullptr is not worked out
void hear(uint8_t ears, float distance, const Falloff*, const Place*, const Place* velocity, const Heard&, float side, float front, const Bus*, float seconds);
// Steps of the functions above that the original has as functions of their own.
float loudness_at(const Falloff&, float distance, const Bus*); // 0: too far to be heard
void find_pan(const Ears&, const Place&, float distance, float side, float front, float* pan, float* front_pan);
// hear() by the ears that are nearest to the place.
void hear_from(const Place*, const Falloff*, const Place* velocity, float* loudness, float* pan, float* front_pan, int16_t* steps, float side, float front, const Bus*, float seconds);
void end_voice(Voice*, uint32_t why);                     // why: 1: another one needs its place
void set_doppler_factor(float);
x87 doppler_factor();
void set_distance_factor(float);
void set_side_pan(float);
void set_front_pan(float);
void place_ears(uint32_t ears, const Place*);
const zge::Vector* place_of_ears(uint32_t ears);
const zge::Vector* velocity_of_ears(uint32_t ears);
void turn_ears(uint32_t ears, const zge::Matrix*);
void set_ears_velocity(uint32_t ears, const zge::Vector*);
void switch_ears(uint32_t ears, uint32_t on);
uint8_t count_ears();
} // namespace xmn::sounds
