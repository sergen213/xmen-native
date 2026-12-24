// Mirrors GpuLight in lights.h; positions and directions in view space.
struct Light {
    vec4 position;          // w: range, 0 for a directional light
    vec4 color;             // linear; w: cosine of the inner cone
    vec4 direction;         // the way the light travels; w: cosine of the outer cone, below -1 for a point light
};
layout(XMN_SSBO(0), std430) readonly buffer Lights { Light lights[]; };

// Light that arrives at p, and the direction it comes from.
vec3 light_at(Light l, vec3 p, out vec3 to_light) {
    if (l.position.w <= 0.0) { to_light = -l.direction.xyz; return l.color.rgb; }
    vec3 d = l.position.xyz - p;
    float away = max(length(d), 1e-4), part = away / l.position.w;
    to_light = d / away;
    float window = clamp(1.0 - part * part * part * part, 0.0, 1.0), near = 0.1 * METRE;
    float strength = window * window * METRE * METRE / (away * away + near * near); // the colour is that at one metre
    if (l.direction.w >= -1.0) strength *= smoothstep(l.direction.w, l.color.w, -dot(to_light, l.direction.xyz));
    return l.color.rgb * strength;
}
