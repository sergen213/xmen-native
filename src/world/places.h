#pragma once
// Places the level offers to the enemies: patrol, cover, teleport.
#include "world/behavior.h"

namespace xmn::world {
struct NodeList { Ptr<CoverNode> first, last; int32_t count; };
struct Places {                                            // variables of the original, for the one object that follows
    static constexpr uint32_t kPatrol = 50;
    uint32_t alarm_time, patrol_collected, patrol_count, unknown_0c;
    uint32_t occupied[kPatrol];
    Ptr<Vec> patrol[kPatrol];
    NodeList flying, cover;
    uint32_t alarm;
    NodeList teleport;
};
static_assert(offsetof(Places, flying) == 0x1a0 && offsetof(Places, teleport) == 0x1bc);
struct AIPlaces { Ptr<NodeList> cover, flying; };       // 0: not collected yet

AIPlaces* ai_places();                                     // the only one, created at the first call
void destroy_ai_places();
AIPlaces* construct_places(AIPlaces*);
void destruct_places(AIPlaces*);
Ptr<CoverNode>* cover_places(AIPlaces*);
Ptr<CoverNode>* flying_places(AIPlaces*);                  // where Storm waits
int collect_patrol_place(Vec* node, void*);
Vec* find_patrol_place(AIPlaces*, const Vec* from, float least, float most);
int occupy_patrol_place(AIPlaces*, Vec*);
int leave_patrol_place(AIPlaces*, uint32_t place);
void set_alarm(AIPlaces*, uint32_t);                       // 1: all enemies look out
} // namespace xmn::world
