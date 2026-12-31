#pragma once
// What all enemies share: the list of those that they may attack, the update of their bones at the end of a step, and the areas of a level.
#include "world/original.h"

namespace xmn::world {
original::SharedTargetList* shared_target_list();
void fill_target_list(original::SharedTargetList*);
void destroy_shared_targets();
void start_enemy_updates();
void end_enemy_updates();
int update_enemy_poses();                                  // called by the engine
struct EnemyArea;
uint8_t add_enemy_area(void* spawner, EnemyArea*);     // of a xmenAISpawn; 0: it has eight
struct EnemyArea {                                         // a box around an object of the level, that a spawner knows
    addr table;
    uint32_t unknown_04[3];
    Vec low, high;

    static EnemyArea* construct(EnemyArea*, addr properties, const Vec* middle);
    static EnemyArea* destroy(EnemyArea*, uint32_t with_memory);
};
static_assert(sizeof(EnemyArea) == 0x30);
void create_enemy_areas();
} // namespace xmn::world
