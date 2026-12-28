#pragma once
// What a level holds: its grid, and the lists of everything that was loaded or made for it.
#include "zge/level_grid.h"

namespace xmn::zge {
LevelGrid* create_level(const Box*, const Vector* sector_size); // if there is one already it only grows
int finish_level();                                     // when its files have been read; always 1
int remove_level(LevelGrid*);                           // with everything in it; always 1
int start_level_parts();
int end_level_parts();
int visit_sectors_in_view(VisitItem, void* context);    // those that a box around the view touches
// A colour and a mode of the level, which the camera of the game sets; the camera that they are asked of is not used.
int end_sectors();                                      // the level's; always 1
void set_level_color(uint32_t camera, const uint32_t* color);
void set_level_mode(uint32_t camera, uint32_t mode);
uint32_t level_mode(uint32_t camera);
void set_sector_size(const Vector*);                    // of the next level, instead of the one that create_level() gets
const Vector* level_box();                              // 0 without a level

int visit_objects(VisitItem, void* context);            // all graphic objects; 0 if a visit stopped it
int visit_geometries(VisitItem, void* context);
GraphicObject* find_graphic_object(uint32_t name, uint32_t index, uint32_t with_children); // the index-th with this name
void* find_geometry(uint32_t name);
void remove_geometry(const void*);
void add_to_level(GraphicObject*);
void remove_from_level(GraphicObject*);
void add_everywhere(GraphicObject*);                    // it is drawn wherever the view is
PointerArray* objects_everywhere();                     // those
struct Camera;
void sort_everywhere(Camera*);                          // the sky first, then from far to near; 0: seen from the middle of the level
void remove_everywhere(GraphicObject*);

// ---- tasks that the game registers by name ----
struct Task;
struct TaskList : Tree {
    uint32_t unknown_0c;
    TaskList* create();
    void destroy();
    int add(const char* name, addr run);                // 0 if there is one
    bool remove(const char* name);
    uint32_t run(uint32_t name_hash, const char* name); // name: only for the message, may be 0
};
} // namespace xmn::zge
