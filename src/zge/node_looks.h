#pragma once
// What a node of the level shows: its level of detail and the material variant of that level, and the depth by which it is sorted.
#include "port/port.h"

namespace xmn::zge {
using guest::addr;
struct GraphicObject;

int set_node_detail(addr node, int32_t level);          // for the current view; 0 if that level has nothing
addr node_material(addr node);                          // the chosen variant of the node's own level; 0 without
int64_t node_sort_depth(addr node, float distance, float range); // 0 to 65535, biased by the node's sorting bias
void set_sort_bias_scale(float);
int is_node_unseen(GraphicObject*);                      // 1 if no view drew it in the frame that runs now
int gather_unseen(GraphicObject*, int* all);             // for visit_tree(): clears *all for a node that was drawn; always 1
int is_unseen(GraphicObject*);                           // 1 if no view drew the node or anything below it
} // namespace xmn::zge
