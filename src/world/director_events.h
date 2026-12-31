#pragma once
// The steps of the scripts of directors: what happens to the object of their track at a frame of a cut scene or an animation of the
// level. A reader makes each one from its element of the file, fire() runs it, and some leave a procedure that goes on for a while.
#include "world/view_fades.h"
#include "zge/director.h"
#include "zge/math.h"

namespace xmn::zge {
struct Camera;
struct Emitter;
struct GraphicObject;
}

namespace xmn::world {
zge::SceneObject* object_of(const SceneEvent*, const zge::Director*); // the object of the event's track, or 0
struct LoopEvent : SceneEvent {                            // SetLoop: whether the animation that runs begins again
    static constexpr addr kPool = 0x4ab0cdc, kTable = 0x7fc180;
    uint32_t loops;

    static LoopEvent* read(addr track, zge::XmlDocument*);
    static void fire(LoopEvent*, zge::Director*);
};
struct MaterialVisibilityEvent : SceneEvent {              // SetMaterialVisibility: of one material of the model
    static constexpr addr kPool = 0x4ab0d00, kTable = 0x7fc190;
    uint32_t visible, material;

    static MaterialVisibilityEvent* read(addr track, zge::XmlDocument*);
    static void fire(MaterialVisibilityEvent*, zge::Director*);
};
struct SwapTextureEvent : SceneEvent {                     // of one pass of one material of the model
    static constexpr addr kPool = 0x4ab0e20, kTable = 0x7fc1ac;
    uint32_t material, new_texture, pass;

    static SwapTextureEvent* read(addr track, zge::XmlDocument*);
    static void fire(SwapTextureEvent*, zge::Director*);
};
struct RenderLayerEvent : SceneEvent {                     // SetRenderLayer
    static constexpr addr kPool = 0x4ab0d48, kTable = 0x7fc220;
    enum Layer : uint32_t { Normal = 0, PostShadow = 2, Gui = 3, OneTexture = 4 }; // OneTexture: the pass of the materials; the text of its name is lost
    uint32_t layer;

    static RenderLayerEvent* construct(RenderLayerEvent*, addr track, float frame, uint32_t name, uint32_t layer_name);
    static RenderLayerEvent* read(addr track, zge::XmlDocument*);
    static void fire(RenderLayerEvent*, zge::Director*);
};
struct BillboardModeEvent : SceneEvent {                   // SetBillboardMode; never fired in the missions
    static constexpr addr kPool = 0x4ab0a9c, kTable = 0x7fc238;
    enum Mode : uint32_t { None = 0, Normal = 1, AroundY = 2 };
    uint32_t mode;

    static BillboardModeEvent* construct(BillboardModeEvent*, addr track, float frame, uint32_t name, uint32_t mode_name);
    static BillboardModeEvent* read(addr track, zge::XmlDocument*);
    static void fire(BillboardModeEvent*, zge::Director*);
};
struct PriorityEvent : SceneEvent {                        // SetPriority; never fired in the missions
    static constexpr addr kPool = 0x4ab0d24, kTable = 0x7fc250;
    int32_t priority;

    static PriorityEvent* read(addr track, zge::XmlDocument*);
    static void fire(PriorityEvent*, zge::Director*);
};
struct DeleteObjectEvent : SceneEvent {
    static constexpr addr kPool = 0x4ab09c4, kTable = 0x7fc26c;
    uint32_t from_all_directors, director;                 // director: from all that run the script of this name

    static DeleteObjectEvent* read(addr track, zge::XmlDocument*);
    static void fire(DeleteObjectEvent*, zge::Director*);
    static int drop_from_director(zge::TreeNode* tracker, zge::SceneObject*);       // for every director
    static int drop_from_named_director(zge::TreeNode* tracker, zge::SceneObject*); // for those of the script kept by fire()
};
struct EmitRateEvent : SceneEvent {                        // SetEmitterRate: particles a second
    static constexpr addr kPool = 0x4ab0b98, kTable = 0x7fc294;
    float rate;

    static EmitRateEvent* read(addr track, zge::XmlDocument*);
    static void fire(EmitRateEvent*, zge::Director*);
    static int set_rate_of_emitters(zge::SceneObject*, const float* rate); // of the object and its children; always 1
};
// The next four and the colour below set one value of the kind of the emitters that the object is or carries; no mission does it.
struct EmitRateVarEvent : SceneEvent {                     // SetEmitterRateVar, of the object and its children
    static constexpr addr kPool = 0x4ab0bbc, kTable = 0x7fc2ac;
    float variation;

    static EmitRateVarEvent* read(addr track, zge::XmlDocument*);
    static void fire(EmitRateVarEvent*, zge::Director*);
    static int set_variation_of_emitters(zge::SceneObject*, const float* variation); // always 1
};
struct EmitSpeedEvent : SceneEvent {                       // SetEmitterInitialSpeed, of the object itself
    static constexpr addr kPool = 0x4ab0c28, kTable = 0x7fc2ec;
    float speed;

    static EmitSpeedEvent* read(addr track, zge::XmlDocument*);
    static void fire(EmitSpeedEvent*, zge::Director*);
};
struct EmitSizeEvent : SceneEvent {                        // SetEmitterInitialSize
    static constexpr addr kPool = 0x4ab0c04, kTable = 0x7fc304;
    float size;

    static EmitSizeEvent* read(addr track, zge::XmlDocument*);
    static void fire(EmitSizeEvent*, zge::Director*);
};
struct EmitEndSizeEvent : SceneEvent {                     // SetEmitterEndSize
    static constexpr addr kPool = 0x4ab0be0, kTable = 0x7fc31c;
    float size;

    static EmitEndSizeEvent* read(addr track, zge::XmlDocument*);
    static void fire(EmitEndSizeEvent*, zge::Director*);
};
struct EmitColorEvent : SceneEvent {                       // SetEmitterColor: one of the colours over the life of a particle
    static constexpr addr kPool = 0x4ab0b50, kTable = 0x7fc2c4, kIndex = 0x4aaf694; // kIndex: for the visitor
    uint8_t color[4];
    uint32_t index;

    static EmitColorEvent* read(addr track, zge::XmlDocument*);
    static void fire(EmitColorEvent*, zge::Director*);
    static int set_color_of_emitters(zge::SceneObject*, const uint32_t* color); // of the object and its children; always 1
};
struct GammaEvent : SceneEvent {                           // SetGamma: of the whole picture, at once
    static constexpr addr kPool = 0x4ab0e44, kTable = 0x7fc1e0;
    float brightness, contrast, gamma;

    static GammaEvent* read(addr track, zge::XmlDocument*);
    static void fire(GammaEvent*, zge::Director*);
};
struct CollisionEvent : SceneEvent {                       // SetCollision
    static constexpr addr kPool = 0x4ab0ae4, kTable = 0x7fc32c;
    uint32_t collides;

    static CollisionEvent* read(addr track, zge::XmlDocument*);
    static void fire(CollisionEvent*, zge::Director*);
};
struct PlayAnimEvent : SceneEvent {
    static constexpr addr kPool = 0x4ab0a78, kTable = 0x7fc364;
    uint32_t animation, plays_all;                         // plays_all: the script lasts until the animation is over

    static PlayAnimEvent* read(addr track, zge::XmlDocument*);
    static void fire(PlayAnimEvent*, zge::Director*);
    static void undo(PlayAnimEvent*, zge::Director*);      // puts the object into the last pose
};
struct StopAnimEvent : SceneEvent {                        // never fired in the missions
    static constexpr addr kPool = 0x4ab0db4, kTable = 0x7fc388;
    uint32_t unknown_24;

    static StopAnimEvent* read(addr track, zge::XmlDocument*);
    static void fire(StopAnimEvent*, zge::Director*);
};
struct StopDirectorEvent : SceneEvent {                    // ends the directors that move the object
    static constexpr addr kPool = 0x4ab0dd8, kTable = 0x7fc398;
    uint32_t script, all_objects;

    static StopDirectorEvent* read(addr track, zge::XmlDocument*);
    static void fire(StopDirectorEvent*, zge::Director*);
};
struct FrameChangeEvent : SceneEvent {                     // never fired in the missions
    static constexpr addr kPool = 0x4ab0a0c, kTable = 0x7fc3bc;
    int32_t number;                                        // of the level of detail

    static FrameChangeEvent* read(addr track, zge::XmlDocument*);
    static void fire(FrameChangeEvent*, zge::Director*);
};
struct AlphaBlendProcedure : zge::RunningAction {          // fades one part of the model; its step is slot 1 of the table
    static constexpr addr kPool = 0x4ab0880, kTable = 0x7fc3d4;
    float begins;                                          // seconds
    Ptr<zge::SceneObject> object;
    float duration, from, to;
    uint32_t part;                                         // 0: the whole model; else the number that its geometry has
    uint8_t part_opacity, unknown_25[3];                   // part_opacity: nothing sets it, so a part gets what the pool left there

    static int step(AlphaBlendProcedure*, zge::Director*, float time); // 0 when it is over
    static int set_opacity_of_part(zge::GraphicObject*, AlphaBlendProcedure*); // a visitor; 0 once the part is found
};
struct AlphaBlendEvent : SceneEvent {
    static constexpr addr kPool = 0x4ab0910, kTable = 0x7fc3e0;
    float from, to, duration;
    uint32_t part;

    static AlphaBlendEvent* read(addr track, zge::XmlDocument*);
    static void fire(AlphaBlendEvent*, zge::Director*);
};
struct ImpulseEvent : SceneEvent {                         // pushes the bodies around a place of the object away from it
    static constexpr addr kPool = 0x4ab0a30, kTable = 0x7fc408;
    uint32_t unknown_24[3];
    zge::Vector offset;                                    // +30, in the object or its part; w is not set
    float radius;
    uint32_t part;                                         // bone of a model; 0: its first part
    float strength;                                        // at the middle; it falls with the square of the distance to the radius
    uint32_t unknown_4c;

    static ImpulseEvent* construct(ImpulseEvent*, addr track, float frame, uint32_t name, const zge::Vector* offset, uint32_t part, float radius, float strength);
    static ImpulseEvent* read(addr track, zge::XmlDocument*);
    static void fire(ImpulseEvent*, zge::Director*);
};
struct AttachObjectEvent : SceneEvent {                    // joins another object to the object of the track, or takes it off
    static constexpr addr kPool = 0x4ab097c, kTable = 0x7fc42c;
    Ptr<zge::ScriptObject> attached;                       // found by the loader from attached_name
    uint32_t attached_name, part, attaches;
    uint32_t unknown_34[3];
    zge::Vector offset;                                    // +40, w is not set
    zge::Quaternion turn;                                  // +50

    static AttachObjectEvent* construct(AttachObjectEvent*, addr track, float frame, uint32_t name, const zge::Vector* offset, const zge::Quaternion* turn, uint32_t attached_name, uint32_t part, uint32_t attaches);
    static AttachObjectEvent* read(addr track, zge::XmlDocument*);
    static void fire(AttachObjectEvent*, zge::Director*);
};
struct MoveObjectEvent : SceneEvent {                      // towards another object; never fired in the missions
    static constexpr addr kPool = 0x4ab0a54, kTable = 0x7fc480;
    float duration;
    Ptr<zge::ScriptObject> target;                         // found by the loader from target_name
    uint32_t target_name;
    zge::Vector offset;                                    // +30, w is not set
    zge::Quaternion turn;                                  // +40
    uint32_t ignores_target_turn;
    uint32_t unknown_54[3];

    static MoveObjectEvent* construct(MoveObjectEvent*, addr track, float frame, uint32_t name, const zge::Vector* offset, const zge::Quaternion* turn, uint32_t target_name, float duration, uint32_t ignores_target_turn);
    static MoveObjectEvent* read(addr track, zge::XmlDocument*);
    static void fire(MoveObjectEvent*, zge::Director*);
};
struct MoveObjectProcedure : zge::RunningAction {          // carries an object to another one over some time
    static constexpr addr kPool = 0x4ab08a4, kTable = 0x7fc474;
    float begins;                                          // seconds
    Ptr<zge::SceneObject> object;
    float duration;
    uint32_t unknown_18[2];
    zge::Vector from, to;                                  // +20; w is not set
    zge::Quaternion from_turn, to_turn;                    // +40
    uint32_t ignores_target_turn;

    static MoveObjectProcedure* construct(MoveObjectProcedure*, zge::SceneObject*, float begins, const zge::Vector* offset, zge::SceneObject* target, float duration,
                                          const zge::Quaternion* turn, uint32_t ignores_target_turn);
    static int step(MoveObjectProcedure*, zge::Director*, float time); // 0 when it is over
};
struct FogProcedure : zge::RunningAction {                 // changes the fog of a camera over some time
    static constexpr addr kPool = 0x4ab1308, kTable = 0x7fc4bc;
    uint32_t unknown_0c, unknown_10;                       // unknown_10: 0 from the start
    Ptr<zge::Camera> camera;
    float begins, ends;                                    // seconds
    float near_from, near_to, far_from, far_to;            // near_to, far_to -1: they stay
    float colour_from[4], colour_to[4];                    // red, green, blue, alpha from 0 to 1
    uint32_t has_colour, has_alpha;
    uint32_t unknown_58[2];

    static FogProcedure* construct(FogProcedure*, zge::Camera*, float frame, float duration, float near_to, float far_to, uint32_t colour_to, float far_from, uint32_t colour_from, uint32_t has_colour, uint32_t has_alpha, float near_from);
    static int step(FogProcedure*, zge::Director*, float time); // 0 when it is over
};
struct FogEvent : SceneEvent {                             // SetFogParams
    static constexpr addr kPool = 0x4ab0c4c, kTable = 0x7fc4c8;
    float duration;
    float near, far;                                       // -1: they stay
    uint8_t colour[4];                                     // red, green, blue, alpha; filled from the camera where the file has none
    uint32_t has_colour, has_alpha;
    uint32_t reverts;                                      // back to the fog that the camera kept

    static FogEvent* read(addr track, zge::XmlDocument*);
    static void fire(FogEvent*, zge::Director*);
};
struct ShadowEvent : SceneEvent {                          // SetShadow: whether the model throws one
    static constexpr addr kPool = 0x4ab0d6c, kTable = 0x7fc57c;
    uint32_t throws, part;                                 // part: any other than 0 does it only for models

    static ShadowEvent* read(addr track, zge::XmlDocument*);
    static void fire(ShadowEvent*, zge::Director*);
};
struct CallDirectorEvent : SceneEvent {                    // starts another script as a child of this director
    static constexpr addr kPool = 0x4ab09a0, kTable = 0x7fc58c;
    uint32_t script, library;                              // library 0: the one of the calling script
    uint32_t track_of_call;                                // the file has "track"; it is read and 0 is kept

    static CallDirectorEvent* read(addr track, zge::XmlDocument*);
    static void fire(CallDirectorEvent*, zge::Director*);
};
struct AnimPositionEvent : SceneEvent {                    // puts the object where a bone of an animation starts
    static constexpr addr kPool = 0x4ab0958, kTable = 0x7fc5a4;
    uint32_t animation, stream;                            // stream: the number of the bone

    static AnimPositionEvent* read(addr track, zge::XmlDocument*);
    static void fire(AnimPositionEvent*, zge::Director*);
};
struct VisibilityBoxEvent : SceneEvent {                   // EnableVisBox: opens or closes a room of the level
    static constexpr addr kPool = 0x4ab09e8, kTable = 0x7fc5bc;
    uint32_t region, visible, open;                        // visible from "visibility", open from "state"

    static VisibilityBoxEvent* read(addr track, zge::XmlDocument*);
    static void fire(VisibilityBoxEvent*, zge::Director*);
};
void* construct_nothing(void* object);                     // a constructor without anything to do; gives the object back
// The function of a director's table (slot SpawnEffect) that makes an effect for one of its script's objects; its source and flags count
// for nothing.
addr spawn_effect_of_director(zge::Director*, uint32_t name, zge::SceneObject* source, uint32_t instance, uint32_t flags, const char* entity);

static_assert(sizeof(LoopEvent) == 0x28 && sizeof(MaterialVisibilityEvent) == 0x2c && sizeof(SwapTextureEvent) == 0x30 && sizeof(RenderLayerEvent) == 0x28);
static_assert(sizeof(BillboardModeEvent) == 0x28 && sizeof(PriorityEvent) == 0x28 && sizeof(DeleteObjectEvent) == 0x2c && sizeof(EmitRateEvent) == 0x28);
static_assert(sizeof(CollisionEvent) == 0x28 && sizeof(PlayAnimEvent) == 0x2c && sizeof(StopAnimEvent) == 0x28 && sizeof(StopDirectorEvent) == 0x2c);
static_assert(sizeof(EmitRateVarEvent) == 0x28 && sizeof(EmitColorEvent) == 0x2c && sizeof(GammaEvent) == 0x30);
static_assert(sizeof(FrameChangeEvent) == 0x28 && sizeof(AlphaBlendProcedure) == 0x28 && sizeof(AlphaBlendEvent) == 0x34 && sizeof(ImpulseEvent) == 0x50);
static_assert(sizeof(AttachObjectEvent) == 0x60 && sizeof(MoveObjectEvent) == 0x60 && sizeof(FogProcedure) == 0x60 && sizeof(FogEvent) == 0x40);
static_assert(sizeof(ShadowEvent) == 0x2c && sizeof(CallDirectorEvent) == 0x30 && sizeof(AnimPositionEvent) == 0x2c && sizeof(VisibilityBoxEvent) == 0x30);
static_assert(offsetof(ImpulseEvent, offset) == 0x30 && offsetof(AttachObjectEvent, offset) == 0x40 && offsetof(MoveObjectEvent, turn) == 0x40 && offsetof(MoveObjectProcedure, from) == 0x20 && offsetof(MoveObjectProcedure, ignores_target_turn) == 0x60 && offsetof(FogEvent, colour) == 0x30);
static_assert(offsetof(FogProcedure, camera) == 0x14 && offsetof(FogProcedure, has_colour) == 0x50);
} // namespace xmn::world
