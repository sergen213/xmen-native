#pragma once
// What the tables of effects do that no mission of the campaign asks for: the ends of the small classes, the numbers that a rule gives
// to an effect, and the places that a container gives as three numbers.
#include "effects/definitions.h"
#include "effects/effect.h"
#include "effects/parts.h"
#include "zge/containers.h"

namespace xmn::effects {
struct EffectNumbers : Modifier {                          // kind 1: numbers by name, at most ten
    zge::HashTable numbers;                                // 10
};
struct EffectNumber {
    addr table;
    zge::HashEntry entry;                                  // 04: its key is the name
    float value;
};
static_assert(offsetof(EffectNumbers, numbers) == 0x10 && offsetof(EffectNumber, value) == 0x14 && sizeof(EffectNumber) == 0x18);

EffectNumber* set_number(EffectNumbers*, uint32_t name, float value); // 0: there are ten already
void give_number(Effect*, uint32_t name, float value);                // to the effect and to what belongs to it
void tell_number(Part*, EffectNumber*);                               // to its element and those of its children
int tell_child_number(Part*, uint32_t, EffectNumber*);                // a visitor; always 1

void destruct_numbers(EffectNumbers*);                                // destroys each number, then the table
void* destroy_numbers(EffectNumbers*, uint32_t with_memory);
void* destroy_number(EffectNumber*, uint32_t with_memory);

void* destroy_targets(void*, uint32_t with_memory);                   // VFXData: the slot of its pool is free again
void* destroy_variable(void*, uint32_t with_memory);
void* destroy_holder_link(HolderLink*, uint32_t with_memory);
void* destroy_place_giver(PlaceGiver*, uint32_t with_memory);
void* destroy_container(PlaceGiver*, uint32_t with_memory);
void* destroy_function_instance(void*, uint32_t with_memory);
void* destroy_function_definition(void*, uint32_t with_memory);
void* destroy_definition_of(Definition*, uint32_t with_memory);
uint32_t differs_in_type(Definition*, Definition* other);
void forget_function_value(void* instance);                           // two numbers of it become 0

uint32_t second_of_definition(Part*);                                 // of a part's definition, the word at +0xc
uint32_t giver_of_link(HolderLink*);                                  // the word 0x14 in front of it
void* release_of_place(PlaceGiver*, uint32_t how);                    // of a part, from the table of its place
void* release_of_link(HolderLink*, uint32_t how);                     // of an effect, from the table of its link
void* release_of_giver(PlaceGiver*, uint32_t how);
} // namespace xmn::effects
