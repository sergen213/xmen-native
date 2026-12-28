#pragma once
// Paths of a level ("zspline"): curves through points that the game finds by the hash of their name.
#include "zge/containers.h"

namespace xmn::zge {
struct Path {
    uint32_t name;
    uint32_t flags;                                     // 1: closed
    int32_t points;
    Ptr<uint8_t> values;                                // block of values of the whole path
    uint32_t values_bytes;
    Ptr<uint8_t> point_values;                          // of every point
    uint32_t unknown_18[3];
    Ptr<uint8_t> point;                                 // 24: 64 bytes each
};
static_assert(sizeof(Path) == 0x28);
struct NamedPath : TreeNode { Ptr<Path> path; uint32_t used; };
static_assert(sizeof(NamedPath) == 0x1c);

int delete_path(NamedPath*);                            // visitor of the tree of paths; always 1
} // namespace xmn::zge
