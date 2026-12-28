#pragma once
// Values that a level gives its parts, and its scene points.
//
// A property set holds blocks of values, one for each group of faces or corners that share them; the geometry files bring them. A value is read
// from its block at a byte offset. Every reader also takes the type of the value that it expects and does not look at it.
//
// A scene point is a named place of a level, with a type and a block of values of its own (chunk "SDPT" of the level's scene file).
#include "zge/containers.h"
#include "zge/math.h"

namespace xmn::zge {
struct ChunkReader;

// ---- property sets ------------------------------------------------------------------------------------------------------------------------------
struct PropertySet {
    uint32_t unknown_00[2];
    uint32_t kind;                                      // 08: name of what it belongs to
    uint32_t layout;                                    // 0c: bits 2 to 5: the block numbers are bytes (0) or words (1); bits 6 to 15: bytes of a block
    uint32_t unknown_10;
    Ptr<uint8_t> blocks;                                // 14
    // +18: the number of the block of each face or corner; all bits set: none
};
using PropertyBlock = addr;

PropertyBlock property(addr set, uint32_t block);                      // the block with this number
uint32_t kind_of_properties(addr set);
PropertyBlock properties_numbered(addr set, uint32_t face);           // of a face or corner; 0: it has none
bool has_property(PropertyBlock, uint32_t type, uint32_t bit);
void set_flag_byte(PropertyBlock, uint32_t type, uint32_t bit, uint32_t value); // the whole byte that holds the bit
uint8_t flag_property(PropertyBlock, uint32_t type, uint32_t at);
uint32_t whole_property(PropertyBlock, uint32_t type, uint32_t at);
void set_number_property(PropertyBlock, uint32_t type, uint32_t at, uint32_t value);
float number_property(PropertyBlock, uint32_t type, uint32_t at);
uint32_t* color_property(PropertyBlock, uint32_t type, uint32_t at, uint32_t* to);     // returns `to`
Vector* place_property(PropertyBlock, uint32_t type, uint32_t at, Vector* to);         // three floats and 0; returns `to`
char* text_property(PropertyBlock, uint32_t type, uint32_t at, char* to);              // at most 31 letters; returns `to`

// ---- scene points ---------------------------------------------------------------------------------------------------------------------------
struct ScenePoint {
    Vector place;                                       // w: 1
    Quaternion turn;
    uint32_t type, name;                                // hashes of names
    uint16_t number;                                    // 28
    uint16_t unknown_2a;
    uint32_t label;                                     // 2c: level number << 24 | where its name stands among the names of that level
    uint32_t values_bytes;                              // 30: of the block, the upper 16 bits are lost
    uint32_t class_name;                                // 34: of the component that is made for it
    PropertyBlock values;                               // 38: 0 without
    uint32_t unknown_3c;
};
static_assert(sizeof(ScenePoint) == 0x40);
struct ScenePointItem : Link { Ptr<ScenePoint> point; };                // of a list from collect_objects()
static_assert(sizeof(ScenePointItem) == 12);

int start_scene_points();                               // always 1, like the next two
int end_scene_points();
int create_scene_point_pools();
void forget_scene_points();                             // all of them; the pools stay
int read_scene_point(ChunkReader*);                     // chunk "SDPT"; always 1
int read_scene_data(ChunkReader*);                      // chunk "SDTD"; always 1

ScenePoint* find_place(uint32_t type, uint32_t name, uint32_t number);  // 0 for type or name: any
ScenePoint* place_of_name(uint32_t type, uint32_t name);                // also name with the number as a suffix
uint16_t collect_objects(List* to, uint32_t type, uint32_t name);       // ScenePointItem; 0 for type or name: any. Empties the list first
void forget_objects(List*);
} // namespace xmn::zge
