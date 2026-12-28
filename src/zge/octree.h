#pragma once
// A tree of boxes in space: every node has up to max_children and the box around them; the leaves carry two words of the caller.
// The order in which a search returns them is the order of the walk, so it is behaviour.
#include "zge/callback.h"
#include <cstddef>

namespace xmn::zge {
struct Pool;
struct OctreeBox { float low[3]; uint32_t unknown_0c; float high[3]; uint32_t unknown_1c; }; // w is copied along
struct OctreeNode : OctreeBox {
    Ptr<OctreeNode> first_child, next;
    uint32_t data, extra;                               // of a leaf
};
static_assert(sizeof(OctreeNode) == 0x30);
struct Octree {
    static constexpr uint32_t kDeepest = 64;
    float low, high;                                    // the space is this cube
    float least_share;                                  // of max_children that each half of a split gets
    uint32_t max_children, least_children;
    float volume;                                       // of the cube
    Ptr<OctreeNode> root;
    Ptr<Pool> pool;
    Ptr<OctreeNode> stack[kDeepest];                    // the way down, and of a search what is still to visit
    uint32_t depth;

    Octree* construct();
    void end();
    OctreeNode* create(float low, float high, float least_share, uint32_t max_children, uint32_t nodes_in_a_chunk); // gives the root
    void add(const OctreeBox*, uint32_t data, uint32_t extra);
    // Those that the box touches, at most `room`; gives their number.
    uint32_t find(const OctreeBox*, uint32_t* data, uint32_t* extra, uint32_t room);
    OctreeNode* descend(OctreeNode*, const OctreeBox*); // to the node that shall get the box
};
static_assert(sizeof(Octree) == 0x124 && offsetof(Octree, stack) == 0x20);

uint32_t find_in(Octree*, uint32_t* extra, const OctreeBox*, uint32_t only_inside, uint32_t* data, uint32_t room);
OctreeNode* choose_child(Octree*, OctreeNode*, const OctreeBox*); // whose box has to grow the least
void grow_way(OctreeNode*, OctreeNode* grown, Octree*); // the boxes from here up, as far as they are on the stack
void add_sibling(OctreeNode*, OctreeNode* parent, Octree*, OctreeNode* sibling);
OctreeNode* split(Octree*, OctreeNode*);                // gives the new node with a part of the children
void pick_seeds(Octree*, const OctreeNode*, Ptr<OctreeNode>* first, Ptr<OctreeNode>* second); // the two that fit together worst
OctreeNode* pick_next(Octree*, const OctreeBox* second, const OctreeBox* first, const OctreeNode*); // that cares most where it goes
OctreeNode* add_leaf(Octree*, OctreeNode* parent, const OctreeBox*, uint32_t data, uint32_t extra);
uint32_t remove_child(OctreeNode*, OctreeNode* child);
void find_box_of_children(OctreeNode*, const Octree*);
void clear_stack(Octree*);
} // namespace xmn::zge
