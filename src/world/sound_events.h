#pragma once
// Steps of scenes that give sounds to things of a level, switch them, let somebody speak and choose the music.
#include "world/scene_events.h"
#include "world/sound_play.h"
#include "world/sound_props.h"

namespace xmn::world {
struct Entity;
struct SoundPart { VoiceSlot loops[2]; uint8_t is_on, unknown_11[3]; Ptr<SoundSet> set; }; // of an entity: a LoopPlayer without starts and ends

struct SoundSwitchEvent : SceneEvent {
    enum Flag : uint8_t { On = 1, Switches = 2, EvenIfSame = 4, ForAll = 8 }; // ForAll: `target` is a kind of thing, not an entity
    zge::Link link;                                        // in one of three lists
    uint32_t target;
    uint8_t flags, unknown_31[3];

    static SoundSwitchEvent* construct(SoundSwitchEvent*, addr track, float frame, uint32_t name);
    static void destruct(SoundSwitchEvent*);
    static void set_target(SoundSwitchEvent*, uint32_t target, uint8_t for_all);
    static uint8_t read_switch(SoundSwitchEvent*, zge::XmlDocument*);
    static void fire(SoundSwitchEvent*, addr scene);
    int give_to(void* entity) { return port::virtual_call<int>(this, 4, entity); }
};
static_assert(sizeof(SoundSwitchEvent) == 0x34 && offsetof(SoundSwitchEvent, link) == 0x24);
void create_event_sounds();
SoundSwitchEvent* find_switch(const zge::Link* list, uint32_t target);
// To an entity that comes later: the sounds of its kind. `event` 0: looks for it.
int give_sounds_of_figure(Entity*, SoundSwitchEvent* event);
int give_sounds_of_emitter(Entity*, SoundSwitchEvent* event);
int give_sounds_of_light(Entity*, SoundSwitchEvent* event);
struct SoundVisit { Ptr<SoundSwitchEvent> event; uint32_t target, found; };
int give_sounds_of_kind(Entity*, SoundVisit*);

struct AnimObjSoundEvent : SoundSwitchEvent {
    static constexpr addr kPool = 0x8d8618;
    SoundSet set;
    uint32_t part;                                         // of the figure
    static AnimObjSoundEvent* construct(AnimObjSoundEvent*, addr track, float frame, uint32_t name, const char* kind);
    static void destruct(AnimObjSoundEvent*);
    static AnimObjSoundEvent* read(addr track, zge::XmlDocument*);
    static void give(AnimObjSoundEvent*, SoundPart*, void* entity);
    static void give_to_hero(AnimObjSoundEvent*, SoundSet*, LoopPlayer*, void* entity);
    static int accept(AnimObjSoundEvent*, void* entity);
};
struct CollidableSoundEvent : AnimObjSoundEvent {
    static constexpr addr kPool = 0x8d863c;
    CollisionSounds collisions;
    static CollidableSoundEvent* construct(CollidableSoundEvent*, addr track, float frame, uint32_t name, const char* kind);
    static void destruct(CollidableSoundEvent*);
    static CollidableSoundEvent* read(addr track, zge::XmlDocument*);
    static int accept(CollidableSoundEvent*, void* entity);
};
struct DestructibleSoundEvent : CollidableSoundEvent {
    static constexpr addr kPool = 0x8d8660;
    Cries cries;
    static DestructibleSoundEvent* construct(DestructibleSoundEvent*, addr track, float frame, uint32_t name, const char* kind);
    static void destruct(DestructibleSoundEvent*);
    static DestructibleSoundEvent* read(addr track, zge::XmlDocument*);
    static void give(DestructibleSoundEvent*, void* destructible, void* entity);
    static int accept(DestructibleSoundEvent*, void* entity);
};
struct TurretSoundEvent : DestructibleSoundEvent {
    static constexpr addr kPool = 0x8d8684;
    ProjectileSounds turret;
    static TurretSoundEvent* construct(TurretSoundEvent*, addr track, float frame, uint32_t name, const char* kind); // forgets the name
    static void destruct(TurretSoundEvent*);
    static TurretSoundEvent* read(addr track, zge::XmlDocument*);
    static void give(TurretSoundEvent*, void* turret, void* entity);
    static int accept(TurretSoundEvent*, void* entity);
};
struct ClothSoundEvent : AnimObjSoundEvent {
    static constexpr addr kPool = 0x8d86cc;
    Cries cries;
    CollisionSounds collisions;
    static ClothSoundEvent* construct(ClothSoundEvent*, addr track, float frame, uint32_t name, const char* kind);
    static void destruct(ClothSoundEvent*);
    static ClothSoundEvent* read(addr track, zge::XmlDocument*);
    static void give(ClothSoundEvent*, void* curtain, void* entity);
    static int accept(ClothSoundEvent*, void* entity);
};
static_assert(offsetof(AnimObjSoundEvent, part) == 0x60 && offsetof(CollidableSoundEvent, collisions) == 0x64 && offsetof(DestructibleSoundEvent, cries) == 0x7c);
static_assert(offsetof(TurretSoundEvent, turret) == 0x90 && offsetof(ClothSoundEvent, cries) == 0x64 && offsetof(ClothSoundEvent, collisions) == 0x78);
ProjectileSounds* construct_projectile_sounds(ProjectileSounds*, const char* name, const char* kind);
void destruct_projectile_sounds(ProjectileSounds*);

struct TriggerSoundEvent : SoundSwitchEvent {
    static constexpr addr kPool = 0x8d8738;
    NamedSound sound;
    static void destruct(TriggerSoundEvent*);
    static TriggerSoundEvent* read(addr track, zge::XmlDocument*);
    static int accept(TriggerSoundEvent*, void* entity);
};
struct SpeakEvent : SoundSwitchEvent {
    static constexpr addr kPool = 0x8d875c;
    uint32_t sound;
    uint8_t goes_on, unknown_39[3];                        // after the cut scene
    static void destruct(SpeakEvent*);
    static SpeakEvent* read(addr track, zge::XmlDocument*);
    static int accept(SpeakEvent*, void* entity);
};
struct PropSoundEvent : SceneEvent {
    static constexpr addr kPool = 0x8d86f0, kTable = 0x7ce3cc;
    enum Flag : uint8_t { On = 1, Switches = 2 };
    NamedSound sound;
    Ptr<Source> source;
    uint32_t prop;                                         // 0: found already, or there is none
    uint8_t flags, unknown_35[3];
    static PropSoundEvent* construct(PropSoundEvent*, addr track, float frame, uint32_t name);
    static void destruct(PropSoundEvent*);
    static PropSoundEvent* read(addr track, zge::XmlDocument*);
    static void fire(PropSoundEvent*, addr scene);
};
struct SoundDefaults { float fade_in, fade_out, plays, rests, plays_at_least, lasts; }; // of music
struct SoundDefaultsEvent : SceneEvent {                   // takes effect while the file is read, and again when it fires
    static constexpr addr kPool = 0x8d8714, kTable = 0x7ce424;
    float doppler, distance, pan_side, pan_front;
    float fade_in, fade_out, lasts, rests, plays, plays_at_least;
    uint16_t given;                                        // a bit for each that the file has
    uint16_t padding_4e;
    static SoundDefaultsEvent* construct(SoundDefaultsEvent*, addr track, float frame, uint32_t name);
    static SoundDefaultsEvent* read(addr track, zge::XmlDocument*);
    static void fire(SoundDefaultsEvent*, addr scene);
};
struct MusicEvent : SceneEvent {
    static constexpr addr kPool = 0x8d8780, kTable = 0x7ce434;
    enum Flag : uint8_t { Plays = 1, FadeIn = 2, FadeOut = 4, Lasts = 8, Rests = 0x10, PlaysFor = 0x20, AtLeast = 0x40 };
    float fade_in, fade_out, lasts, rests, plays, plays_at_least, priority;
    NamedSound sound;
    uint32_t music;
    uint8_t flags, unknown_4d[3];
    static MusicEvent* construct(MusicEvent*, addr track, float frame, uint32_t name);
    static void destruct(MusicEvent*);
    static MusicEvent* read(addr track, zge::XmlDocument*);
    static void fire(MusicEvent*, addr scene);
};
static_assert(offsetof(SoundDefaultsEvent, given) == 0x4c && offsetof(MusicEvent, sound) == 0x40 && offsetof(MusicEvent, flags) == 0x4c);
struct StopStreamsEvent : SceneEvent {
    static constexpr addr kPool = 0x8d87a4, kTable = 0x7ce414;
    static StopStreamsEvent* construct(StopStreamsEvent*, addr track, float frame, uint32_t name);
    static StopStreamsEvent* read(addr track, zge::XmlDocument*);
    static void fire(StopStreamsEvent*, addr scene);
};
struct StealthEvent : SceneEvent {
    static constexpr addr kPool = 0x8d87c8, kTable = 0x7ce630;
    float seconds, goal;
    static StealthEvent* construct(StealthEvent*, addr track, float frame, uint32_t name, float goal, float seconds);
    static StealthEvent* read(addr track, zge::XmlDocument*);
    static void fire(StealthEvent*, addr scene);
};
// XMenSoundFireRaptorSpawn: the sounds of a destructible that fire raptors come out of. The cries come first, the switch of the sounds behind them.
struct FireRaptorSpawnEvent {
    static constexpr addr kPool = 0x8d86a8;
    Cries cries;
    AnimObjSoundEvent event;                               // +14
    static FireRaptorSpawnEvent* read(addr track, zge::XmlDocument*);
    static FireRaptorSpawnEvent* destroy(FireRaptorSpawnEvent*, uint32_t with_memory);
    static int accept(AnimObjSoundEvent*, void* entity);   // called with its part at +14
};
static_assert(offsetof(FireRaptorSpawnEvent, event) == 0x14);
} // namespace xmn::world
