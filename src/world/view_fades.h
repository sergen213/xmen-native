#pragma once
// Two things that scripts change little by little: how wide the camera sees, and how solid the hero is.
#include "world/original.h"

namespace xmn::world {
struct ViewAngle {                                         // degrees
    uint32_t ends, starts, runs;
    float usual, speed, goal, now;                         // speed: degrees a second

    static void reset();
    static void stop();
    static uint32_t is_running();
    static void update(float dt);
};
struct HeroFade {                                          // 0 to 255
    uint32_t saved_ends;
    float saved_speed, saved_now;
    uint32_t ends, runs;
    float speed, goal, now;

    static void reset();
    static void stop();
    static uint32_t is_running();
    static void start(float goal, float seconds);          // 255: ends once it is there
    static void update();
};
static_assert(sizeof(ViewAngle) == 0x1c && sizeof(HeroFade) == 0x20);
void set_view_angle(void* camera, float degrees);
uint8_t set_colour_byte(uint32_t, uint8_t* colours, uint8_t value, uint32_t index); // the old one
struct FadeHeroEvent { uint32_t unknown_00[9]; float seconds, goal; };
void fade_hero(FadeHeroEvent*, uint32_t);                  // DirectObjAlphaEvent
void pass_reset_to_camera(void* behavior);
void destruct_camera_behavior(void* behavior);             // and those that work for it
addr current_camera_behavior(addr camera);
} // namespace xmn::world
