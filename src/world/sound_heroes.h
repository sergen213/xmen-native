#pragma once
// The sounds that only Nightcrawler and Iceman have, and how they play them.
#include "world/sound_play.h"

namespace xmn::world {
using FadingReader = SoundReader<FadingSoundSet>;
using SetReader = SoundReader<SoundSet>;
// take: all that the other one has; inherit: what it does not have itself. The limits of the cries are taken in any case.
struct HeroSounds : Cries {
    NamedSound attack;
    static void take(HeroSounds*, const HeroSounds* from);
    static void inherit(HeroSounds*, const HeroSounds* from);
};
struct NightcrawlerSounds : HeroSounds {
    FadingReader teleports;                                // NightcrawlerBamf
    uint32_t never_used_54[2];                             // no function of the sound reads or writes them
    SetReader shadow;
    FadingReader heals;
    SetReader slides;

    static uint8_t read(NightcrawlerSounds*, zge::XmlDocument*, const char* prefix);
    static void take(NightcrawlerSounds*, NightcrawlerSounds* from);
    static void inherit(NightcrawlerSounds*, NightcrawlerSounds* from);
};
static_assert(offsetof(NightcrawlerSounds, shadow) == 0x5c && offsetof(NightcrawlerSounds, slides) == 0xc4);
struct WolverineSounds : HeroSounds {
    FadingReader fury;                                     // 1c
    SetReader block;                                       // 54
    FadingReader heals;                                    // 84
    NamedSound claws_out, claws_in, fury_hit;              // bc
    static void take(WolverineSounds*, WolverineSounds* from);
    static void inherit(WolverineSounds*, WolverineSounds* from);
};
static_assert(offsetof(WolverineSounds, block) == 0x54 && offsetof(WolverineSounds, heals) == 0x84 && offsetof(WolverineSounds, claws_out) == 0xbc);
struct NightcrawlerPlayer {
    enum Flag : uint8_t { Teleports = 1, InShadow = 2 };
    FadingPlayer teleport;
    LoopPlayer shadow;
    FadingPlayer heal;
    LoopPlayer slide;
    uint8_t flags, unknown_c1[3];

    static void update(NightcrawlerPlayer*, const NightcrawlerSounds*, float dt, const Vec* where, const Vec* velocity);
    static void switch_teleport(NightcrawlerPlayer*, const NightcrawlerSounds*, uint8_t on, const Vec* where, const Vec* velocity); // the shadow is silent for so long
    static void switch_shadow(NightcrawlerPlayer*, const NightcrawlerSounds*, uint8_t on, const Vec* where, const Vec* velocity);
};
static_assert(offsetof(NightcrawlerPlayer, heal) == 0x60 && offsetof(NightcrawlerPlayer, flags) == 0xc0);

struct SlideSounds : FadingSoundSet {                      // louder the faster he slides
    struct Point { float speed, gain; };
    Cries cries;
    NamedSound breaks, cracks;                             // the ice
    Point curve[3];

    static SlideSounds* construct(SlideSounds*, const char* name, const char* kind);
    static void destruct(SlideSounds*);
    static void take(SlideSounds*, const SlideSounds* from);    // all that the other one has
    static void inherit(SlideSounds*, const SlideSounds* from); // what it does not have itself; the fading times in any case
    static x87 gain(const SlideSounds*, float speed);
    static int read(SlideSounds*, zge::XmlDocument*, const char* prefix);
};
static_assert(sizeof(SlideSounds) == 0x70 && offsetof(SlideSounds, curve) == 0x58);
struct IcemanSounds : HeroSounds {
    NamedSound skis_left, skis_right, flips, lands;
    SoundReader<SlideSounds> slides;
    FadingReader beam, beam_hits, shield, boosts, brakes;
    SetReader stalls, turns_left, turns_right, falls;
    ProjectileSoundReader snow;
    float turn_heard, turn_change;                         // from which part of the turn on, and by how much it jumps for a short sound

    static IcemanSounds* construct(IcemanSounds*, const char* name, const char* kind);
    static uint8_t read(IcemanSounds*, zge::XmlDocument*, const char* prefix);
    static void take(IcemanSounds*, IcemanSounds* from);
    static void inherit(IcemanSounds*, IcemanSounds* from);
};
static_assert(offsetof(IcemanSounds, slides) == 0x3c && offsetof(IcemanSounds, beam) == 0xb0 && offsetof(IcemanSounds, stalls) == 0x1c8);
static_assert(offsetof(IcemanSounds, snow) == 0x288 && offsetof(IcemanSounds, turn_heard) == 0x2d0);
struct IcemanPlayer {
    FadingPlayer slide, beam, beam_hit, shield, boost, brake;
    LoopPlayer turn, fall, stall;
    VoiceSlot ski;
    uint32_t padding_1c4[3];
    Vec beam_end, ski_at;
    float turning, turned;                                 // now and in the last step; below 0: to the left

    static IcemanPlayer* construct(IcemanPlayer*);
    static void update(IcemanPlayer*, const IcemanSounds*, float dt, const Vec* where, const Matrix* turn, const Vec* velocity, float speed);
};
static_assert(offsetof(IcemanPlayer, turn) == 0x138 && offsetof(IcemanPlayer, stall) == 0x190 && offsetof(IcemanPlayer, beam_end) == 0x1d0 && offsetof(IcemanPlayer, turning) == 0x1f0);
uint8_t read_slide_sounds(SoundReader<SlideSounds>*, zge::XmlDocument*, const char* prefix);
} // namespace xmn::world
