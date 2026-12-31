#pragma once
// Cameras: what a picture shows and where it lands. A scene object of the kind Camera moves one; the main camera has none and draws.
#include "zge/bloom.h"
#include "zge/math.h"
#include "zge/render_buffers.h"
#include "zge/scene.h"

namespace xmn::zge {
struct Area { float x, y, width, height; };             // in picture points
struct Zone;                                            // a room of the level
struct ViewVolume {                                     // what a camera sees
    uint32_t plane_count;                               // 6
    uint32_t unknown_04[3];
    Vector planes[6];                                   // near, far, left, right, top, bottom; the normal, inwards, and in w the distance
    Vector corners[8];                                  // of the near face, then of the far one: (-x, -y), (x, -y), (x, y), (-x, y)
};
static_assert(sizeof(ViewVolume) == 0xf0);
struct GraphicObject;
struct Mirror {                                         // one of 32, made by the chunk "SDRD", that a camera can see the level in
    uint32_t unknown_00;
    uint32_t name;                                      // of the object it sits on, 0: none
    uint8_t group, rate, countdown, unknown_0b;         // countdown: 1 it is due; low four bits of rate: where it starts again
    uint32_t unknown_0c;
    uint32_t flags;                                     // bits 0 to 4: its number, 6: passed on to who is visited, 7: taken
    uint32_t unknown_14[3];
    Vector place;                                       // +20
    Vector offset;                                      // from the object
    Quaternion turn;                                    // +40, of the plane, which faces -y without it
    uint32_t unknown_50[12];
    Ptr<GraphicObject> object;                          // +80, found at the first visit
    uint32_t unknown_84[3];
};
static_assert(sizeof(Mirror) == 0x90);
struct MotionBlur {                                     // of one depth of the picture, see screen_filters.h
    uint32_t used, mode, changed, colour;                // changed: it has been switched on or off since this was 0
    float numbers[4];                                    // +10; a camera begins with 1, 1, 0, 0
    uint32_t second_used, second_colour;
    float second_numbers[4];
};
struct DepthOfField {
    uint32_t used;
    float focus[4];                                      // +4; a camera begins with 100, 15, 80, 20
    float near_blur, far_blur;                           // +14, 0 to 1
    guest::addr map;                                     // +1c, a texture of one row, 0: not yet made
};
struct HeatHaze { uint32_t used; float strength; guest::addr map; float at, far; }; // map: a texture; made for this far distance of the camera
static_assert(sizeof(MotionBlur) == 0x38 && sizeof(DepthOfField) == 0x20 && sizeof(HeatHaze) == 0x14);
struct Camera {
    enum Kind : uint32_t { World = 0, Target = 1, Main = 2 };
    enum Flag : uint32_t { Draws = 1, WithPictures = 4, Moved = 0x80, NewLens = 0x100, NewFog = 0x200 };
    enum Derived : uint32_t { View, InWorld, TurnBack, Heading }; // numbers of the matrices below
    uint8_t type;                                       // always 2
    uint8_t unknown_01[7];
    uint32_t kind;
    uint32_t flags;
    Ptr<SceneObject> object;
    uint32_t target;                                    // of the kind Target
    Ptr<Zone> zone;                                     // where it was last
    uint32_t drawn_frame;                               // LevelGrid::frame when this camera drew last
    Area area, clipped;                                 // not larger than the screen
    float near, far;
    int16_t angle;                                      // of view; a full turn is 65536
    int16_t unknown_4a;
    float unknown_4c, unknown_50, unknown_54, unknown_58;
    uint32_t background;                                // what a picture is cleared with: red, green, blue in the low three bytes
    uint32_t fog_color;
    float fog_near, fog_far;
    uint32_t unknown_6c, unknown_70;
    float kept_fog_near, kept_fog_far;
    uint32_t kept_fog_color;
    Matrix matrices[4];                                 // by Derived. TurnBack: only the turn of View; Heading: only the turn around y
    uint32_t derived;                                   // bit by Derived: is up to date
    uint32_t unknown_184[7];
    float picture_distance;                             // +1a0: from the eye to the picture, in picture points
    uint32_t unknown_1a4;
    float tan_across, tan_down;                         // +1a8: of half the angle of view
    float cot_across, cot_down;
    float tan_across_plus_one, tan_down_plus_one;       // nothing rewritten reads them
    ViewVolume in_view, in_world;                       // +1c0, +2b0
    Matrix projection;                                  // +3a0: for Direct3D, with three quarters of the angle
    Matrix square_projection;                           // +3e0: with the whole angle and as wide as high
    Matrix flat_projection;                             // +420: without perspective
    Matrix device_view;                                 // +460: the view matrix of Direct3D
    Ptr<Mirror> mirror;                                 // +4a0: 0, or what this picture is seen in
    float picture_stretch;                              // +4a4: of pictures of the screen; who reads it was not found
    // What comes in three depths of the picture, near to far. Each kind is drawn by drawing_sections().
    MotionBlur motion_blur[3];                          // +4a8
    HeatHaze heat_haze[3];                              // +550
    DepthOfField depth_of_field[3];                     // +58c
    Saturation saturation[3];                           // +5ec
    SectionBloom bloom[3];                              // +658
    uint32_t unknown_694[24];
    Ptr<RenderPicture> scene_picture;                   // +6f4, as large as the screen
    Ptr<RenderPicture> pictures[4];                     // +6f8: what has been drawn; from the second on for the bloom, each blurred more
    uint32_t picture_widths[4], picture_heights[4];     // +708, +718
    Ptr<RenderPicture> composed_picture;                // +728, as large as the screen
    Ptr<DepthPicture> shadow_depth;                     // +72c
    // smaller_picture: as large as pictures[1]. unfilled_picture: as large as the depth buffer that draws; shrink_into_shadow_picture()
    // reads it, and nothing that draws into it was found. While draw_shadows() runs, scene_picture holds its mask.
    Ptr<RenderPicture> shadow_picture, smaller_picture, unfilled_picture;
    uint32_t shadow_width, shadow_height;               // +73c
    uint32_t clears_depth[3];                           // +744, by section, while its bloom is set: its objects then wait for the last list
    uint8_t section, unknown_751[3];                    // that is drawn now, and its parts:
    AnyPtr section_motion_blur, section_depth_of_field, section_saturation, section_heat_haze, section_bloom;
    uint32_t unknown_768[6];
};
// The viewport becomes the area (x, y, width, height in picture points); without one, or without size, the area of the camera that draws.
void set_viewport_to(const float* area);
static_assert(sizeof(Camera) == 0x780 && offsetof(Camera, near) == 0x40 && offsetof(Camera, matrices) == 0x80 && offsetof(Camera, derived) == 0x180);
static_assert(offsetof(Camera, picture_distance) == 0x1a0 && offsetof(Camera, in_view) == 0x1c0 && offsetof(Camera, in_world) == 0x2b0 && offsetof(Camera, projection) == 0x3a0 && offsetof(Camera, motion_blur) == 0x4a8 && offsetof(Camera, depth_of_field) == 0x58c && offsetof(Camera, saturation) == 0x5ec);
static_assert(offsetof(Camera, scene_picture) == 0x6f4 && offsetof(Camera, composed_picture) == 0x728 && offsetof(Camera, clears_depth) == 0x744);

Camera* create_camera(uint32_t kind, SceneObject*, uint32_t target);
int release_camera(SceneObject*);                       // when its object goes away. Always 1
SceneObject* create_camera_object();                    // 0 without memory
int start_cameras();                                    // always 1
Camera* find_camera(uint32_t kind);                     // the newest one, which then counts as the current one; 0 if there is none
Camera* next_of_kind(const Camera*);                    // the next older one of the same kind; 0 if there is none
int draw_frame();                                       // with the lens of the newest world camera. Always 1

void set_world(Camera*, const Matrix*);                 // and the matrix back to the camera
const Matrix* matrix(Camera*, uint32_t which);          // computed when needed; 0: no such matrix
void set_area(Camera*, const Area&);
Area* clip(Camera*, const Area&);                       // the area of before, in static memory
int16_t angle(const Camera*);
float set_far(Camera*, float);                          // the old one; at most 10000
int keep_fog(Camera*);                                  // always 1

// Of an object with a camera.
void set_angle(SceneObject*, int16_t);
void set_camera_kind(SceneObject*, uint32_t);           // 1: its main pose moves the camera
const Matrix* camera_matrix(SceneObject*, uint32_t which);
const Vector* camera_place(SceneObject*);
void look_at(SceneObject*, const Vector* from, const Vector* to, uint32_t roll);
int camera_updated(SceneObject*);
int camera_moved(SceneObject*);
int camera_turned(SceneObject*, const Quaternion*);
void camera_bone_names(SceneObject*, uint32_t* to);      // it has one bone

void bounds(Box* to, const Vector* corners);            // of 8 points

// ---- what a picture needs of its camera ----
void build_view_volume(Camera*);                        // from its angle and the part of the screen
// A right-handed matrix of Direct3D with this angle of view from the top to the bottom.
void perspective(Matrix* to, float angle, float aspect, float near, float far);
void set_flat_projection(Camera*, x87 half_angle, float near, float far);
int init_camera_views(Camera*);                         // the projections and what its sections start with; always 1
int release_camera_pictures(Camera*);                   // always 1
int destroy_pooled_camera(Camera*);                     // the destructor of the pool of cameras; 1
void create_screen_pictures(Camera*);                   // the two as large as the screen, if there are none or its width has changed
void create_bloom_pictures(Camera*);                    // the four of the bloom, each half as large, and one more of the second size
void create_shadow_pictures(Camera*);                   // of the camera of the world; the others have none
void copy_picture_for_effects();                        // of the camera that draws: what is drawn so far, for those who read it back
void shrink_into_shadow_picture();                      // of the camera that draws: its unfilled picture, small, for shadows and what glows
int forget_sections_of_world_cameras();                 // what comes in the depths of their pictures. Always 1
int begin_camera_picture(Camera*);                      // hands the device all of it; 0: the device cannot begin
} // namespace xmn::zge
