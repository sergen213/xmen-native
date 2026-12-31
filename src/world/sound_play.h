#pragma once
// How things play their sets of sounds: loops with a beginning and an end, ones that come and go slowly, and what flies past the player.
#include "world/sound_sets.h"
#include "world/sound_slot.h"
#include "zge/string.h"

namespace xmn::world {
struct LoopPlayer {
    VoiceSlot loops[2];
    uint8_t is_on, unknown_11[3];
    VoiceSlot start, ends[2];

    // start, ends: slots for those sounds; without one nobody hears of them again.
    static void update(LoopPlayer*, const SoundSet*, uint8_t on, const Vec* where, const Vec* velocity, uint8_t even_if_same, uint8_t with_ends,
        VoiceSlot* start, VoiceSlot* end, VoiceSlot* end_too, uint32_t choice, uint8_t with_loops, uint8_t once);
    static void play_loops(LoopPlayer*, const SoundSet*, uint8_t on, const Vec* where, const Vec* velocity, uint32_t choice, uint8_t once);
    static void move(LoopPlayer*, const SoundSet*, float dt, const Vec* where, const Vec* velocity);
};
static_assert(sizeof(LoopPlayer) == 0x2c && offsetof(LoopPlayer, start) == 0x14);
struct FadingPlayer : LoopPlayer {
    enum Flag : uint8_t { On = 1, WasOn = 2 };
    float time;                                            // since the change; right after it a part, not seconds
    uint8_t flags, unknown_31[3];

    static void update(FadingPlayer*, const FadingSoundSet*, float dt, const Vec* where, const Vec* velocity, float volume, uint8_t even_if_same, uint8_t with_ends, uint32_t choice, uint8_t with_loops);
};
static_assert(sizeof(FadingPlayer) == 0x34);
struct PassingPlayer : FadingPlayer {                      // of something that flies; "FlyingSound"
    enum Flag : uint8_t { Passes = 1, Flies = 2 };
    uint32_t material;                                     // that it hit last
    uint32_t unknown_38[2];
    Vec start;                                             // or where it was in the last step
    float distance;                                        // from there to the player
    uint32_t unknown_54[3];
    Vec heard_at;
    zge::Link link;                                        // with those that end by themselves
    Ptr<const PlacedSoundSet> set;
    uint8_t passing, unknown_7d[3];

    static void begin(PassingPlayer*, const PlacedSoundSet*, const Vec* where, const Vec* velocity);
    static void fly(PassingPlayer*, const PlacedSoundSet*, float dt, const Vec* where, uint8_t updates);
    static void end(PassingPlayer*, const PlacedSoundSet*, const Vec* where, const Vec* velocity, uint32_t material, uint8_t is_over, uint8_t sounds);
    static void note_start(PassingPlayer*, const PlacedSoundSet*, const Vec* where);
    static void play_passing(PassingPlayer*, const PlacedSoundSet*, const Vec* where, const Vec* velocity, uint8_t once);
    static void stop_passing(PassingPlayer*);
    static void move_start(PassingPlayer*, const PlacedSoundSet*, const Vec* where, const Vec* velocity);
};
static_assert(sizeof(PassingPlayer) == 0x80 && offsetof(PassingPlayer, start) == 0x40 && offsetof(PassingPlayer, link) == 0x70 && offsetof(PassingPlayer, passing) == 0x7c);
void create_ending_sounds();
void update_ending_sounds(float dt);

// ---- sounds of blows
struct Contact { Vec place, normal; };
void play_collision(float* since, const CollisionSounds*, const Vec* where, const Vec* velocity, float speed, uint32_t material);
void play_contact(float* since, const CollisionSounds*, const void* body, const Contact*, float speed, uint32_t usual_material, uint8_t on_nothing_too);
Cries* construct_cries(Cries*, const char* name, const char* kind);
void inherit_cries(Cries*, const Cries* from);
void take_cries(Cries*, const Cries* from);               // the cry if the other one has it, the limits in any case
void play_cry(const Cries*, float part, const Vec* where, const Vec* velocity); // part: of the health that is left
uint8_t read_cries(Cries*, zge::XmlDocument*, const char* prefix);

// ---- attributes. Their names begin with a prefix, "Weapon" for instance; without one with a small letter or a capital one, as given.
zge::String* prefixed(zge::String* to, const char* prefix, const char* name);
int read_sound(zge::XmlDocument*, const char* name, const char* otherwise, NamedSound* to, const char* prefix); // 1: found in a file
uint32_t read_sound_name(zge::XmlDocument*, const char* name, uint32_t otherwise, zge::String* text, const char* prefix);
uint8_t read_sound_flag(zge::XmlDocument*, const char* name, uint8_t otherwise, const char* prefix);
x87 read_sound_number(zge::XmlDocument*, const char* name, float otherwise, const char* prefix);
void read_sound_plainly(zge::XmlDocument*, const char* name, const char* otherwise, NamedSound* to);
uint8_t read_mobile_sounds(MobileSoundSet*, zge::XmlDocument*, const char* prefix);
void inherit_mobile_sounds(MobileSoundSet*, const MobileSoundSet* from);
struct ProjectileSounds : WeaponSoundSet { PlacedSoundSet flies; SoundSet moves; };
uint8_t read_projectile_sounds(ProjectileSounds*, zge::XmlDocument*, const char* prefix);
} // namespace xmn::world
