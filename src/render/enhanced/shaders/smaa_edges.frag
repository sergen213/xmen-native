#define SMAA_INCLUDE_VS 0
#include "smaa.glsl"
#include "../smaa/SMAA.hlsl"
layout(XMN_TEX(0)) uniform sampler2D picture;
layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec4 v_offset[3];
layout(location = 0) out vec4 out_edges;
void main() { out_edges = vec4(SMAAColorEdgeDetectionPS(v_uv, v_offset, picture), 0.0, 0.0); }
