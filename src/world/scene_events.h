#pragma once
// Steps of the scenes that directors play, which the files of the game name: cut scenes, sounds, colours of the picture, messages.
#include "world/view_fades.h"

namespace xmn::zge {
struct Director;
struct GraphicObject;
struct SceneObject;
} // namespace xmn::zge

namespace xmn::world {
template <class Event> Event* destroy_event(Event* e, uint32_t with_memory) {
    e->table = original::kSceneEventTable;
    if (with_memory & 1) give(guest::ref<Pool>(Event::kPool), e);
    return e;
}
struct IceShaderEvent : SceneEvent {                       // MaterialIceShaderInterpolate
    static constexpr addr kPool = 0x8d83b0, kTable = 0x7cde2c;
    float seconds, from, to;

    static IceShaderEvent* construct(IceShaderEvent*, addr track, float frame, uint32_t name, float seconds, float from, float to);
    static IceShaderEvent* read(addr track, zge::XmlDocument*);
};
struct FlushObjectivesEvent : SceneEvent {
    static constexpr addr kPool = 0x8d83d4, kTable = 0x7cded8;
    uint32_t now, unknown_28[2];                           // now: also the text that is on the screen

    static FlushObjectivesEvent* construct(FlushObjectivesEvent*, addr track, float frame, uint32_t name, uint32_t now);
    static FlushObjectivesEvent* read(addr track, zge::XmlDocument*);
    static void fire(FlushObjectivesEvent*, addr scene);
};
struct PlayCutSceneEvent : SceneEvent {
    static constexpr addr kPool = 0x8d83f8, kTable = 0x7cdf10;
    uint32_t scene;
    uint32_t shows_hero : 1, shows_figures : 1, bars : 1, is_last : 1, moves_camera : 1, stops_enemies : 1, keeps_effects : 1, unknown_bits : 25;
    float fade_out, fade_in;                               // seconds

    static PlayCutSceneEvent* construct(PlayCutSceneEvent*, addr track, float frame, uint32_t name, uint32_t scene, uint32_t shows_hero, uint32_t shows_figures,
        uint32_t bars, float fade_out, float fade_in, uint32_t is_last, uint32_t moves_camera, uint32_t stops_enemies, uint32_t keeps_effects);
    static PlayCutSceneEvent* read(addr track, zge::XmlDocument*);
    static void fire(PlayCutSceneEvent*, addr scene);
};
struct FadeCutSceneEvent : SceneEvent {
    static constexpr addr kPool = 0x8d841c, kTable = 0x7cdf20;
    float fade_out, fade_in;

    static FadeCutSceneEvent* construct(FadeCutSceneEvent*, addr track, float frame, uint32_t name, float fade_out, float fade_in);
    static FadeCutSceneEvent* read(addr track, zge::XmlDocument*);
    static void fire(FadeCutSceneEvent*, addr scene);
};
struct SetSoundEvent : SceneEvent {                        // changes a sound of the level that stands at a place
    static constexpr addr kPool = 0x8d8440, kTable = 0x7cdfcc;
    static constexpr uint8_t kSameState = 0xff;
    static constexpr uint16_t kSameVolume = 0xffff;
    static constexpr float kSame = 3.4028234663852886e38f;
    struct { uint32_t name; uint8_t kind, unknown_05[3]; } sound; // kind 1 (of the lowest 3 bits): none
    uint32_t source;                                       // whose place it takes
    float speed, distance;                                 // that let it begin
    uint16_t volume;
    uint8_t plays, once;

    static SetSoundEvent* construct(SetSoundEvent*, addr track, float frame, uint32_t name, uint32_t sound, uint16_t volume, uint8_t plays, uint32_t source, uint8_t once, float speed, float distance);
    static SetSoundEvent* destroy(SetSoundEvent*, uint32_t with_memory);
    static SetSoundEvent* read(addr track, zge::XmlDocument*);
    static void fire(SetSoundEvent*, addr scene);
};

// ---- colours of the picture. The names of these events themselves are lost.
struct ColorSettingEvent : SceneEvent {
    static constexpr addr kPool = 0x8d84d4, kTable = 0x7ce0bc;
    uint32_t setting;
    uint8_t kind, blend, unknown_2a[2];                    // kind: 0 to 2, blend: 0 to 5
    float blur;
    uint8_t color[4];                                      // red, green, blue, alpha

    static ColorSettingEvent* construct(ColorSettingEvent*, addr track, float frame, uint32_t name, uint32_t setting, uint8_t kind, uint8_t blend, float blur, const uint8_t* color);
    static ColorSettingEvent* read(addr track, zge::XmlDocument*);
    static void fire(ColorSettingEvent*, addr scene);
};
struct ColorInstruction {
    uint32_t has_second, name, first, second;              // settings
    float seconds, blend_seconds, random;
    uint32_t next;
    uint8_t pass, clears_depth, unknown_22[2];
};
struct ColorInstructionEvent : SceneEvent {
    static constexpr addr kPool = 0x8d84f8, kTable = 0x7ce0cc;
    ColorInstruction instruction;

    static ColorInstructionEvent* construct(ColorInstructionEvent*, addr track, float frame, uint32_t name, const ColorInstruction*);
    static ColorInstructionEvent* read(addr track, zge::XmlDocument*);
    static void fire(ColorInstructionEvent*, addr scene);
};
struct ExecuteColorEvent : SceneEvent {
    static constexpr addr kPool = 0x8d851c, kTable = 0x7ce0dc;
    uint32_t instruction;

    static ExecuteColorEvent* read(addr track, zge::XmlDocument*);
    static void fire(ExecuteColorEvent*, addr scene);
};
struct StopColorEvent : SceneEvent {
    static constexpr addr kPool = 0x8d8540, kTable = 0x7ce0ec;
    uint32_t instruction, setting;                         // setting: that it goes to
    float seconds;
    uint32_t next;

    static StopColorEvent* construct(StopColorEvent*, addr track, float frame, uint32_t name, uint32_t instruction, uint32_t setting, float seconds, uint32_t next);
    static StopColorEvent* read(addr track, zge::XmlDocument*);
    static void fire(StopColorEvent*, addr scene);
};
struct LockColorEvent : SceneEvent {                       // nothing changes until it is unlocked
    static constexpr addr kPool = 0x8d8564, kTable = 0x7ce0fc;
    uint32_t unlocks;

    static LockColorEvent* construct(LockColorEvent*, addr track, float frame, uint32_t name, uint32_t unlocks);
    static LockColorEvent* read(addr track, zge::XmlDocument*);
    static void fire(LockColorEvent*, addr scene);
};

struct SendMessageEvent : SceneEvent {                     // to the entity of its track
    static constexpr addr kPool = 0x8d8588, kTable = 0x7ce1ec;
    uint32_t message, data;

    static SendMessageEvent* construct(SendMessageEvent*, addr track, float frame, uint32_t name, uint32_t message, uint32_t data);
    static SendMessageEvent* read(addr track, zge::XmlDocument*);
    static void fire(SendMessageEvent*, addr scene);
};
struct SetEmitEvent : SceneEvent {                         // the event of the engine; here the sound of the entity follows
    static constexpr addr kPool = 0x8d85ac, kTable = 0x7ce230, kEngineTable = 0x7ce220;
    uint32_t on;
    static SetEmitEvent* construct(SetEmitEvent*, addr track, float frame, uint32_t name, uint32_t on); // as the engine's event
    static void set_emitters(SetEmitEvent*, zge::Director*); // what the engine's event does
    static SetEmitEvent* read(addr track, zge::XmlDocument*);
    static void fire(SetEmitEvent*, addr scene);
};
struct SetVisibleEvent : SceneEvent {
    static constexpr addr kPool = 0x8d85d0, kTable = 0x7ce264, kEngineTable = 0x7ce254;
    uint32_t on, part;                                     // part: of a model, 0: the whole object
    static SetVisibleEvent* construct(SetVisibleEvent*, addr track, float frame, uint32_t name, uint32_t on, uint32_t part);
    static void set_visibility(SetVisibleEvent*, zge::Director*); // what the engine's event does
    static SetVisibleEvent* read(addr track, zge::XmlDocument*);
    static void fire(SetVisibleEvent*, addr scene);
};
// The emitters of the object and of its children begin (1) or end to make particles. Always 1.
int set_emitters_of(zge::SceneObject*, uint32_t on);
int hide_part(zge::GraphicObject*, SetVisibleEvent*);        // a visit of the model; 0 when the part is found
static_assert(sizeof(IceShaderEvent) == 0x30 && sizeof(PlayCutSceneEvent) == 0x34 && sizeof(SetSoundEvent) == 0x3c && sizeof(ColorSettingEvent) == 0x34);
static_assert(sizeof(ColorInstruction) == 0x24 && offsetof(ColorInstruction, pass) == 0x20 && sizeof(StopColorEvent) == 0x34);
} // namespace xmn::world
