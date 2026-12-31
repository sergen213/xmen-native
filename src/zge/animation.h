#pragma once
// Skeletal animation ("zanim"): the keys of an animation, the pose of an object, and how several running animations are mixed into it.
#include "zge/containers.h"
#include "zge/entity.h"
#include "zge/math.h"
#include "zge/memory.h"

namespace xmn::zge {
// ---- what an animation file holds --------------------------------------------------------------------------------
// Times are 1/128 seconds. Tracks of one kind are lists, ordered by the hash of the name of the bone.
struct Key { int16_t time, value[3]; };                 // rotation: 1/32768, else 1/1024
struct PackedKey { int16_t time, unknown_2; uint32_t value; }; // rotation: 10, 11 and 11 bits
struct ExactKey { float time, value[3]; };
struct RotationTrack {
    uint32_t wide : 2, count : 30;                      // wide 0: PackedKey, else Key. The fourth number follows from the length 1
    uint32_t bone;
    AnyPtr keys;
    Ptr<RotationTrack> next;
};
struct PositionTrack {
    uint32_t packed;                                    // 1: Key, 0: ExactKey
    uint32_t count, bone;
    AnyPtr keys;
    Ptr<PositionTrack> next;
};
struct ScaleTrack { uint32_t count, bone; Ptr<Key> keys; Ptr<ScaleTrack> next; };
struct ChannelTrack {                                   // numbers for the game
    static constexpr uint32_t kVector = 3;
    uint32_t name;
    uint32_t kind : 4, count : 28;
    uint32_t bone;
    Ptr<Key> keys;
    Ptr<ChannelTrack> next;
};
struct EventField { uint32_t name, unknown_4, offset; Ptr<EventField> next; };
struct EventKind { uint32_t set, name, bytes; Ptr<EventField> fields; Ptr<EventKind> next; };
struct AnimationEvent {
    uint32_t set;                                       // of a kind of object, see SceneType::name
    int16_t time, unknown_6;
    Ptr<uint8_t> data;
    Ptr<EventKind> kind;
    Ptr<AnimationEvent> next, previous;                 // by time
};
struct BoneName { char text[32]; uint32_t hash; };
struct BoneNames { uint32_t count; Ptr<BoneName> names; Ptr<BoneNames> next; };
struct Animation {
    uint32_t name;
    float duration;                                     // seconds; 0: not known yet
    Ptr<BoneNames> bones;                               // only while it is loaded
    Ptr<RotationTrack> rotations;
    Ptr<PositionTrack> positions;
    Ptr<ScaleTrack> scales;
    Ptr<ChannelTrack> channels;
    Ptr<EventKind> event_kinds;
    Ptr<AnimationEvent> events;
    uint8_t users, unknown_25[3];
};
static_assert(sizeof(RotationTrack) == 16 && sizeof(PositionTrack) == 20 && sizeof(ScaleTrack) == 16 && sizeof(ChannelTrack) == 20);
static_assert(sizeof(EventKind) == 20 && sizeof(AnimationEvent) == 24 && sizeof(Animation) == 40);

// ---- what an object shows ---------------------------------------------------------------------------------------------
struct BonePose {
    enum Set : uint32_t { Turned = 1, Placed = 2, Scaled = 4 };
    Vector place, scale;
    Quaternion turn;
    uint32_t bone;
    uint32_t set;                                       // what an animation has set
    Ptr<SceneObject> owner;
    float weight;                                       // when its pose is mixed into another one
};
struct RotationCache { Quaternion from, to; uint32_t used; int16_t from_time, to_time; float span; }; // the two keys used last
struct PlayingTrack {                                   // all that an animation does with one bone
    uint32_t rotation_key, position_key, scale_key;     // where the last search ended
    Ptr<RotationTrack> rotation;
    Ptr<PositionTrack> position;
    Ptr<ScaleTrack> scale;
    Ptr<ChannelTrack> channel;
    uint32_t unknown_1c;
    RotationCache cache;
    uint32_t bone;                                      // number in the pose
    Ptr<PlayingTrack> next;
};
struct AnimationListener {                              // who wants to hear about a running animation
    Callback<void(SceneObject*, Pose*, uint32_t id, float time, void*)> stepped;
    AnyPtr context;
    AnyPtr own_context;
    Callback<void(SceneObject*, Pose*, uint32_t id, void* own_context)> finished;
};
struct Playing {
    float start, end;
    float remove_at;
    float blend_from, blend_to;                         // when its weight grows from 0 to 1
    float out_from, out_to;                             // when it would grow back to 0: always behind the end
    float weight;
    uint32_t id;
    Ptr<AnimationListener> listener;
    Ptr<PlayingTrack> tracks;
    Ptr<Playing> next;                                  // older
};
struct PoseStep {                                       // runs when the poses of an object are mixed
    uint32_t unknown_00;
    Ptr<Pose> first, second, to;                        // to = first * (1 - weight) + second * weight
    Ptr<PoseStep> next;
    Callback<void(SceneObject*, PoseStep*)> run, release;
    float weight;
};
struct Pose {
    enum Mode : uint16_t { Mixed = 0, Added = 1, BySteps = 2 };
    static constexpr uint32_t kMain = 0xcc2d324;        // name of the first pose of every object
    uint32_t name;
    float weight;
    uint32_t bone_count;
    uint16_t changed;                                   // BonePose::Set; the three low bits
    uint16_t mode;
    Ptr<BonePose> bones;
    float start;
    uint32_t started;                                   // an event may start another animation
    Ptr<AnimationEvent> first_event, next_event;
    Ptr<Pose> next;
    Ptr<Playing> playing;
    Ptr<PoseStep> steps;
};
static_assert(sizeof(BonePose) == 0x40 && sizeof(PlayingTrack) == 0x54 && sizeof(Playing) == 0x30 && sizeof(PoseStep) == 0x20 && sizeof(Pose) == 0x30);
using StepDone = Callback<void(SceneObject*, Pose*, uint32_t id, float time)>; // time -1: the animation is over

// Values at a time. `from` is the key where the last search ended; the result is where this one did.
uint32_t sample(Quaternion* to, RotationCache*, const RotationTrack*, uint32_t from, int16_t time);
uint32_t sample(Vector* to, const PositionTrack*, uint32_t from, float time);
int sample(float* to, const ChannelTrack*, uint32_t, float time); // 0 outside the keys
float duration(Animation*);

Pose* create_pose(SceneObject*);
Pose* add_pose(SceneObject*, uint32_t name);
Pose* restart_poses(SceneObject*);                      // one fresh main pose
void delete_poses(SceneObject*);
void reset(SceneObject*, Pose*);                        // to the pose at rest
Pose* find_pose(SceneObject*, uint32_t name);
BonePose* find_bone(Pose*, uint32_t name);
BonePose* find_bone(SceneObject*, uint32_t name);      // of the main pose
void mark_changed(SceneObject*);                        // it and everything above it
void set_turn(BonePose*, const Quaternion*);
void set_place(BonePose*, const Vector*);
void set_scale(BonePose*, const Vector*);
void set_bone_weight(SceneObject*, uint32_t pose, uint32_t bone, float weight);
void set_mode(SceneObject*, uint32_t pose, uint16_t mode);
uint32_t bone_name(SceneObject*, uint32_t index);
uint32_t bone_count(SceneObject*);

uint32_t play(SceneObject*, Pose*, Animation*, float start); // instead of all others; returns the number of the run
uint32_t play_blended(SceneObject*, Animation*, Pose*, float start, float blend);
void stop_all(Pose*);
void step(SceneObject*, Pose*, float time, StepDone);
void mix_poses(SceneObject*);                           // all others into the first one
void mix(SceneObject*, Pose* to, const Pose* with, const Pose* from);
void add_to(Pose* to, const Pose* with, const Pose* from);
PoseStep* add_step(SceneObject*, uint32_t, Pose* to, Pose* first, Pose* second, float weight); // the main pose works by steps from now on
void run(SceneObject*, PoseStep*);
void release_step(SceneObject*, PoseStep*);
void set_listener(uint32_t id, AnimationListener*, Pose*);
void shift_times(SceneObject*, Pose*, uint32_t id, float back);
float newest_duration(const Pose*);                     // of the animation that started last

struct BoneTracks { Ptr<RotationTrack> rotation; Ptr<PositionTrack> position; Ptr<ScaleTrack> scale; uint32_t rotation_key, position_key, scale_key; };
void find_tracks(const Animation*, BoneTracks*, uint32_t bone);
int sample_turn(BoneTracks*, float time, Quaternion* to);
int sample_place(BoneTracks*, float time, Vector* to);

// ---- events ------------------------------------------------------------------------------------------------------------------
uint32_t event_set(const AnimationEvent*);
uint32_t event_name(const AnimationEvent*);
void* event_field(const AnimationEvent*, uint32_t name, EventField** field); // field may be 0
uint32_t event_number(const AnimationEvent*, uint32_t name); // 0 if there is no such field
void toggle_event_handler(uint32_t handler);            // set, or away if there is one

// ---- memory ---------------------------------------------------------------------------------------------------------------------
struct LoadHook { Callback<int(Animation*, void*)> loaded; AnyPtr context; Link link; };
void add(LoadHook*);
void remove(LoadHook*);
void tell_hooks(Animation*);
int keep_loaded(Animation*, Ptr<Animation>* to);           // for a hook: one more user. Always 1
void destroy(Animation*);
struct ChunkReader;
Animation* load(ChunkReader*);                          // the chunk "ANIM"; 0 if the reader cannot enter it
Animation* new_animation();                             // empty, from the pool of the level's animations
PlayingTrack* new_track();                              // empty
Playing* new_playing(Pose*);                            // empty, in front of those that the pose plays
void release_work_animation(Animation*);                  // gives the tracks of the one being read back to their pools
int start_animations();                                 // always 1
void end_loading();                                     // the pools of the loader go
struct BonePairs { Ptr<SceneObject> model; uint32_t count; Ptr<uint32_t[2]> pairs; uint32_t bytes; }; // left and right bones, by name
BonePairs* create_bone_pairs(SceneObject* model, const Ptr<const char>* names); // two by two until 0
// The pose as in a mirror: the two bones of a pair take each other's turn and place, turned over in x. A bone may be its own pair.
void mirror_pose(const BonePairs*);
} // namespace xmn::zge
