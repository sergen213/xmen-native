#pragma once
// Drawing the graphic objects of a scene: first every group of triangles is put into one of the lists of the picture, by the kind of its
// material; later each list draws its objects.
#include "zge/drawable.h"
#include "zge/shader_state.h"

namespace xmn::zge {
struct RenderList;
ObjectView& view_of(GraphicObject*);                     // of the picture that is being drawn
Material* material_of(const MaterialSet*, const DrawGroup*);

struct SortedGroup { Ptr<GraphicObject> object; Ptr<DrawGroup> group; Ptr<Material> material; };

void start_mask();                                       // from now on everything drawn sets the stencil
void end_mask();
void add_lights_to_key(GraphicObject*, ShaderKey*);      // unless its mesh or the object itself wants none
void add_material_to_key(const Material*, ShaderKey*);   // takes the lights away again if the material has no use for them

// ---- into the lists ----
// An object and its descendants. level: of detail; outside: bit 0, it is out of view. Both are worked out anew for each descendant.
void put_into_lists(GraphicObject*, int32_t level, uint32_t outside);
void list_object(GraphicObject*);                        // one, by its kind
void list_plain(GraphicObject*, uint32_t distance);      // distance: 0 to 65535 from near to far
void list_jointed(GraphicObject*, uint32_t distance);    // with bones
void draw_sky(Matrix* world, GraphicObject*, Mesh*, const MaterialSet*); // at once
uint32_t is_see_through(const GraphicObject*);           // faded, as a whole or near the distance where it ends
void use_matrix_of(GraphicObject*, Matrix* world);       // or the camera's turn at its place, for those that face the camera
void renew_drawable(Mesh*);                              // if the mesh asks for it
void sort_groups(GraphicObject*, uint32_t, uint32_t, uint32_t distance); // distance: 16 bits
int by_material(const SortedGroup*, const SortedGroup*);
// ---- the functions that the lists call, one for each way of drawing ----
void draw_object(GraphicObject*);                        // all groups
void draw_mixed_object(GraphicObject*);                  // only those that let the picture behind them through
void draw_waving_object(GraphicObject*);                 // only haze and ripples; fades close to the camera
void draw_normal_mapped_object(GraphicObject*);          // only groups with a normal map, one round for each pair of lights
void draw_glow_object(GraphicObject*);                   // the glow of the groups with a picture of high range
void draw_plain_object(GraphicObject*);                  // every group, with a mask of its own
void prepare_ripple_object(GraphicObject*);              // draws nothing
void draw_sorted_groups();                               // by material, and empties the list
void draw_sorted_kinds();                                // the same list for groups with materials of several kinds
// ---- Iceman ----
void draw_iceman(GraphicObject*);                        // and remembers that he has been drawn
void draw_ice(GraphicObject*);                           // his sled is only drawn after him
void draw_shadow_of(GraphicObject*);
} // namespace xmn::zge
