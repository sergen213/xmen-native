#pragma once
// The single behaviours. Where a class has no function of its own here it uses the one of Behavior.
#include "world/behavior_tree.h"

namespace xmn::world {
#define XMN_START(name) void name##_start(Behavior*, BehaviorTree*, float dt)
#define XMN_CAN_START(name) int name##_can_start(Behavior*, BehaviorTree*, float dt)
#define XMN_UPDATE(name) void name##_update(Behavior*, BehaviorTree*, float dt)
#define XMN_CONDITION(name) int name##_condition(BehaviorTree*, BehaviorSettings*, uint32_t node)
// ---- behavior_move.cpp: walking and flying
void advance_reset(Behavior*); XMN_CONDITION(advance); XMN_CAN_START(advance); XMN_START(advance); XMN_UPDATE(advance);
XMN_CONDITION(advance_to_melee); XMN_START(advance_to_melee);
void play_task_update(Behavior*, BehaviorTree*, float);
XMN_CAN_START(circle); XMN_START(circle);
XMN_CONDITION(combat_adjust); XMN_CAN_START(combat_adjust); XMN_START(combat_adjust);
XMN_CAN_START(combat_move); XMN_START(combat_move);
int combat_move_running(Behavior*);
XMN_CONDITION(melee_backout); XMN_START(melee_backout);
XMN_CONDITION(flee); XMN_CAN_START(flee); XMN_START(flee);
XMN_CONDITION(fly); XMN_CAN_START(fly); XMN_START(fly);
XMN_CONDITION(fly_down); XMN_START(fly_down);
XMN_CONDITION(fly_up); XMN_START(fly_up);
XMN_START(melee_continuous);
XMN_CONDITION(set_director_set); XMN_CONDITION(set_move_to_point);
XMN_CONDITION(fly_vreg); XMN_START(fly_vreg);
int not_long_active(const BehaviorSettings*, const BehaviorRecord*);
int sector_of(const Vec* middle, const Vec* place, int four_only); // which eighth of the circle around `middle` a place is in; 0: towards z, then clockwise
int target_sector(Behavior*); int own_sector(Behavior*); void place_in_sector(Behavior*, int sector, float radius, Vec*); addr choose_guard_place(Behavior*);
void guard_point_reset(Behavior*); XMN_CONDITION(guard_point); XMN_CAN_START(guard_point); XMN_START(guard_point);
XMN_CONDITION(move_to_start); XMN_START(move_to_start); void move_to_start_end(Behavior*);
void pace_walk(Behavior*); XMN_CAN_START(pace); int pace_running(Behavior*); XMN_START(pace); XMN_UPDATE(pace);
XMN_CAN_START(patrol); XMN_START(patrol);
void forget_place_reset(Behavior*);                        // Ambush, MeleeAttack, Search
XMN_CONDITION(search); XMN_START(search); void search_finish(Behavior*);
XMN_CONDITION(outside_leash); XMN_CONDITION(inside_leash); XMN_CONDITION(target_inside_leash);

// ---- behavior_combat.cpp: attacks, cover, defence
XMN_CONDITION(combat); XMN_CONDITION(attack); XMN_CONDITION(attack_object);
XMN_CONDITION(not_foe_recoiling);
XMN_CONDITION(advance_to_cover); XMN_CAN_START(advance_to_cover); XMN_START(advance_to_cover);
XMN_UPDATE(advance_to_cover); void advance_to_cover_finish(Behavior*);
XMN_CONDITION(ambush); XMN_CAN_START(ambush); XMN_START(ambush); void ambush_end(Behavior*);
int blocking_running(Behavior*); XMN_CAN_START(blocking); XMN_START(blocking);
XMN_CAN_START(blocking_parent); void blocking_parent_allow(Behavior*); void blocking_parent_finish(Behavior*);
XMN_CAN_START(evade); XMN_START(evade); void evade_finish(Behavior*);
void fire_from_cover_reset(Behavior*); XMN_CONDITION(fire_from_cover); int fire_from_cover_running(Behavior*); XMN_CAN_START(fire_from_cover);
XMN_START(fire_from_cover); void fire_from_cover_end(Behavior*);
XMN_CAN_START(magic_attack); XMN_START(magic_attack);
XMN_CONDITION(melee_attack); XMN_START(melee_attack); void melee_attack_end(Behavior*);
XMN_START(attack); XMN_START(attack_object); XMN_START(combat); int blocking_message(Behavior*, Message*);
XMN_CAN_START(jump_to); XMN_START(jump_to); void jump_to_reset(Behavior*); int jump_to_message(Behavior*, Message*);
int jump_to_place(Behavior*, const Vec* place);
XMN_CAN_START(block_breaker); XMN_START(block_breaker); void block_breaker_finish(Behavior*);
XMN_CAN_START(counter); XMN_START(counter); int counter_message(Behavior*, Message*); void counter_update(Behavior*, BehaviorTree*, float dt);
void counter_finish(Behavior*); int task_goes_on(Behavior*);
XMN_CONDITION(block_breaker); void counted_attack_reset(Behavior*); void named_melee_attack_end(Behavior*);
XMN_CAN_START(strong_melee); XMN_START(heavy_melee); XMN_START(quick_melee); void heavy_melee_finish(Behavior*);
void range_attack_reset(Behavior*); XMN_CONDITION(range_attack); int range_attack_running(Behavior*); XMN_CAN_START(range_attack);
XMN_START(range_attack); void range_attack_end(Behavior*);
void vortex_reset(Behavior*); int vortex_running(Behavior*); XMN_CAN_START(vortex); XMN_START(vortex); XMN_UPDATE(vortex);

// ---- behavior_teleport.cpp
void teleport_move_reset(Behavior*); XMN_CONDITION(teleport_move); XMN_CONDITION(teleport_evade);
XMN_CAN_START(teleport_move); int teleport_move_running(Behavior*); XMN_START(teleport_move); XMN_UPDATE(teleport_move); void teleport_move_finish(Behavior*);
XMN_START(teleport_evade); void teleport_evade_finish(Behavior*);
CoverNode* choose_teleport_place(Behavior*, int also_seen, int only_closer);
CoverNode* choose_evade_place(Behavior*, int also_seen, int);
CoverNode* teleport_place_named(Behavior*, uint32_t name);
void teleport_to_place(Behavior*, TaskRunner*);
XMN_CAN_START(teleport_attack); int teleport_attack_running(Behavior*); XMN_START(teleport_attack); XMN_UPDATE(teleport_attack);
void teleport_attack_finish(Behavior*); void teleport_attack_end(Behavior*);

// ---- behavior_other.cpp: idling, animations, impulses
XMN_START(despawn); XMN_START(idle); XMN_CAN_START(survival); XMN_CONDITION(state);
void place_flag_reset(Behavior*); XMN_START(play_anim); XMN_UPDATE(play_anim); int play_anim_message(Behavior*, Message*);
XMN_CONDITION(shield_down); XMN_CONDITION(target_unknown_10);
XMN_CAN_START(message_activated); int message_activated_message(Behavior*, Message*);
XMN_CAN_START(delayed_routing); int delayed_routing_message(Behavior*, Message*);
XMN_CAN_START(evade_state_off);
XMN_CONDITION(send_activation); XMN_CONDITION(send_deactivation); XMN_CONDITION(change_state); XMN_CONDITION(set_mask_bit); XMN_CONDITION(clear_mask_bit);
XMN_CONDITION(send_script_message); XMN_CONDITION(reset_times_played); XMN_CONDITION(call_check); XMN_CONDITION(set_variable); XMN_CONDITION(check_variable);
XMN_CONDITION(set_vulnerable);

// ---- behavior_multiman.cpp
XMN_CONDITION(create_phantoms); XMN_CONDITION(play_effect);
#undef XMN_START
#undef XMN_CAN_START
#undef XMN_UPDATE
#undef XMN_CONDITION
} // namespace xmn::world
