#pragma once
// The effects as a whole: the tables of their definitions and of the running ones, their textures, what happens to all of them in a
// step and at the end of a level.
#include "port/port.h"
#include <cstdint>

namespace xmn::zge { struct Texture; }

namespace xmn::effects {
struct Listed;                                          // an object on a list of what shall be destroyed
void destroy_listed(port::Ptr<Listed>* first);
void start_effects();                                   // their heap, tables and usual names
void end_effects();
void make_definition_vertices();                        // of all definitions, once there is memory for vertices
void set_effects_start_at_once(bool);                   // whether a new effect takes its first step at once; off while a level loads
void release_effects();                                 // all running ones, and the definitions that nothing else holds
void update_effects(float seconds);
zge::Texture* effect_texture(const char* path);         // in guest memory; from the effects' own store. 0: it cannot be read
void set_effect_speed(float);
void switch_effects_of(guest::addr model, uint32_t on); // the first one on each thing that hangs on the model
} // namespace xmn::effects
