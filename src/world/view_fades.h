#pragma once
// Two things that scripts change little by little: how wide the camera sees, and how solid the hero is.
#include "world/original.h"
#include "zge/xml.h"

namespace xmn::world {
struct ViewAngle {                                         // degrees
    uint32_t ends, starts, runs;
    float usual, speed, goal, now;                         // speed: degrees a second

    static void reset();
    static void stop();
    static uint32_t is_running();
    static void update(float dt);
    static void zoom(float goal, float seconds);           // goal 0: back to the usual angle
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
struct SceneEvent {                                        // a step of a scene
    addr table;
    uint32_t unknown_04[4], key;                           // key: `name`, or the frame if it has none
    float frame;
    uint32_t name;
    addr track;                                            // whose object it deals with

    void prepare(addr track, float frame, uint32_t name, addr table);
    void prepare_without_name(addr track, float frame, addr table);
};
struct FadeHeroEvent : SceneEvent {                        // DirectObjAlphaEvent
    static constexpr addr kPool = 0x8bd824, kTable = 0x7ab2e8;
    float seconds, goal;

    static FadeHeroEvent* construct(FadeHeroEvent*, addr track, float frame, uint32_t name, float goal, float seconds);
    static FadeHeroEvent* read(addr track, zge::XmlDocument*);
};
static_assert(sizeof(FadeHeroEvent) == 0x2c && offsetof(SceneEvent, frame) == 0x18);
struct ZoomCameraEvent : SceneEvent {                      // CameraInterpolateFOVEvent
    static constexpr addr kPool = 0x8bd800, kTable = 0x7ab2d8;
    float seconds, goal;

    static ZoomCameraEvent* construct(ZoomCameraEvent*, addr track, float frame, uint32_t name, float goal, float seconds);
    static ZoomCameraEvent* read(addr track, zge::XmlDocument*);
};
static_assert(sizeof(ZoomCameraEvent) == 0x2c);
void zoom_camera(ZoomCameraEvent*, uint32_t);              // CameraInterpolateFOVEvent
void fade_hero(FadeHeroEvent*, uint32_t);                  // DirectObjAlphaEvent
void pass_reset_to_camera(void* behavior);
void destruct_camera_behavior(void* behavior);             // and those that work for it
addr current_camera_behavior(addr camera);
} // namespace xmn::world
