#pragma once
// The kinds of effects over the whole picture that change what the camera has drawn: blur by motion and by distance, saturation,
// bloom, a filter and the haze of heat. Each is created with a block of settings, which also name the camera.
#include "zge/scene_effects.h"

namespace xmn::zge {
struct MotionBlurSettings {                              // as the game gives them to the effect "FSMotionBlur"
    uint32_t bytes;
    Ptr<Camera> camera;                                  // 0: the first one of the world that has pictures
    uint8_t strength, mode, unknown_0a[2];               // strength 0: not shown
    uint32_t colour;                                     // its alpha is the strength
    float numbers[4];                                    // +10, of the first layer; the game sets 1, 1
    uint8_t second_strength, unknown_21[3];              // the same for a second layer
    uint32_t second_colour;
    float second_numbers[4];                             // +28
};
static_assert(sizeof(MotionBlurSettings) == 0x38);
struct DepthOfFieldSettings {                            // "DepthOfField"
    uint32_t bytes;
    uint8_t near_blur, far_blur, unknown_06[2];          // 0 to 255
    float focus[2];                                      // +8
    uint8_t unknown_10[3], shown;
    Ptr<Camera> camera;                                  // +14
};
static_assert(sizeof(DepthOfFieldSettings) == 0x18);
struct SaturationSettings {                              // "Saturation", see set_saturation()
    uint32_t bytes, adds, unknown;                       // adds, unknown: 2 sets the value
    uint32_t colour;                                     // its alpha not 0: shown
    uint32_t first, second;
    float only_blurred;                                  // above 1
    uint32_t unknown_1c;
    uint8_t passes, unknown_21[3];
    uint32_t mode;
    Ptr<Camera> camera;                                  // +28
};
static_assert(sizeof(SaturationSettings) == 0x2c);
struct HeatHazeSettings {                                // "FSHeatHaze"
    uint32_t bytes;
    float strength;
    Ptr<Camera> camera;
};
struct FilterSettings { uint32_t numbers[24]; };         // "FSFilter"; who reads them was not looked at

void start_screen_effects();                             // registers the kinds, and makes the lists of emitters by distance
// Registered before start_lens_flares(), so this is the "LensFlare" that there is: that one finds the name taken.
void start_first_lens_flare();
int create_motion_blur(RunningEffect*, const MotionBlurSettings*); // always 1, like the other creations
void change_motion_blur(RunningEffect*, const MotionBlurSettings*);
void remove_motion_blur(RunningEffect*);
void set_motion_blur(Camera*, uint8_t strength, uint8_t second_strength, float number_2, uint8_t mode, uint32_t colour, float number_0, float number_1,
                     float number_3, uint32_t second_colour, float second_0, float second_1, float second_2, float second_3);
int create_depth_of_field(RunningEffect*, const DepthOfFieldSettings*);
void change_depth_of_field(RunningEffect*, const DepthOfFieldSettings*);
void remove_depth_of_field(RunningEffect*);
int create_saturation(RunningEffect*, const SaturationSettings*);
void change_saturation(RunningEffect*, const SaturationSettings*);
void remove_saturation(RunningEffect*);
int create_filter(RunningEffect*, const FilterSettings*);
void change_filter(RunningEffect*, const FilterSettings*);
void remove_filter(RunningEffect*);
int create_heat_haze(RunningEffect*, const HeatHazeSettings*);
void change_heat_haze(RunningEffect*, const HeatHazeSettings*);
void remove_heat_haze(RunningEffect*);
} // namespace xmn::zge
