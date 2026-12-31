#pragma once
// The sounds that a level or a definition gives to a thing, an enemy or a weapon, and their readers.
#include "world/base.h"
#include <array>

namespace xmn::zge { struct XmlDocument; }

namespace xmn::world {
struct SoundName {                                         // Sound::Ref
    enum Kind : uint8_t { None = 1, KindMask = 7, InSlot = 8 };
    uint32_t value;
    uint8_t kind, unknown_05[3];
    bool is_set() const;                                   // names a sound
};
struct SoundSet {
    addr table;
    SoundName goes_on, goes_on_too, starts, ends, ends_too; // AmbienceSound, Ambience2Sound, ActivateSound, DeactivateSound, Deactivate2Sound
    static void destruct(SoundSet*);
    static SoundSet* destroy(SoundSet*, uint32_t with_memory);
    static uint8_t read(SoundSet*, const zge::XmlDocument*, const char* prefix);
    static void inherit(SoundSet*, const SoundSet* from);  // what it does not have itself
    static void take(SoundSet*, const SoundSet* from);     // all that the other one has
    static int has_starts(const SoundSet*);
    static int has_ends(const SoundSet*);
    static int has_ends_too(const SoundSet*);
};
static_assert(sizeof(SoundSet) == 0x2c);
int goes_on(const SoundSet*);
struct FadingSoundSet : SoundSet {
    float fades_in, fades_out;                             // seconds
    static FadingSoundSet* construct(FadingSoundSet*, const char* name, const char* kind);
    static uint8_t read(FadingSoundSet*, const zge::XmlDocument*, const char* prefix);
};
struct PlacedSoundSet : FadingSoundSet {
    enum Flag : uint8_t { AtClosestPoint = 1, StartsAtClosestPoint = 2, OneShot = 4, StartsAttached = 8, EndsOneShot = 0x10, UsedFlags = 0x1f };
    float pan_width, trigger_distance, pitch;
    uint8_t flags, unknown_41[3];
    void set_defaults();
    static uint8_t read(PlacedSoundSet*, const zge::XmlDocument*, const char* prefix);
    static void inherit(PlacedSoundSet*, const PlacedSoundSet* from);
    static void take(PlacedSoundSet*, const PlacedSoundSet* from);
};
static_assert(sizeof(PlacedSoundSet) == 0x44);
struct WeaponSoundSet : SoundSet {
    SoundName empty;
    float gate_time;                                       // least time between two shots that are heard
    static WeaponSoundSet* construct(WeaponSoundSet*, const char* name, const char* kind);
    static void destruct(WeaponSoundSet*);
    static uint8_t read(WeaponSoundSet*, const zge::XmlDocument*, const char* prefix);
    static void inherit(WeaponSoundSet*, const WeaponSoundSet* from);
    static void take(WeaponSoundSet*, const WeaponSoundSet* from);
};
static_assert(sizeof(WeaponSoundSet) == 0x38);
struct CollisionSounds {
    addr table;
    SoundName sound;
    float gate_time, silent_speed, loud_speed;
    static uint8_t read(CollisionSounds*, const zge::XmlDocument*, const char* prefix);
    static void inherit(CollisionSounds*, const CollisionSounds* from);
    static void take(CollisionSounds*, const CollisionSounds* from);
    static CollisionSounds* destroy(CollisionSounds*, uint32_t with_memory);
};
struct Cries { addr table; SoundName damaged; float limits[2]; }; // limits: of the health that is left; one cry below each
Cries* destroy_cries(Cries*, uint32_t with_memory);
struct AISoundSet : SoundSet {
    CollisionSounds collisions;                            // 2c
    Cries cries;                                           // 44
    static AISoundSet* construct(AISoundSet*, const char* name, const char* kind);
    static void destruct(AISoundSet*);
    static uint8_t read(AISoundSet*, const zge::XmlDocument*, const char* prefix);
    static void inherit(AISoundSet*, const AISoundSet* from);
    static void take(AISoundSet*, const AISoundSet* from);
};
static_assert(sizeof(AISoundSet) == 0x58);
struct MobileSoundSet : SoundSet {
    Cries cries;
    SoundSet seeks;                                        // 40
    PlacedSoundSet near;                                   // 6c
    static MobileSoundSet* construct(MobileSoundSet*, const char* name, const char* kind);
    static void destruct(MobileSoundSet*);
    static void take(MobileSoundSet*, const MobileSoundSet* from);
};
// What reads such a set from the XML of a mobile; it goes with the set.
struct MobileSoundReader {
    addr table;
    MobileSoundSet set;
    static MobileSoundReader* destroy(MobileSoundReader*, uint32_t with_memory);
};
static_assert(offsetof(MobileSoundSet, near) == 0x6c && sizeof(MobileSoundSet) == 0xb0);

struct BamfSounds : FadingSoundSet {                      // of a teleport
    SoundName sound;                                       // 34
    static void take(BamfSounds*, const BamfSounds* from);
    static void inherit(BamfSounds*, const BamfSounds* from);
};
static_assert(offsetof(BamfSounds, sound) == 0x34);

// A set together with the table by which the loader reads it.
template <class Set> struct SoundReader { addr table; Set set; };
using ProjectileSoundReader = SoundReader<PlacedSoundSet>;
ProjectileSoundReader* construct_projectile_reader(ProjectileSoundReader*, const char* name, const char* kind);

// While it is open the loader hands the elements with a name to these readers.
struct SoundScope {
    addr table;
    uint32_t name, unknown_08[2];
    uint8_t is_open, unknown_11[3];
    addr one;
    Ptr<addr> readers;
    uint32_t count, prefix;
    static SoundScope* construct(SoundScope*, addr reader, uint32_t name, uint32_t opens, uint32_t prefix);
    static uint8_t element(SoundScope*, const zge::XmlDocument*, uint32_t, uint32_t);
};
struct BoneScope { addr table; uint32_t unknown_04[4]; addr definition; };
uint8_t read_enabled_bone(BoneScope*, const zge::XmlDocument*, uint32_t, uint32_t); // <Bone name="…"/> of an enemy
} // namespace xmn::world
