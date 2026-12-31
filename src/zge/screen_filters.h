#pragma once
// The kinds of effects over the whole picture that change what the camera has drawn: blur by motion and by distance, saturation,
// bloom, a filter and the haze of heat. Each is created with a block of settings, which also name the camera.
#include "zge/math.h"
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
struct FilterSettings {                                  // "FSFilter": the finished picture of all cameras once more over itself
    enum Look : uint8_t { Plain = 0, Matrix = 1, Tint = 2, NightVision = 3 };
    uint32_t bytes;
    Look look;
    uint8_t unknown_05[3];
    float tint[3];                                       // +8: red, green and blue of the picture are multiplied by these (Tint)
    uint32_t unknown_14[3];
    Vector colours[4];                                   // +20: constants of the pixel shader (Matrix); colours[0] may be 0 in x, y and z
};
static_assert(sizeof(FilterSettings) == 96);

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
// ---- lens flare (lens_flare.cpp) ----
struct LensFlareLayer {                                  // a star or a ring on the line from the light through the middle of the picture
    enum Flag : uint8_t { Sharp = 1, Brightens = 2, Ring = 4, Turns = 8, Mirrored = 16, AtDepth = 0x20 }; // Turns, Mirrored: two bits, 0: does not turn, 2: the other way
    guest::addr material;
    float size, along;                                   // along: how far from the light, 1 being the middle
    uint8_t colour[4];
    uint8_t flags, unknown_11[3];
};
struct LensFlareSettings {                               // as effects give them to "LensFlare"
    uint32_t bytes;
    uint32_t unknown_004[3];
    float place[3];                                      // +10, of the light in the world
    uint32_t unknown_01c;
    float direction[3];                                  // +20, in which it shines, when uses_direction
    uint32_t unknown_02c;
    uint8_t colour[4];                                   // +30
    float brightness;
    uint32_t width, height, occlusion_rate, layers;      // +38; occlusion_rate ~0: it is not tested what hides the light
    uint32_t uses_direction;                             // +48: bit 0
    uint8_t spreads_occlusion, unknown_04d[3];
    LensFlareLayer layer[16];                            // +50
};
static_assert(sizeof(LensFlareLayer) == 0x14 && sizeof(LensFlareSettings) == 0x190);
struct LensFlare {                                       // what a running one keeps
    LensFlareSettings settings;
    guest::addr test_material;                           // +190, ~0 before the first picture
    uint32_t most_seen, seen;                            // points of the light that are not hidden
    uint8_t was_seen;                                    // bit 0
    uint8_t hidden, hidden_target, unknown_19f;          // 255: all of it
};
static_assert(sizeof(LensFlare) == 0x1a0);
struct Vector2 { float x, y; };
int create_lens_flare(RunningEffect*, const LensFlareSettings*); // always 1
void change_lens_flare(RunningEffect*, const LensFlareSettings*);
void remove_lens_flare(RunningEffect*);
void draw_lens_flare(RunningEffect*);
uint32_t probe_flare(LensFlare*, uint32_t was_seen, uint32_t* drawn, const Vector* place, const Matrix* world);
void draw_flare_test(const Vector* place, Vector2* size, guest::addr material, const Matrix* world);
void draw_flare_star(const Vector* place, Vector2* size, guest::addr material, uint32_t colour, const Matrix* world, int32_t angle);
void draw_flare_ring(const Vector* place, Vector2* size, const Matrix* world, guest::addr material, uint32_t colour, int32_t angle);

void draw_filter();                                      // over the finished picture, when one is created
void draw_night_vision(Camera*);                         // what is left of it after the grey picture: glow and lines
guest::addr night_vision_lines();                        // a texture, made the first time
int create_heat_haze(RunningEffect*, const HeatHazeSettings*);
void change_heat_haze(RunningEffect*, const HeatHazeSettings*);
void remove_heat_haze(RunningEffect*);

// ---- what they draw, in every section of the camera that draws, and what they need for it (section_effects.cpp) ----
void draw_motion_blur(uint32_t second);                  // the second layer of the section, or the first one
void draw_heat_haze(uint32_t);                           // the number is 0 and not read
void draw_depth_of_field(uint32_t);                      // likewise
void make_heat_haze_picture(Camera*);                    // of its section, if there is none or the far distance has changed
void make_depth_of_field_pictures(Camera*);              // of its section: the depths of the sharp range and a texture
void create_heat_haze_shader(uint32_t kind, uint32_t vertices);
void create_depth_of_field_shader(uint32_t kind, uint32_t vertices);
struct PackedResources;                                  // XDK: a loaded ".xpr" file
guest::addr heat_haze_pattern(uint32_t offset);          // into the description of "implicit.xpr", which it loads the first time
int32_t find_media_file(const char* name, char* to);     // XDK: copies the name; 0 if the file is there
int32_t load_packed_resources(PackedResources*, const char* name, uint32_t first, uint32_t second); // negative: it failed
} // namespace xmn::zge
