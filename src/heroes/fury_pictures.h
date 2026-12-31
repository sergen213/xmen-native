#pragma once
// What FuryMode shows: figures that a scene of the level turns on, which follow an animation and fade in and out.
#include "heroes/hero.h"
#include "zge/animation.h"
#include "zge/entity.h"
#include "zge/scene.h"

namespace xmn::heroes {
// What the level says about one showing.
struct FuryShot {
    Ptr<zge::SceneObject> figure;                  // where
    uint32_t animation, picture;                   // names
    uint8_t first_opacity, last_opacity, opacity, unknown_0f; // at the start, at the end, in between
    float fade_in, fade_out, lasts;                // seconds; fade_out: before the end
};
static_assert(sizeof(FuryShot) == 0x1c);
struct FuryPicture : zge::Entity {
    enum Flag : uint8_t { Shown = 1 };
    uint8_t sounds[0x14];                          // 28: what is heard with it (+4 and +c say whether there is something)
    uint32_t sound;                                // 3c
    Ptr<zge::Animation> animation;                 // 40
    uint8_t unknown_44[0x1c];
    uint32_t has_moved;                            // 60
    uint32_t voice_bone;                           // 64
    uint8_t unknown_68[8];
    uint8_t flags, opacity_now;                    // 70
    uint8_t first_opacity, last_opacity, opacity, unknown_75[3];
    float fade_in, fade_out, lasts, elapsed;       // 78
    float started;                                 // 88: of the animation
    float last_time;                               // 8c
    Vector previous;                               // 90: place in the animation
    Quaternion turned;                             // a0
    uint32_t run;                                  // b0

    void start(zge::Animation*);
    void update(float seconds);
    void follow(uint32_t, uint32_t, uint32_t run_, float time); // moves and turns as the animation does since the last step
};
static_assert(offsetof(FuryPicture, animation) == 0x40 && offsetof(FuryPicture, flags) == 0x70 && offsetof(FuryPicture, previous) == 0x90 && offsetof(FuryPicture, run) == 0xb0);
void shoot_fury_picture(const FuryShot*);
void fury_picture_stepped(uint32_t, uint32_t, uint32_t run, float time, FuryPicture*); // what its animation calls
void update_fury_pictures(float seconds), forget_fury_pictures();
} // namespace xmn::heroes
