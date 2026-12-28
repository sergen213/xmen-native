#pragma once
// Cameras: what a picture shows and where it lands. A scene object of the kind Camera moves one; the main camera has none and draws.
#include "zge/bloom.h"
#include "zge/scene.h"

namespace xmn::zge {
struct Area { float x, y, width, height; };             // in picture points
struct Zone;                                            // a room of the level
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
    float unknown_5c;
    uint32_t fog_color;
    float fog_near, fog_far;
    uint32_t unknown_6c, unknown_70;
    float kept_fog_near, kept_fog_far;
    uint32_t kept_fog_color;
    Matrix matrices[4];                                 // by Derived. TurnBack: only the turn of View; Heading: only the turn around y
    uint32_t derived;                                   // bit by Derived: is up to date
    uint32_t unknown_184[75];
    Vector planes[7];                                   // +2b0, of the view: normal and, in w, distance. The sphere test takes 1 to 6
    Vector corners[8];                                  // +320, of the view
    Matrix projection;                                  // +3a0
    uint32_t unknown_3e0[50];
    // What comes in three depths of the picture, near to far. Each kind is drawn by drawing_sections().
    struct { uint32_t used, data[13]; } solid[3];       // +4a8
    struct { uint32_t used, data[4]; } unknown_550[3];
    struct { uint32_t used, data[7]; } unknown_58c[3];
    Saturation saturation[3];                           // +5ec
    SectionBloom bloom[3];                              // +658
    uint32_t unknown_694[25];
    struct Picture { uint32_t unknown_00[6]; addr picture; }; // picture: IDirect3DTexture9*
    Ptr<Picture> pictures[5];                           // +6f8: what has been drawn; from the second on for the bloom, each blurred more
    uint32_t unknown_70c[14];
    uint32_t clears_depth[3];                           // +744, by section, while its bloom is set: its objects then wait for the last list
    uint8_t section, unknown_751[3];                    // that is drawn now, and its parts:
    AnyPtr section_solid, section_58c, section_saturation, section_550, section_bloom;
    uint32_t unknown_768[6];
};
static_assert(sizeof(Camera) == 0x780 && offsetof(Camera, near) == 0x40 && offsetof(Camera, matrices) == 0x80 && offsetof(Camera, derived) == 0x180);
static_assert(offsetof(Camera, planes) == 0x2b0 && offsetof(Camera, corners) == 0x320 && offsetof(Camera, projection) == 0x3a0 && offsetof(Camera, solid) == 0x4a8);

Camera* create_camera(uint32_t kind, SceneObject*, uint32_t target);
int release_camera(SceneObject*);                       // when its object goes away. Always 1
SceneObject* create_camera_object();                    // 0 without memory
int start_cameras();                                    // always 1
Camera* find_camera(uint32_t kind);                     // the newest one, which then counts as the current one; 0 if there is none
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
} // namespace xmn::zge
