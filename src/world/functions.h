#pragma once
// Two small kinds of entities: a function of the program that scripts can call, and the numbers of a level.
#include "world/original.h"
#include "zge/entity.h"

namespace xmn::world {
struct Function : zge::Entity {                            // xmenFunction
    addr text;                                             // its parameter, on the heap
    addr code;
    uint32_t message;                                      // the one that calls it, too

    static void create_memory();
    static void destroy_memory();
    static Function* create(const char* name);
    static Function* destroy(Function*, uint32_t with_memory);
    static int receive(Function*, uint32_t name, void* data);
};
static_assert(sizeof(Function) == 0x34);
struct Globals : zge::Entity {
    static Globals* create(const char* name, const zge::EntitySource*);
    static void destroy(Globals*);
    static void read();
};
static_assert(sizeof(Globals) == 0x28);
} // namespace xmn::world
