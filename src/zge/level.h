#pragma once
// What a level holds: its grid, and the lists of everything that was loaded or made for it.
#include "zge/level_grid.h"

namespace xmn::zge {
LevelGrid* create_level(const Box*, const Vector* sector_size); // if there is one already it only grows
void enlarge(LevelGrid*, const Box*);
void set_sector_size(const Vector*);                    // of the next level, instead of the one that create_level() gets
const Vector* level_box();                              // 0 without a level

int visit_objects(VisitItem, void* context);            // all graphic objects; 0 if a visit stopped it
int visit_materials(VisitItem, void* context);
GraphicObject* find_graphic_object(uint32_t name, uint32_t index, uint32_t with_children); // the index-th with this name
void* find_material(uint32_t name);
void add_to_level(GraphicObject*);
void remove_from_level(GraphicObject*);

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
