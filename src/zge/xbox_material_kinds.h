#pragma once
// The functions of the kinds of materials, as their tables have them. Several kinds share most of them.
#include "zge/xbox_material.h"

namespace xmn::zge::kind {
enum Type : uint32_t { Distorts = 7 };
void begin(MaterialKind*);
void begin_two_layers(MaterialKind*);
void begin_particles(MaterialKind*);
void begin_distortion(MaterialKind*);
void end(MaterialKind*);
void end_two_layers(MaterialKind*);
void end_particles(MaterialKind*);
void end_distortion(MaterialKind*);
void set_alpha(MaterialKind*, Material*, uint32_t kind, uint32_t vertices, uint32_t first);
void set_alpha_cull(MaterialKind*, Material*, uint32_t kind, uint32_t vertices, uint32_t first);
void set_alpha_atten(MaterialKind*, Material*, uint32_t kind, uint32_t vertices, uint32_t first);
void set_material_alpha(MaterialKind*, Material*, uint32_t kind, uint32_t vertices, uint32_t first);
void set_iced(MaterialKind*, Material*, uint32_t kind, uint32_t vertices, uint32_t first);
void set_standard(MaterialKind*, Material*, uint32_t kind, uint32_t vertices, uint32_t first);
void set_particle(MaterialKind*, Material*, uint32_t kind, uint32_t vertices, uint32_t first);
void set_wave(MaterialKind*, Material*, uint32_t kind, uint32_t vertices, uint32_t first);
void set_ripple(MaterialKind*, Material*, uint32_t kind, uint32_t vertices, uint32_t first);
void begin_high_range(MaterialKind*);                   // HDR
void set_high_range(MaterialKind*, Material*, uint32_t kind, uint32_t vertices, uint32_t first);
void end_high_range(MaterialKind*);
void begin_ice_man(MaterialKind*);
void set_ice_man(MaterialKind*, Material*, uint32_t kind, uint32_t vertices, uint32_t first);
void draw_ice_man(MaterialKind*, const Material*, uint32_t kind, uint32_t vertices);
int write_ice_man(MaterialKind*, const Material*, ShaderKey); // always 0
uint32_t type_10(MaterialKind*);
uint8_t two_layers(MaterialKind*);
uint8_t three_layers(MaterialKind*);
uint32_t wave_features(MaterialKind*, const Material*);
void draw(MaterialKind*, const Material*, uint32_t kind, uint32_t vertices);
void draw_material_alpha(MaterialKind*, const Material*, uint32_t kind, uint32_t vertices);
void draw_particle(MaterialKind*, const Material*, uint32_t kind, uint32_t vertices);
int write_shader(MaterialKind*, const Material*, ShaderKey); // always 1, like all of these
int write_alpha_atten(MaterialKind*, const Material*, ShaderKey);
int write_material_alpha(MaterialKind*, const Material*, ShaderKey);
int write_chrome(MaterialKind*, const Material*, ShaderKey);
int write_wave(MaterialKind*, const Material*, ShaderKey);
int write_ripple(MaterialKind*, const Material*, ShaderKey);
int write_depth_shader(MaterialKind*, const Material*, ShaderKey);
int write_screen_shader(MaterialKind*, const Material*, ShaderKey);
void choose_no_pixels(MaterialKind*, const Material*, uint32_t kind, uint32_t vertices);
void choose_alpha_cull(MaterialKind*, const Material*, uint32_t kind, uint32_t vertices);
void choose_decal(MaterialKind*, const Material*, uint32_t kind, uint32_t vertices);
void choose_iced(MaterialKind*, const Material*, uint32_t kind, uint32_t vertices);
void choose_chrome(MaterialKind*, const Material*, uint32_t kind, uint32_t vertices);
} // namespace xmn::zge::kind
