#define SMAA_INCLUDE_VS 0
#include "smaa.glsl"
#include "../smaa/SMAA.hlsl"
layout(XMN_TEX(0)) uniform sampler2D edges;
layout(XMN_TEX(1)) uniform sampler2D area_table;
layout(XMN_TEX(2)) uniform sampler2D search_table;
layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec4 v_offset[3];
layout(location = 4) in vec2 v_pixel;
layout(location = 0) out vec4 out_weights;
void main() { out_weights = SMAABlendingWeightCalculationPS(v_uv, v_pixel, v_offset, edges, area_table, search_table, vec4(0.0)); }
