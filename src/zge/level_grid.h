#pragma once
// The space of a level: a grid of sectors that know what is in them, and the zones (rooms) that say what can be seen from where.
#include "zge/containers.h"
#include "zge/entity.h"
#include "zge/math.h"

namespace xmn::zge {
struct Zone {                                           // a room of the level
    enum Flag : uint16_t { Closed = 2, WithPlanes = 8 }; // Closed: nothing is seen through it
    uint32_t name;                                      // hash
    uint32_t seen[2];                                   // the numbers of the last looks into it, see kLook
    uint16_t flags, neighbour_count;
    Ptr<Ptr<Zone>> neighbours;
    Ptr<const float> box;                               // low x, y, z, high x, y, z
    uint32_t unknown_18[2];
    Quaternion planes[6];                               // the inside is where x * a + y * b + z * c + w is not below 0
    Matrix from_world;                                  // the box stands axis-parallel in there; only of zones that are turned
    Box own_box;                                        // in there
};
static_assert(sizeof(Zone) == 0xe0);
struct Sector : Box {
    Vector middle;                                      // w: half of the diagonal
    Ptr<PointerArray> objects, lights, unknown_38;      // made at the first use
    Ptr<Zone> zone;
};
static_assert(sizeof(Sector) == 0x40);
struct LevelGrid {
    Vector size, inverse;                               // of a sector
    Vector low, high;
    int32_t count[3];
    uint32_t cell_count;
    Ptr<Ptr<Sector>> sectors;                           // by x, y, z; made at the first use
    AnyPtr sector_pool;
    uint32_t frame;                                     // counts the pictures
    Ptr<PointerArray> objects, geometries, textures, models;
    addr sky;                                           // GraphicObject
};
static_assert(sizeof(LevelGrid) == 0x70);
struct SectorRange { struct { int32_t from, to; } x, y, z; }; // `to` is included
using VisitItem = Callback<int(void*, void*)>;           // 0: stop

LevelGrid* level_grid();                                // 0 without a level
void sectors_of(SectorRange* to, const Box*);
Sector* create_sector(LevelGrid*, int32_t x, int32_t y, int32_t z);
int create_sectors(LevelGrid*);                         // room for them; always 1
int destroy_sector(Sector*, const LevelGrid*);          // always 1
void find_zones_of_sectors();
int visit_sectors(void* context, VisitItem);            // those that exist; 0 if a visit stopped it
int visit_sectors_in(const SectorRange*, VisitItem, void* context);
int visit_lights(Sector*, void* context, VisitItem);
void put_into_sectors(Light*, uint32_t add);            // add 0: take it out
void put_into_sectors(GraphicObject*, uint32_t add, const SectorRange*);
void put_into_sectors(GraphicObject*, uint32_t add);    // but not the marks that only the game needs, and nothing that fills the level

Zone* zone_of(const Box*, const Zone* usual);           // that holds the whole box; usual: it, or one that is seen as it is
Zone* look_from(Zone* before, const Vector* place, uint32_t look); // marks the zones that are seen from there; the zone of the place
void open_zone(Zone*, uint32_t open, const Vector* place);
int is_inside(const Quaternion* planes, const Vector*);
int is_inside(const Quaternion* planes, const Box*);
} // namespace xmn::zge
