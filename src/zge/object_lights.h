#pragma once
// The lights that shine on one graphic object, at most five, and the direction its shadow falls to.
#include "zge/entity.h"

namespace xmn::zge {
struct ObjectLights {
    static constexpr uint32_t kMost = 5;
    Ptr<Light> lights[kMost];
    float strengths[kMost];                             // +14: 1 at the light, 0 at the end of its radius
    uint32_t count;                                     // +28
    uint32_t frame;                                     // in which they were searched; 0: search again
    Vector colour;                                      // +30: factor for all of them
    Ptr<Light> main;                                    // +40: that made the direction last time
    uint32_t unknown_44[3];
    Vector direction;                                   // +50: away from the main light, follows it slowly; w: its strength
};
static_assert(sizeof(ObjectLights) == 0x60);
void create_lights(GraphicObject*);                     // if it has none
ObjectLights* lights_of(GraphicObject*);                // of this frame
void set_light_colour(GraphicObject*, const Vector*);
int forget_lights(GraphicObject*, void*);               // always 1
void find_strengths(GraphicObject*);
Vector* light_direction(GraphicObject*);                // 0 without lights
void shadow_direction(Vector* to, GraphicObject*);
} // namespace xmn::zge
