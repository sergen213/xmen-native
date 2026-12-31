#pragma once
// Which animations run on which object, and the libraries where animations are found by name.
#include "zge/animation.h"

namespace xmn::zge {
struct AnimationLayer : Link { Ptr<Pose> pose; float time, speed; }; // one for each pose that was asked to move
struct AnimationRequest : Link {
    uint32_t loop;
    float blend;
    Ptr<Animation> animation;
    AnimationListener listener;                         // of the caller; own_context is this request
    uint32_t run;                                       // number from play()
    Ptr<Pose> pose;
    float start;
};
struct AnimationOverlay : Link {                        // for one frame only
    Ptr<Animation> animation;
    float time, weight;
    AnimationListener listener;
};
struct AnimatedObject : TreeNode {                      // the key is the address of the scene object
    List layers, requests, overlays;
    uint32_t still;                                     // waits, all times stand
    uint32_t always;                                    // 0: only while the object can be seen
    uint32_t keeps_last;                                // the last pose stays when an animation is over
    uint32_t outside;                                   // moved by somebody else, not by the frame
    SceneObject* object() { return guest::ptr<SceneObject>(key); }
};
static_assert(sizeof(AnimationLayer) == 0x14 && sizeof(AnimationRequest) == 0x30 && sizeof(AnimationOverlay) == 0x24 && sizeof(AnimatedObject) == 0x48);
enum PlayFlag : uint32_t { PlayLoop = 1, PlayWhenSeen = 2, PlayKeepsLast = 4, PlayOutside = 8, PlayNotAgain = 0x10, PlayAlways = 0x20 };

Tree& animated_objects();
AnimatedObject* find_animated(SceneObject*);
void remove_requests(AnimatedObject*);                  // none of them waits any more
void remove_layers(AnimatedObject*);
int play(SceneObject*, uint32_t pose, Animation*, float blend, uint32_t flags, addr stepped, void* context); // blend 0: at once
int play_main(SceneObject*, Animation*, float blend, uint32_t flags, addr stepped, void* context);
void remove(AnimatedObject*);
int stop_animations(SceneObject*);                      // 0 if there were none
int start_of_main(SceneObject*, float* to);              // where the animation of the main layer begins
int update(AnimatedObject*, float seconds);
int update_animations(SceneObject*, float seconds);     // for PlayOutside
void update_all_animations(float seconds);
void remove_all_animations();

int is_animated(SceneObject*);
int set_still(SceneObject*, uint32_t still);
int has_ended(SceneObject*);
int has_ended(SceneObject*, uint32_t pose);
int ends_within(SceneObject*, float seconds);
int set_speed(SceneObject*, float speed, uint32_t pose); // 0 if nothing runs on the pose
float speed(SceneObject*);
int time_of(SceneObject*, float* to);
int set_time(SceneObject*, float time);
int start_of_last(SceneObject*, float* to, uint32_t pose);
int finish_animation(SceneObject*);                     // puts the object into the last pose
Animation* last_animation(SceneObject*);
uint32_t last_run(SceneObject*);
float time_left(SceneObject*);
float newest_duration(SceneObject*);                    // of the animation that started last
void start_somewhere(SceneObject*);                     // a random time, so that equal objects do not move alike
void nudge(SceneObject*);                               // one millisecond on

// ---- who hears about it --------------------------------------------------------------------------------------------
struct NamedListener : TreeNode { char name[64]; addr function; AnyPtr context; };
static_assert(sizeof(NamedListener) == 0x5c);
void step_done(SceneObject*, Pose*, uint32_t run, float time); // a StepDone that tells the listener of the run
void request_done(SceneObject*, Pose*, uint32_t run, AnimationRequest*);
void tell_event(SceneObject*, Pose*, float time, AnimationEvent*);
uint32_t newest_run_of(SceneObject*, uint32_t pose);   // the number of the newest animation of this pose; 0: none
void tell_channel(SceneObject*, Pose*, PlayingTrack*, ChannelTrack*, float time);
void add_channel_listener(const char* name, addr function, void* context);
void remove_channel_listener(const char* name);

struct AnimationName : TreeNode { Ptr<Animation> animation; uint32_t library, name; }; // the key is the hash of the name
struct AnimationLibrary {
    Tree names;
    Ptr<Pool> pool;                                     // 0: not used
    uint32_t name, users;
    uint32_t unknown_18[5];
};
static_assert(sizeof(AnimationName) == 0x20 && sizeof(AnimationLibrary) == 0x2c);
struct NamedSearch { uint32_t name; Ptr<const AnimationName> found; };
struct LibraryPlace { Ptr<AnimationLibrary> library; uint32_t number; };
Animation* find_animation(uint32_t name);
Animation* find_animation(const char* name);
uint32_t open_library(const char* path);                // reads it if it is not open yet; its number, 0 if it does not work
Animation* load_animation(uint32_t library, const char* path, uint32_t name); // name 0: the hash of the path
int start_players();                                    // always 1
uint32_t create_library();                              // empty; its number, from 1
void close_library(uint32_t number);                    // when nobody uses it any more
void close_libraries();
int end_players();                                      // always 1
} // namespace xmn::zge
