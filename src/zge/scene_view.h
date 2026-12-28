#pragma once
// What a camera sees of the level: which sectors and objects go into the lists of the picture, and with which level of detail.
#include "zge/camera.h"
#include "zge/geometry.h"
#include "zge/level_grid.h"

namespace xmn::zge {
struct ViewOptions {
    float detail_scale = 1;                             // factor on the distance that chooses the level of detail
    // Without it the view volume is as wide as the original has it, which equals the picture only at 4:3.
    bool culling_fits_picture = false;
};
ViewOptions& view_options();

// Of a ball against the planes of the view. kBeyondFarPlane comes with kOutsideView.
inline constexpr uint32_t kInsideView = 0, kOutsideView = 1, kAcrossView = 8, kBeyondFarPlane = 0x10;
uint32_t sphere_in_view(const Camera*, const Vector* sphere); // w: the radius

// The first level of detail that reaches further than this; -1: none does. beyond: by how much it does.
int32_t level_reaching(const Detail*, float distance, float* beyond);
// The same for an object at this place in the view. fade (may be 0): for the last level, close to its end, the part of the distance that is
// left, 0 to 255, else 255. beyond (may be 0): how much is left.
int32_t detail_for_distance(const Vector* place, const Detail*, uint8_t* fade, float radius, float* beyond);

struct SectorPass { Ptr<const Zone> from; Ptr<const Matrix> view; uint32_t previous; }; // previous: LevelGrid::frame when the camera drew last
void draw_sector(Sector*, const Zone* from, const Matrix* view, uint32_t previous);
int draw_sector_in_view(Sector*, const SectorPass*);    // always 1
void draw_everywhere();                                 // the objects that are in no sector
int draw_level();                                       // with the camera that draws. Always 1
} // namespace xmn::zge
