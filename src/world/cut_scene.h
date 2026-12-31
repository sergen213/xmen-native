#pragma once
// Cut scenes that the game's own engine plays: a director moves a camera of its own while everything else waits. Also two cameras.
#include "world/original.h"

namespace xmn::world {
struct Gui;                                                // CZguiSlot and what is derived from it
struct Director;
struct CutScene {                                          // variables of the original, for the only one
    enum Fades : uint32_t { NoFade, FadesIn, FadesOut };
    enum Frame : uint32_t { FrameRests, FrameShown, FrameComes, FrameGoes };
    Matrix axes;                                           // of its camera; animations move it
    float place[3];
    uint32_t cleared_4c;
    uint32_t keeps_passing;                                // INFERENCE: whether the picture of the frame before stays on
    uint32_t was_skipped, is_quiet;                        // is_quiet: the sounds of the game are off
    int32_t frame_ends, frame_begins;                      // events of the gui for the black bars
    Ptr<Gui> frame;                                        // black bars
    uint32_t frame_state;
    uint32_t fades_out_now;
    float fade_out, fade_in;                               // seconds
    uint32_t fading;
    uint32_t level_ends;                                   // what comes behind it is no game
    uint32_t name;
    addr camera, figure;                                   // of the game
    Ptr<Gui> menu;
    uint32_t value_90, value_94, runs;
    addr director;
    uint32_t camera_had_flag;
    uint8_t camera_option, unknown_a5[3];
    addr ears[3];                                          // who hears: the camera meanwhile
    uint32_t is_shown;
};
static_assert(offsetof(CutScene, frame) == 0x64 && offsetof(CutScene, runs) == 0x98 && offsetof(CutScene, is_shown) == 0xb4);
struct SceneStep { addr code; uint32_t argument; };        // called in every step

int prepare_cut_scenes();
int begin_cut_scene();
void end_cut_scene();
int step_cut_scene(float dt);
void update_cut_scene(float dt);
void look_for_skip(float dt);                              // the player presses a button
void show_cut_scene();
void quieten_for_cut_scene();
void play_cut_scene(uint32_t name, uint32_t level_ends);
void set_frame_events(uint32_t kind, float size);          // how the black bars come and go
void set_frame_time(float seconds);
void set_scene_value_94(uint32_t);
void set_scene_value_90(uint32_t);
void set_keeps_passing(uint32_t);
void set_fades(float out, float in, uint32_t now);
void blacken(uint32_t on);
void freeze_hero(uint32_t on);
void show_scene_figures(uint32_t on);
void stop_all_shaking();                                   // INFERENCE: of the four controllers
int step_during_scene(addr component, float* dt);          // for those that want it
void set_gui_number(Gui*, const char* name, float);

// ---- cameras: what they are asked in every step
struct CameraBehavior { addr table; addr camera; };
struct AnimatedCamera : CameraBehavior {                   // xmenAnimCamBehavior: where the animations of the cut scene want it
    addr items;
    int32_t count;
    uint32_t room;
    uint8_t flag_14, unknown_15[11];
    Vec place;
    uint32_t unknown_30[4];
    Matrix axes;
    static AnimatedCamera* construct(AnimatedCamera*, addr camera, uint8_t);
    static AnimatedCamera* destroy(AnimatedCamera*, uint32_t with_memory);
    static void get(AnimatedCamera*, float dt, Vec* place, Matrix* axes, int16_t* angle);
    static void begin(AnimatedCamera*);
    static void end(AnimatedCamera*);                      // the camera stays there
    static void set_axes(AnimatedCamera*, const Matrix*);
};
static_assert(sizeof(AnimatedCamera) == 0x80 && offsetof(AnimatedCamera, axes) == 0x40);
struct StillCamera : CameraBehavior {                      // xmenSpecifiedLocationCamBehavior: where the view's camera was when it was made
    addr items;
    int32_t count;
    uint32_t room;
    uint8_t flag_14, unknown_15[3];
    uint32_t unknown_18[2];
    Vec place;                                             // 20
    uint32_t unknown_30[4];
    Matrix axes;                                           // 40
    int16_t angle;                                         // 80
    uint8_t unknown_82[0x1e];

    static StillCamera* construct(StillCamera*, addr camera);
    static StillCamera* destroy(StillCamera*, uint32_t with_memory);
    static void step(StillCamera*, float dt, Vec* place, Matrix* axes, int16_t* angle);
};
static_assert(sizeof(StillCamera) == 0xa0 && offsetof(StillCamera, axes) == 0x40 && offsetof(StillCamera, angle) == 0x80);
void stay_as_it_is(CameraBehavior*, float dt, Vec* place, Matrix* axes, int16_t* angle); // xmenNullCamBehavior
CameraBehavior* destroy_null_camera(CameraBehavior*, uint32_t with_memory);
} // namespace xmn::world
