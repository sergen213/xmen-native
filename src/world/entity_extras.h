#pragma once
// Slots of the class of the enemies that no mission of the game calls, and what belongs to the frozen Sentinel.
#include "world/base.h"

namespace xmn::world {
struct AIEntity;
int can_block(AIEntity*, uint32_t attack);                            // does its first reaction to it block?
int count_ranged_weapons(AIEntity*, addr visit, uint32_t context); // visit: int(component, context) of the game; 0 ends it
void switch_hand_weapons(AIEntity*, uint32_t on, uint32_t name);      // name 0: all
void remove_weapons_named(AIEntity*, uint32_t name);
void change_look(AIEntity*, const void* look);                        // another model, which goes on with the animation
void switch_effects(AIEntity*, uint32_t on, uint32_t off);            // bits of the groups that the definition's directors belong to
void drop_model(AIEntity*, uint32_t unused);
void use_director_named(AIEntity*, uint32_t name);
int react_with(AIEntity*, uint32_t reactions_name);                   // 0: it has none of that name
void sentinel_frozen(void* damageable);                               // listens to its pool of cold
void thaw(AIEntity*);                                                 // the task of the frozen one ends with it
void end_breaking_out(AIEntity*);
} // namespace xmn::world
