#pragma once
// Steps of scenes that deal with running effects.
#include "effects/definitions.h"
#include "world/scene_events.h"

namespace xmn::effects {
struct EnableEffectEvent : world::SceneEvent {
    static constexpr addr kPool = 0x8d87ec, kTable = 0x7ceb60;
    uint32_t effect, unknown_28;                           // effect: name; unknown_28: "node" of the file, which nobody reads
    uint8_t is_on, asks_scene;                             // asks_scene: the effect that the scene itself knows by this name

    static EnableEffectEvent* construct(EnableEffectEvent*, addr track, float frame, uint32_t name);
    static EnableEffectEvent* read(addr track, zge::XmlDocument*);
    static void fire(EnableEffectEvent*, addr scene);
};
struct KillEffectEvent : world::SceneEvent {
    static constexpr addr kPool = 0x8d8810, kTable = 0x7ceb70;
    uint32_t effect;
    uint8_t fades, asks_scene;                             // fades: it stops, and ends when all of its parts are over

    static KillEffectEvent* construct(KillEffectEvent*, addr track, float frame, uint32_t name);
    static KillEffectEvent* read(addr track, zge::XmlDocument*);
    static void fire(KillEffectEvent*, addr scene);
};
struct EffectMemoryEvent : world::SceneEvent {             // InitVFX: sets the size of two heaps while the file is read
    static constexpr addr kPool = 0x8d8834, kTable = 0x7ceb80;
    int32_t effect_bytes, draw_bytes;

    static EffectMemoryEvent* construct(EffectMemoryEvent*, addr track, float frame, uint32_t name);
    static EffectMemoryEvent* read(addr track, zge::XmlDocument*);
};
} // namespace xmn::effects
