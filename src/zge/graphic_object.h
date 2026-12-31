#pragma once
// Everything that is drawn at a place of its own (zglGeomInstance): a geometry, a matrix, and a tree of objects that move with it. What
// moves is noted in a list; once in each frame the matrices, boxes and sectors of these objects are brought up to date.
#include "zge/entity.h"

namespace xmn::zge {
struct SectorRange;
int start_objects();                                     // always 1, like the next one
int end_objects();
enum CreateObject : uint32_t { InTheLevel = 1, NameMayRepeat = 2, NoBody = 4 };
GraphicObject* create_object(void* geometry, uint32_t flags); // geometry 0: nothing to see yet
// What copy_object() does with parts of the original.
enum CopyObject : uint32_t { CopyTheGeometry = 0xfffff, CopyExtra = 0x100000, CopyName = 0x200000, CopyChildren = 0x400000, CopyNameMayRepeat = 0x800000, CopyWithoutBody = 0x1000000 };
uint32_t& geometry_id(GraphicObject*);                    // stands behind the structure
GraphicObject* copy_object(GraphicObject*, uint32_t flags);
int release(GraphicObject*, uint32_t with_children);     // the last user deletes it, two frames later. Always 1
int delete_object(GraphicObject*);                       // at once; always 1
void set_geometry(GraphicObject*, void* geometry, uint32_t flags); // flags: NoBody

void set_matrix(GraphicObject*, const Matrix*);          // within its parent
Matrix* world_to_object(const GraphicObject*);           // one of 16 matrices in static memory
void object_moved(GraphicObject*);                       // it will be brought up to date
void bring_up_to_date(GraphicObject*);                   // now
void hand_down(GraphicObject*);                          // only the matrices, also of its children
void update_moved_objects();
void find_world(GraphicObject*, const PartPose* parent); // parent 0: none
void find_place_in_level(GraphicObject*);                // box, sectors and zone
void find_box(GraphicObject*);                           // of a new geometry
void thicken(Box*);                                      // a flat one, a little
int find_whole_box(GraphicObject*, void*);               // from where its bones are; also of its children. Always 1

void attach(GraphicObject* parent, GraphicObject*);
void detach(GraphicObject*);
GraphicObject* topmost(GraphicObject*);
using VisitGraphic = Callback<int(GraphicObject*, void*)>; // 0: stop
int visit_children(GraphicObject*, VisitGraphic, void* context);
int visit_tree(GraphicObject*, VisitGraphic, void* context); // first the object itself
int show_whole_tree(GraphicObject*);                     // from the top of the tree that it is in; always 1
int visit_all_objects(VisitGraphic, void* context);
GraphicObject* find_any_object(uint32_t name);           // also one outside of the level

uint32_t show(GraphicObject*, uint32_t visible, uint32_t with_children); // what it was
void set_detail(GraphicObject*, uint8_t);                // which of the levels of detail it shows
uint32_t bring_up_to_date_for_camera(GraphicObject*);    // and where it stands in the view of the camera that draws, see sphere_in_view()
void mirror_x(Matrix* to, const Matrix* from);           // the x of every row; `to` may be the same
void set_mode_of(GraphicObject*, uint32_t mode);         // 0: not drawn at all
void set_kind_15_to(GraphicObject*, uint32_t layer);     // the render layer, in bits 15 to 17 of draw_flags; 3 sets more
void set_opacity(GraphicObject*, uint32_t opacity);      // 0 to 255, of the whole object; bits 20 to 27 of look
} // namespace xmn::zge
