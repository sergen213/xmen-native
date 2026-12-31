#pragma once
// Music: up to 32 pieces wait at a time, by priority; only a few of them play. Each comes and goes slowly, and may return after a pause.
#include "world/sound_slot.h"

namespace xmn::world {
struct Music {
    enum State : uint32_t { Silent = 1, FadesOut, FadesIn, Plays };
    enum Flag : uint8_t { Counts = 1, IsListed = 2 };      // Counts: is one of those that play
    NamedSound sound;
    VoiceSlot slot;
    float priority, fade_in, fade_out, fade_time;          // seconds
    float plays, rests, lasts, plays_at_least;
    float time, state_time;                                // time: in all
    zge::Link link;
    uint32_t state, wanted, name;
    uint8_t flags, unknown_4d[3];

    static Music* take(uint32_t name);                     // a free one; stays free until it is listed
    static Music* find(uint32_t name);
    static void list(Music*);
    static void play(Music*);
    static void end(Music*, uint8_t is_over);              // is_over: leaves the list
    static void update(Music*, float dt, uint32_t may_play);
};
static_assert(sizeof(Music) == 0x50 && offsetof(Music, link) == 0x38 && offsetof(Music, flags) == 0x4c);
void construct_music();                                    // the 32 pieces, when the program starts
void destruct_music();                                     // and when it ends
void create_music();
void forget_music();
void update_music(float dt);
void stop_music(uint8_t at_once, uint8_t is_over);
void pause_music(uint8_t on);
bool music_plays();
} // namespace xmn::world
