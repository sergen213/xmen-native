#pragma once
// Events of scenes that the missions of the campaign do not have: the looks of figures, pads that shake, heroes set back, ropes cut, the camera that
// follows curves of its own.
#include "heroes/character_effects.h"
#include "heroes/scene_files.h"
#include "world/scene_events.h"
#include "zge/containers.h"

namespace xmn::heroes {
struct ShaderCopyEvent : SceneEvent {              // XMenShaderCopy: the look of one figure for another
    uint32_t object_from, material_from, material_to; // 24: names
    void fire(SceneInstance*);
};
struct OpacityEvent : SceneEvent {                 // XMenIceShaderSet
    float opacity;                                 // 24: 0 to 1
    void fire(SceneInstance*);
};
struct VibrateEvent : SceneEvent {                 // XMenVibrate: the first pad
    float left, right, seconds;                    // 24: strengths 0 to 1
    void fire(SceneInstance*);
};
struct RespawnEvent : SceneEvent {                 // XMenRespawn
    uint32_t point, text;                          // 24: names of the place and of what the screen says
    uint32_t heals;                                // 2c
    void fire(SceneInstance*);
};
struct CutPointEvent : SceneEvent {                // XMenRemovePointMass: a point of a curtain goes, with what hangs on it
    uint32_t point;                                // 24
    void fire(SceneInstance*);
};
struct CutLinkEvent : SceneEvent {                 // XMenRemoveLengthConstraint
    uint32_t point, other;                         // 24
    void fire(SceneInstance*);
};
struct FollowSplineEvent : SceneEvent {            // XMenFollowInternalSpline
    float speed, offset;                           // 24
    void fire(SceneInstance*);
};
struct SplineFollower {                            // moves an object along the curve of its scene
    uint32_t table;
    zge::Link link;                                // in the procedures of the scene
    float start;                                   // 0c: frame
    uint32_t node;                                 // 10: what moves; 0: nothing
    port::addr curve;                              // 14
    float speed, offset;                           // 18

    static SplineFollower* destroy(SplineFollower*, uint32_t with_memory);
    static int update(SplineFollower*, uint32_t, float frame); // 0: it is done
};
static_assert(sizeof(SplineFollower) == 0x20 && offsetof(ShaderCopyEvent, material_to) == 0x2c && offsetof(RespawnEvent, heals) == 0x2c);
void fade_opacity(world::IceShaderEvent*, SceneInstance*);  // MaterialIceShaderInterpolate fires

ShaderCopyEvent* make_shader_copy(const SceneTrack* t, uint32_t node);
OpacityEvent* make_opacity(const SceneTrack* t, uint32_t node);
VibrateEvent* make_vibrate(const SceneTrack* t, uint32_t node);
RespawnEvent* make_respawn(const SceneTrack* t, uint32_t node);
CutPointEvent* make_cut_point(const SceneTrack* t, uint32_t node);
CutLinkEvent* make_cut_link(const SceneTrack* t, uint32_t node);
FollowSplineEvent* make_follow_spline(const SceneTrack* t, uint32_t node);
} // namespace xmn::heroes
