#pragma once
// Slots of the class tables of the heroes and of the other heroes' classes (Storm, Pyro) that no mission of the campaign calls.
#include "heroes/hero.h"
#include "zge/animation.h"

namespace xmn::heroes {
struct Iceman;
struct Nightcrawler;
struct Wolverine;

// ---- all characters
void update_cloths(Hero*, float seconds);
void play_by_name(Hero*, const char* animation, uint32_t blend, uint32_t flags, uint32_t stepped, uint32_t context, uint32_t blend_name, uint32_t);
void left_hold_place(Hero*, Vector* to);                 // between slot 33 and the fingers of the left hand
void revive_at_start(Hero*);                             // full health, at his spawn point, without what flies
void lose_all_health(Hero*, uint32_t);

// ---- single heroes
uint32_t iceman_target(Iceman*);                         // slot 48: of the list of his targets, its slot 23
uint32_t teleport_target_value(Nightcrawler*);           // slot 50: slot 1 of what slot 48 gives; 0 without one
uint32_t shows_no_combo(const Nightcrawler*);            // in the eleventh action of attacking without a running combo
uint32_t is_in_action_102(const Wolverine*);             // moving
uint32_t is_in_a_dive(const Wolverine*);
uint32_t of_stance(Wolverine*, uint32_t stance);         // 0: which one it is; else the number if it is it
void lose_all_health_and_maximum(Wolverine*, uint32_t);
void add_fury(Wolverine*, float percent);

// ---- Storm and Pyro as they stand in a level
void restart_storm_animation(uint8_t* storm, const zge::Animation*);
uint32_t storm_aim_place(uint8_t* storm, Vector* to);    // of her target; 0: she has none
uint32_t health_is_gone(const uint8_t* part);            // of the part at 0x70
uint32_t leave_game(void* entity, uint32_t);             // at the next collection
} // namespace xmn::heroes
