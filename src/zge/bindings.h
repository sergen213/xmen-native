#pragma once
#include "port/port.h"
#include <span>
#include <vector>

namespace xmn::zge {
char* format_in_turn(const char* format, guest::addr values); // into one of four places, which are used in turn
std::vector<std::span<const port::Binding>> bindings();    // one table for each group of functions: the engine
std::vector<std::span<const port::Binding>> base_bindings();
std::vector<std::span<const port::Binding>> entity_bindings();
std::vector<std::span<const port::Binding>> start_bindings();
std::vector<std::span<const port::Binding>> xml_bindings();
std::vector<std::span<const port::Binding>> animation_bindings();
std::vector<std::span<const port::Binding>> file_bindings();
std::vector<std::span<const port::Binding>> frame_bindings();
std::vector<std::span<const port::Binding>> component_bindings();
std::vector<std::span<const port::Binding>> director_bindings();
std::vector<std::span<const port::Binding>> light_bindings();
std::vector<std::span<const port::Binding>> engine_bindings();
std::vector<std::span<const port::Binding>> physics_bindings();
std::vector<std::span<const port::Binding>> zone_bindings();
std::vector<std::span<const port::Binding>> model_bindings();
std::vector<std::span<const port::Binding>> object_bindings();
std::vector<std::span<const port::Binding>> geometry_bindings();
std::vector<std::span<const port::Binding>> emitter_bindings();
std::vector<std::span<const port::Binding>> material_bindings();
std::vector<std::span<const port::Binding>> shader_bindings();
std::vector<std::span<const port::Binding>> xbox_material_bindings();
std::vector<std::span<const port::Binding>> drawable_bindings();
std::vector<std::span<const port::Binding>> scene_bindings();
std::vector<std::span<const port::Binding>> sound_bindings();
std::vector<std::span<const port::Binding>> effect_order_bindings();
std::vector<std::span<const port::Binding>> property_bindings();
std::vector<std::span<const port::Binding>> path_bindings();
std::vector<std::span<const port::Binding>> token_bindings();
std::vector<std::span<const port::Binding>> octree_bindings();
std::vector<std::span<const port::Binding>> cloth_bindings();
std::vector<std::span<const port::Binding>> library_bindings();
std::vector<std::span<const port::Binding>> loading_bindings();
std::vector<std::span<const port::Binding>> d3dx_bindings();
std::vector<std::span<const port::Binding>> texture_bindings();
}
