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
int damage_entity(addr damage_interface, Damage*, uint32_t result);
int react_to_damage(AIEntity*, ReactionSet*, const Damage*, uint32_t shown); // 1: it has a task for it
void show_ice(AIEntity*, const Damage*);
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
int occupy_place(AIEntity*, Vec* to, uint32_t place);      // where it arrives by teleport, at its target; 0: it stays

// ---- entity_create.cpp
struct EntitySource {                                      // what the spawner wants
    uint32_t scene_object[6], spawner, path, target;
    uint32_t way;                                          // name of its home place
    uint32_t order_flag_1;
    Ptr<AIDefinition> definition;
    uint32_t spawner_itself, team, setting_5c;
};
static_assert(offsetof(EntitySource, definition) == 0x2c);
AIEntity* construct_entity(AIEntity*, const char* name, const void* source);
AIEntity* create_entity(const char* name, const void* source);
void destruct_entity(AIEntity*);
void create_weapons(AIEntity*, void* list);
int collect_bone(addr, addr bone, void* context);

// ---- entity_looks.cpp
uint32_t play_animation(AIEntity*, const uint32_t* animation, float blend, uint32_t flags, addr done, uint32_t who);
void move_with_animation(AIEntity*, addr model, uint32_t unknown, uint32_t run, float time);
void turn_by_rotation(AIEntity*, const Vec* rotation, uint8_t at_once, uint32_t unknown);
void turn_bone(AIEntity*, uint32_t bone, float most_yaw, float most_pitch, const Vec* at, Vec* turn, uint32_t jumps, float speed, uint32_t update);
void turn_head(AIEntity*);
void turn_spine(AIEntity*);
void create_cloth(AIEntity*);
void pose_bones(AIEntity*);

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
void keep_off_others(AIEntity*, Vec* push);         // defined with the queries of the world, aiming.cpp
void forget_ignored(addr proxy, addr collidable);
void set_fixed(AIEntity*, uint32_t moves);
addr has_place(AIEntity*, const Vec* place, uint32_t by_shape, void* without);
void move_by_hand(AIEntity*, float dt);

// ---- entity_body.cpp
void create_bone_bodies(AIEntity*);
uint32_t bone_body_count(AIEntity*);
void move_bone_bodies(AIEntity*, float dt);
void set_ragdoll(AIEntity*, uint8_t on);
void create_proxy(AIEntity*);
void step_proxy(AIEntity*, float dt);
void update_physics(AIEntity*, float dt);
void destroy_physics(AIEntity*);
void limit_slopes(addr listener, addr, void* input);
} // namespace xmn::world
