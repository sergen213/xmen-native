#define SMAA_INCLUDE_PS 0
#include "smaa.glsl"
#include "../smaa/SMAA.hlsl"
layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec4 v_offset;
void main() {
    v_uv = vec2(float((VERTEX_INDEX & 1) * 2), float(VERTEX_INDEX & 2));
    gl_Position = vec4(v_uv.x * 2.0 - 1.0, 1.0 - v_uv.y * 2.0, 0.5, 1.0);
    SMAANeighborhoodBlendingVS(v_uv, v_offset);
}
