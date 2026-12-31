#pragma once
// Whom an attack hits and in which direction: used by enemies, projectiles and heroes alike.
#include "world/ai_task.h"
#include "world/geometry.h"
#include "zge/scene.h"

namespace xmn::world {
void level_basis(Matrix* to, const Vec* forward);          // like basis_along(), but the direction ahead is computed again from the other two; leaves up.w and the position
void basis_with_up(Matrix* to, const Vec* up);             // stands on a surface
void random_place_around(Vec* to, const Vec* center, float radius);
void face(void* entity, const Vec* place, uint32_t level);
// Turns a direction towards another one by so many degrees at most. 1: not there yet.
int turn_towards(Vec* to, const Vec* from, const Vec* towards, float degrees);
void rotate_about(Vec* to, const Vec*, const Vec* axis, float degrees);
struct Shot { Vec target, velocity, from; float speed; };  // of what is shot at; speed 0: the shot is there at once
void lead_target(const Shot*, Vec* to);                    // where to aim at
int is_on_screen(const Vec* place);
x87 follow_path(addr path, const Vec* place, uint32_t* segment, Vec* last_place, float jump); // how far along; searches anew after a jump

struct TouchedPlaces {                                     // hkAllCdBodyPairCollector: collects what a shape touches; on the stack
    addr table;
    uint8_t stops, unknown_05[3];                          // stops: nothing more is wanted
    struct Item { uint32_t unknown_00[2]; addr place; uint32_t unknown_0c; };
    Ptr<Item> items;
    int32_t count;
    uint32_t room;
    Item own[16];

    static void construct(TouchedPlaces*);
    static void destruct(TouchedPlaces*);
};
static_assert(sizeof(TouchedPlaces) == 0x114);
void* entity_of_place(addr shape_place);
using Accepts = addr;                                      // uint8_t(void* entity, void* context). 0: this one ends the search
struct Choice { enum By : uint32_t { Nearest, Straightest }; enum What : uint32_t { Enemies = 1, Destructibles = 2, Buttons = 4, Seen = 0x200 }; };
void* choose_victim(const Vec* eye, const Vec* direction, float range, float degrees, uint32_t by, uint32_t what, float* distance, void* without, Accepts, void* context);
// Is there something within `length` of `from` that way? `to` gets the place. `entity` does not stand in the way of its own ray.
uint8_t is_blocked(const Vec* from, const Vec* direction, float length, uint32_t phantoms_too, Vec* to, const void* entity);
void* find_victim(const Vec* eye, const Vec* direction, float range, float degrees, uint32_t by, uint32_t what, float* distance, void* without);
void* find_accepted(const Vec* eye, const Vec* direction, float range, float degrees, void* without, Accepts, void* context);
void* nearest_enemy_in_view(void* viewer, const Vec* place, float radius, float height, float degrees, Accepts, void* context);
void explode(const Vec* center, float radius, Damage*, float force, uint32_t hurts_owner, uint32_t force_fades, uint32_t damage_fades);
// Nothing is in the way in this box. With by_shape bodies that never move count as well, and what touches the shape exactly.
int room_in_physics(const void* box, uint32_t filter, uint32_t by_shape, const void* shape_place, void* without);

struct Push {                                              // of a damage; see clear_push()
    Vec place, force;
    addr touched;
    uint32_t unknown_24[3];
    Vec direction;
    int32_t always_minus_1;
    uint32_t unknown_44[3];
};
static_assert(sizeof(Push) == 0x50 && offsetof(Push, direction) == 0x30);
Impact* construct_impact(Impact*);
void* clear_push(void* push);                              // of a damage
const char* file_name(const char* path);
addr play_director(uint32_t name, uint32_t stays);
addr mesh_of_model(zge::SceneObject*);
void* emitter_of_object(zge::SceneObject*);
} // namespace xmn::world
