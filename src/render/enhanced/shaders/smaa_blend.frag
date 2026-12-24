#define SMAA_INCLUDE_VS 0
#include "smaa.glsl"
#include "../smaa/SMAA.hlsl"
layout(XMN_TEX(0)) uniform sampler2D picture;
layout(XMN_TEX(1)) uniform sampler2D weights;
layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec4 v_offset;
layout(location = 0) out vec4 out_color;
void main() { out_color = vec4(SMAANeighborhoodBlendingPS(v_uv, v_offset, picture, weights).rgb, 1.0); }
