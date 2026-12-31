#pragma once
// Shadow volumes: what of an object's shadow is counted in the stencil.
#include "zge/camera.h"
#include "zge/geometry.h"

namespace xmn::zge {
// The volumes that were listed for this picture are counted and laid over it.
void draw_shadows(Camera*);
void create_shadow_sides(Mesh*);                        // the memory for the edges of its shadow; only of meshes that are drawn
// The shadow of the mesh of an object, seen from a light that stands `offset` away from the object.
void draw_shadow_volume(GraphicObject*, const Vector* offset, Mesh*);
void draw_shadow_volume_from(Mesh*, GraphicObject*, const Vector* light); // the light: its place in the world
// An object without a shadow of its own shape: whatever stands in an upright cone at its place gets dark.
void draw_flat_shadow(GraphicObject*);
void prepare_flat_shadow();                             // before the game starts: room for what draw_flat_shadow() keeps
void create_shadow_shader(uint32_t kind, uint32_t vertices); // for the key of this shader
// Cuts the piece from b to a to what lies inside the volume. 0: both ends lie behind one of its planes.
int clip_to_volume(Vector* a, Vector* b, const ViewVolume*);
} // namespace xmn::zge
