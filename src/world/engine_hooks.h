#pragma once
// What the engine asks of the game when the program starts and ends, and a log of how long each step took.
#include "world/original.h"

namespace xmn::world {
int install_memory_hooks();                                // for the parts that take memory by themselves
void* hook_allocate(uint32_t bytes);
void* hook_allocate_aligned(uint32_t alignment, uint32_t bytes);
void* hook_allocate_zeroed(uint32_t count, uint32_t bytes);
void hook_release(void*);
void* hook_resize(void*, uint32_t bytes);
int begin_program(uint32_t count, addr words);             // of the command line
int finish_program();
// The picture that shows while everything loads; in the language of the player.
void choose_first_picture(addr* file, uint32_t* width, uint32_t* height, uint32_t* depth);

struct StepLog {
    static constexpr uint32_t kRoom = 0x2000;
    uint32_t count, runs, ends;                            // ends: clock time
    char file[0x80];

    static void start(const char* file, float seconds);    // 0 seconds: until there is no more room
    static void finish();
    static void add(float dt);
};
} // namespace xmn::world
