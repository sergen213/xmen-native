#pragma once
// What hangs on things and moves along: the link and the list of those that hang ("VFXLink", "VFXAttache"), the containers that give
// the place of an object, of a point that an object has, or of a bone ("ZAttacheContainer" and its kinds), and the heap of effects.
#include "effects/effect.h"

namespace xmn::effects {
struct Container : PlaceGiver {                            // unknown_04: its first byte holds the flag kOwnMatrix
    static constexpr uint32_t kOwnMatrix = 1;
    uint32_t always_1;
    zge::Link link;                                        // in the list of all containers
    addr object;                                           // zge::SceneObject*; with kOwnMatrix a zge::Matrix of its own
    addr holder;                                           // +1c, of the kinds: the object that was asked
    addr callback, context;                                // +20: tells that the object goes away
    uint32_t bone_part;                                    // +28, only of the kind for bones: zge::ModelPart*

    static Container* construct(Container*, addr object, addr callback, addr context);
    static Container* create_for_child(Container*, uint32_t name, addr callback, addr context); // 0: no such object or bone
    static void destruct(Container*);
    static Container* release_at_point(Container*, uint32_t how);
    static Container* release_at_bone(Container*, uint32_t how);
    static void let_go_of_object(Container*);              // keeps the last place in a matrix of its own
    static void get_matrix(Container*, zge::Matrix* to, uint32_t);
    static void get_matrix_of_bone(Container*, zge::Matrix* to, uint32_t);
    static void get_place(Container*, zge::Vector* to, uint32_t);          // of that matrix
    static void get_place_of_bone(Container*, zge::Vector* to, uint32_t);
};
static_assert(offsetof(Container, object) == 0x18 && offsetof(Container, bone_part) == 0x28);
void destruct_link(HolderLink*);
void destruct_place_giver(PlaceGiver*);                    // lets go of all that hang on it
uint32_t forget_containers_of(zge::SceneObject*);          // when it goes away; 0: it had none

void* allocate_part_memory(uint32_t bytes, uint32_t line, addr file);       // in the heap of effects
void release_part_memory(void*);
void* allocate_definition_memory(uint32_t bytes, uint32_t line, addr file); // in the heap of the engine
void release_definition_memory(void*);
void set_heap_size(uint32_t bytes);                        // of effects, before it starts
void start_heap();
void end_heap();
} // namespace xmn::effects
