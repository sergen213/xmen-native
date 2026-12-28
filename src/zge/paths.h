#pragma once
// Paths of a level (chunk SPLN, "zspline"): curves through points, which the game finds by the hash of their name. Between two points
// runs a cubic Bezier curve. A place on a whole path is named by the part of its length that lies before it, 0 to 1.
#include "zge/containers.h"
#include "zge/math.h"

namespace xmn::zge {
struct ChunkReader;
struct PathPoint {
    Vector place;                                       // w: 1, like that of the two handles
    Vector in, out;                                     // handles of the curve that arrives and of the one that leaves, as steps from place
    uint32_t file_word;                                 // the first word of its record in the file; nothing seen reads it
    float at;                                           // the part of the length before this point
    uint32_t unused_38[2];
};
static_assert(sizeof(PathPoint) == 0x40);
struct Path {
    uint32_t name;
    uint32_t flags;                                     // 1: closed; the last point then is a copy of the first
    int32_t points;
    Ptr<uint8_t> values;                                // block of values of the whole path
    uint32_t values_bytes;
    Ptr<uint8_t> point_values;                          // of every point
    uint32_t point_value_bytes;                         // of each
    float length;
    uint32_t last_segment;                              // where find_on_path found the last place; it searches from there
    Ptr<PathPoint> point;
};
static_assert(sizeof(Path) == 0x28);
struct NamedPath : TreeNode { Ptr<Path> path; uint32_t used; };
static_assert(sizeof(NamedPath) == 0x1c);

int start_paths();                                      // the reader of the chunk. Always 1
int forget_paths();                                     // all of them. Always 1
int load_path(ChunkReader*);                            // 0 stops the reading: the path could not be added
int add_path(Path*);                                    // measures it and enters its name; 0: no room, or the name exists already
int measure_path(Path*);                                // PathPoint::at and Path::length. Always 1
int delete_path(NamedPath*);                            // visitor of the tree of paths; always 1

Path* find_path(uint32_t name);                         // 0: there is none
uint32_t flags_of_path(const Path*);
x87 length_of_path(const Path*);
uint8_t* settings_of_path(const Path*);
uint8_t* settings_of_point(const Path*, uint32_t point);

void control_points(const Path*, uint32_t segment, Vector four[4]); // of the curve from point `segment` to the next; w is not set
void find_on_path(Path*, float at, uint32_t* segment, float* part); // the curve that holds this place, and how far along it
Vector* place_on_path(Path*, float at);                 // in static memory
Vector* direction_of_path(Path*, float at);             // the derivative of that curve, in static memory
} // namespace xmn::zge
