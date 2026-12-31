#pragma once
// What is done to the finished picture of a section: bloom, which lets bright places shine, and saturation, which mixes the blurred
// picture into the sharp one. Scripts of the director switch the bloom ("SetBloomEvent" in AnimScripts).
#include "zge/device.h"
#include "zge/director.h"

namespace xmn::zge {
struct Camera;
struct RunningEffect;
struct BloomSettings {
    uint32_t unknown_00;                                 // 16 from the start, never read
    uint8_t shows;
    uint8_t light[4];                                    // red, green, blue; the fourth has the same value
    uint8_t blur_levels;
    uint8_t extreme, strength;
    Ptr<Camera> camera;                                  // 0: that of the world
};
static_assert(sizeof(BloomSettings) == 0x10);
struct SectionBloom { uint32_t shows; BloomSettings settings; };
struct Saturation {
    uint32_t shows;
    uint32_t adds;                                       // to the picture instead of being mixed into it
    uint32_t unknown_08;                                 // 1 from the start, never read here
    uint32_t only_blurred;                               // all three pictures are the blurred one
    uint8_t first[4], second[4], colour[4];              // constants 1 to 3 of the pixel shader
    uint32_t mode;                                       // which pixel shader
    uint8_t passes, unknown_21[3];
};
static_assert(sizeof(Saturation) == 0x24);

struct BloomEvent : DirectorAction {
    Ptr<ScriptObject> camera;
    uint32_t shows;
    float light;
    uint32_t blur_levels;
    float extreme, strength;
    float duration;                                      // 0: at once
    uint32_t section, clears_depth;
    uint32_t saves, uses_saved;                          // there is one place for each section
    // In memory of the pool of such events. time in frames, event: 0 if the time says when.
    BloomEvent* construct(uint32_t event, ScriptObject* camera, float time, float duration, uint32_t shows, float light, uint32_t blur_levels, float extreme, float strength,
                          uint32_t section, uint32_t clears_depth, uint32_t saves, uint32_t uses_saved);
    BloomEvent* destroy(uint32_t with_memory);
    void run(Director*);
};
static_assert(sizeof(BloomEvent) == 0x4c);
struct BloomFade : RunningAction {                       // begun by an event with a duration
    uint32_t unknown_0c;
    uint32_t unknown_10;                                 // 0 from the start
    float start, end;                                    // milliseconds
    uint32_t shows_from, shows_to;
    float light_from, light_to, extreme_from, extreme_to, strength_from, strength_to, levels_from, levels_to;
    uint32_t section, clears_depth;
    int step(Director*, float time);                     // time in seconds; 0 when it is over
};
static_assert(sizeof(BloomFade) == 0x4c);

void create_blur_vertex_shader(uint32_t kind, uint32_t vertices); // what blur() makes for its key when it is missing
BloomEvent* read_bloom_event(ScriptObject* camera, XmlDocument*);
void* destroy_plain_event(void* event, uint32_t with_memory);         // of the plain event's table
void* destroy_plain_procedure(void* procedure, uint32_t with_memory); // of the plain procedure's table
int create_bloom(RunningEffect*, const BloomSettings*); // the same for changing it; always 1
void stop_bloom(RunningEffect*);                        // the section the camera draws no longer shows it
Camera* camera_with_pictures();                          // the first of the world that has pictures, and 0 without one
void remove_bloom();
void reset_saturation(Camera*);
int set_saturation(Camera*, uint32_t shows, uint32_t mode, uint32_t adds, uint32_t unknown, uint32_t only_blurred, uint32_t first, uint32_t second, uint32_t colour, uint8_t passes); // always 1
void draw_saturation_once(Camera*);
void draw_saturation(Camera*);
struct BlurPoint { float weight, x, y; };                 // x, y: in points of the picture that is read
// Adds the picture at all these points, each with its weight. part_x, part_y: size of a point of `from` in the target. Areas may be 0: everything.
int blur(guest::addr target, bool by_alpha, guest::addr from, uint32_t count, const BlurPoint*, float part_x, float part_y, const device::Rectangle* to, const device::Rectangle* area, uint8_t first_replaces); // always 0
void draw_bloom(Camera*);
// ---- factors for all of it, from the tuning of the picture ----
void set_saturation_colour(float);
void set_saturation_alpha(float);
void set_saturation_added(float);
void set_bloom_strength(float);
void set_bloom_extreme(float);
void set_bloom_light(float);
} // namespace xmn::zge
