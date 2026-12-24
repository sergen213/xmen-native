// Mirrors GpuLight in lights.h; positions and directions in view space.
struct Light {
    vec4 position;          // w: range, 0 for a directional light
    vec4 color;             // linear; w: cosine of the inner cone
    vec4 direction;         // the way the light travels; w: cosine of the outer cone, below -1 for a point light
    vec4 falloff;           // strength = 1 / (x + y d + z d^2), at most 1, d = distance - w
};
layout(XMN_SSBO(0), std430) readonly buffer Lights { Light lights[]; };

// Light that arrives at p, and the direction it comes from.
vec3 light_at(Light l, vec3 p, out vec3 to_light) {
    if (l.position.w <= 0.0) { to_light = -l.direction.xyz; return l.color.rgb; }
    vec3 off = l.position.xyz - p;
    float away = max(length(off), 1e-4), part = away / l.position.w;
    to_light = off / away;
    float window = clamp(1.0 - part * part * part * part, 0.0, 1.0), d = max(away - l.falloff.w, 0.01);
    float strength = window * window * min(1.0 / max(l.falloff.x + d * (l.falloff.y + d * l.falloff.z), 1e-4), 1.0);
    if (l.direction.w >= -1.0) strength *= smoothstep(l.direction.w, l.color.w, -dot(to_light, l.direction.xyz));
    return l.color.rgb * strength;
}
