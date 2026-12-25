#pragma once
// What happens to an enemy between its creation and its end.
#include "world/ai_task.h"
#include "world/entity.h"

namespace xmn::world {
// ---- entity_voice.cpp
void speak(AIEntity*, uint32_t task, uint32_t detail, uint32_t about); // what fits to the task, unless it says that already
void stop_speaking(AIEntity*);
void say(AIEntity*, uint32_t name);
void say_target_lost(AIEntity*);
int hears_teleport(AIEntity*, Entity* who);
int hears_arrival(AIEntity*, Entity* who);

// ---- entity_damage.cpp
struct ImpulseTask : TaskData { addr bone; uint32_t unused[3]; Vec impulse; };
static_assert(sizeof(ImpulseTask) == 0x30);
int damage_entity(addr damage_interface, Damage*, uint32_t unknown);
int react_to_damage(AIEntity*, ReactionSet*, const Damage*, uint32_t shown); // 1: it has a task for it
addr bone_at_height(AIEntity*, const Vec* place);

// ---- entity_message.cpp
uint32_t entity_message(AIEntity*, uint32_t name, void* data);

// ---- entity_life.cpp
void update_entity(AIEntity*, float dt);
void end_entity(AIEntity*);
void despawn_entity(AIEntity*, int now);
void show_health(AIEntity*);
void update_physics_orders(AIEntity*, float dt);
void next_turn();
int may_be_targeted(addr target_interface);
void place_weapons(AIEntity*);
void middle_place(AIEntity*, Vec* to);
void head_place(AIEntity*, Vec* to);
uint32_t animation_name(AIEntity*, const char* suffix);
void* own_animation(AIEntity*, const char* suffix);
addr start_effect(AIEntity*, uint32_t name, uint32_t follows);
void create_effects(AIEntity*);

// ---- entity_physics.cpp
void collides_with_ground(addr listener, const void* contact);
void collides_with_other(addr listener, addr mine, void* other, const void*);
void velocity_for_ground(addr listener, addr, const void* contact, Vec* to);
void phantom_touches(addr listener, void* contact);
void ragdoll_touches(AIEntity::RagdollListener*, const void* contact);
void ragdoll_leaves(AIEntity::RagdollListener*, const void* contact);
void after_spawn(AIEntity*);
void set_entity_velocity(AIEntity*, const Vec*, uint8_t at_once, uint8_t keeps_height);
void set_body_place(AIEntity*, const Vec*);
void collect_bodies(AIEntity*, void* array);
void set_ignores_heroes(AIEntity*, uint8_t on);
void forget_ignored(addr proxy, addr collidable);
void set_fixed(AIEntity*, uint32_t moves);
addr has_place(AIEntity*, const Vec* place, void* without, int);
void move_by_hand(AIEntity*, float dt);
} // namespace xmn::world
