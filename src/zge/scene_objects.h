#pragma once
// Drawing the graphic objects of a scene: first every group of triangles is put into one of the lists of the picture, by the kind of its
// material; later each list draws its objects.
#include "zge/drawable.h"
#include "zge/shader_state.h"

namespace xmn::zge {
struct RenderList;
struct ObjectView {                                      // of a graphic object, for each of the pictures that are prepared, at +130
    uint32_t unknown_00[2];
    float distance;                                      // from the camera
    uint32_t unknown_0c;
    Ptr<Mesh> mesh;
    Ptr<MaterialSet> materials;
    uint32_t unknown_18;
    uint8_t alpha[3], unknown_1f;
};
static_assert(sizeof(ObjectView) == 0x20);
ObjectView& view_of(GraphicObject*);                     // of the picture that is being drawn
Material* material_of(const MaterialSet*, const DrawGroup*);

struct SortedGroup { Ptr<GraphicObject> object; Ptr<DrawGroup> group; Ptr<Material> material; };

void start_mask();                                       // from now on everything drawn sets the stencil
void end_mask();
void add_lights_to_key(GraphicObject*, ShaderKey*);      // unless its mesh or the object itself wants none
void add_material_to_key(const Material*, ShaderKey*);   // takes the lights away again if the material has no use for them

// ---- into the lists ----
void sort_groups(GraphicObject*, uint32_t, uint32_t, uint32_t distance); // distance: 16 bits
int by_material(const SortedGroup*, const SortedGroup*);
// ---- the functions that the lists call, one for each way of drawing ----
void draw_object(GraphicObject*);                        // all groups
void draw_mixed_object(GraphicObject*);                  // only those that let the picture behind them through
void draw_waving_object(GraphicObject*);                 // only haze and ripples; fades close to the camera
void draw_sorted_groups();                               // by material, and empties the list
void draw_sorted_kinds();                                // the same list for groups with materials of several kinds
// ---- Iceman ----
void draw_iceman(GraphicObject*);                        // and remembers that he has been drawn
void draw_ice(GraphicObject*);                           // his sled is only drawn after him
void draw_shadow_of(GraphicObject*);
} // namespace xmn::zge
