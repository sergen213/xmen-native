#pragma once
// Things of a level that can be seen and heard (classes "xmenAnimObj" and "xmenAnimLight"). Enemies, mobiles and heroes are built on the first.
#include "world/base.h"
#include "zge/animation.h"
#include "zge/entity.h"

namespace xmn::world {
struct SoundSlot { uint32_t sound; uint32_t flags; };      // flags 1: plays
struct SoundSlots {                                        // SoundInstance: a sound and what follows it
    SoundSlot first, second;
    uint8_t flags, unknown_11[3];                          // 1: plays
    addr sound;                                            // its own, if it has one
};
struct AnimObject {
    addr table;
    uint32_t unknown_04[7];
    addr scene_object, components;
    SoundSlots sound;
    addr playing;                                          // the animation
    enum Flag : uint32_t { PlayFlags = 0xffff, Animated = 0x10000, Enabled = 0x20000, HiddenByScene = 0x40000, WasAnimated = 0x80000 };
    uint32_t flags;
    uint32_t unknown_48[2];
    Vec voice_at;                                          // where its voice was
    uint32_t voice_moved, voice_bone;                      // voice_moved: the bone of voice_at, or 1 when that is old
    uint32_t unknown_68[2];

    zge::Entity* entity() { return static_cast<zge::Entity*>(static_cast<void*>(this)); }
    template <class R, class... A> R call(uint32_t slot, A... args) { return port::virtual_call<R>(this, slot, args...); }
    addr model() { return call<addr>(6); }
    static void object_place(AnimObject*, Vec* to);        // where its scene object is now
};
static_assert(sizeof(AnimObject) == 0x70 && offsetof(AnimObject, sound) == 0x28 && offsetof(AnimObject, voice_at) == 0x50);
struct AnimLight : AnimObject { uint8_t colour[4]; };      // that the level gave it
struct AnimationMark { uint32_t unknown_00; addr fields; }; // a message of an animation
struct ChannelNews { float time; uint32_t hint; Ptr<const zge::ChannelTrack> track; }; // an animation moves a value of the light
struct SceneSource { uint32_t unknown_00[4]; Ptr<zge::Light> light; };

inline AnimObject* anim(void* object) { return static_cast<AnimObject*>(object); }
AnimObject* construct_anim_object(AnimObject*, const char* name, const void* source);
AnimObject* create_anim_object(const char* name, const void* source); // 0 without memory
AnimObject* construct_unnamed_object(AnimObject*);
void destruct_anim_object(AnimObject*);
AnimObject* delete_anim_object(AnimObject*, uint32_t with_memory);
int activate_object(AnimObject*);
uint32_t start_animation(AnimObject*, uint32_t animation, float blend, uint32_t flags, uint32_t done, uint32_t who);
int object_message(AnimObject*, uint32_t name, void* data); // 1: it took it
const Vec* voice_place(void* object, uint32_t bone);       // 0: its first bone; found anew once a step
void update_own_sound(AnimObject*, float dt);
void update_sound(void* slots, addr sound, float dt, const Vec* where, uint32_t velocity);
void start_own_sound(SoundSlots*, uint32_t on, const Vec* where, const Vec* velocity, uint32_t, uint32_t, uint32_t, uint32_t);
int is_streamed(void* sound); // INFERENCE: or anything else that has to go on
void* named_voice(void* sound, uint32_t name, uint32_t otherwise);
uint32_t material_of_ground(addr ground, uint32_t part);
// Sounds that a mark in an animation names; with a slot they play there, else freely. Always 1.
uint32_t sound_mark(const AnimationMark*, const Vec* where, uint32_t, uint32_t voice, uint32_t field, addr slot);
uint32_t voice_mark(const AnimationMark*, const Vec* where, uint32_t, uint32_t voice, addr slot);
uint32_t step_mark(const AnimationMark*, const Vec* where, uint32_t, uint32_t voice, uint32_t ground, addr slot);

AnimLight* construct_anim_light(AnimLight*, const char* name, const SceneSource*);
AnimLight* create_anim_light(const char* name, const SceneSource*);
AnimLight* delete_anim_light(AnimLight*, uint32_t with_memory);
int activate_light(AnimLight*);
int light_message(AnimLight*, uint32_t name, void* data);
void set_light_channel(AnimLight*, const ChannelNews*);
void light_channel_changed(zge::SceneObject*, zge::Pose*, uint32_t hint, const zge::ChannelTrack*, float time);
void listen_to_light_channels();
void ignore_light_channels();
} // namespace xmn::world
