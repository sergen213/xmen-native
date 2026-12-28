#pragma once
// Shadow volumes: parts of their drawing. The volume itself is still made and drawn by the original (0x4ac180).
#include "zge/camera.h"
#include "zge/geometry.h"

namespace xmn::zge {
void create_shadow_sides(Mesh*);                        // the memory for the edges of its shadow; only of meshes that are drawn
// The shadow of the mesh of an object, seen from a light that stands `offset` away from the object.
void draw_shadow_volume(GraphicObject*, const Vector* offset, Mesh*);
void create_shadow_shader(uint32_t kind, uint32_t vertices); // for the key of this shader
// Cuts the piece from b to a to what lies inside the volume. 0: both ends lie behind one of its planes.
int clip_to_volume(Vector* a, Vector* b, const ViewVolume*);
} // namespace xmn::zge
