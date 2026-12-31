#pragma once
// The physics as a whole: started with each level, given a world for it, stepped once a frame, and asked for that world and for what
// stands behind the things it names.
#include "zge/bodies.h"

namespace xmn::zge {
int start_physics();                                     // the library, its memory, its error reports. Always 1
void end_physics();
int create_physics_world(addr choose_collisions);        // of a level. choose_collisions(filter) may be 0. 0: there is no world
void destroy_physics_world();
struct StepListeners;                                    // zhkSimulationManager: whoever wants to hear of each step
uint32_t create_step_listeners();                        // once; 0 without memory
StepListeners* destroy(StepListeners*, uint32_t release); // release & 1: its own memory too
void tell_before_step(float seconds);
void move_objects_to_bodies();                           // of the bodies that are awake
int step_physics(void*);                                 // the call of each frame. Always 1
void stop_physics();                                     // no more steps
void go_on_with_physics();
uint32_t physics_runs();
void* physics_world();                                   // hkpWorld, 0 without a level
addr collision_filter();                                 // hkpGroupFilter of the world
uint32_t is_inside_world(const Vector*);                 // 0 without a world
void set_error_reporter(ShapeUser*);                     // hkError; the library keeps one
PhysicsMemory* memory_of_physics();                      // hkMemory
void copy_to_physics(Vector* to, const Vector* from);    // the fourth number is 0
uint32_t flag_of(const uint8_t* flag);                   // hkBool
uint8_t* set_flag(uint8_t* flag, uint8_t value);
} // namespace xmn::zge
