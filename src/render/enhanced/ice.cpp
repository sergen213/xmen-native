#include "render/enhanced/ice.h"
#include <algorithm>

namespace xmn::render::enhanced {
std::string_view ice_declarations() {
    return R"(layout(XMN_UBO(7), std140) uniform XmnIce { vec4 size, unproject, project, up, fog, fog_color; uint lights; float metre; } xmn_ice;
layout(XMN_TEX(21)) uniform sampler2D xmn_scene;
layout(XMN_TEX(22)) uniform sampler2D xmn_scene_distance;
struct XmnLight { vec4 position, color, direction, falloff; };
layout(XMN_SSBO(2), std430) readonly buffer XmnLights { XmnLight xmn_lights[]; };
vec3 xmn_ice_color(vec3 frost, float grain) {
    float z = 1.0 / gl_FragCoord.w;                                     // the game's w is the distance along the view axis
    vec3 p = vec3(gl_FragCoord.xy * xmn_ice.unproject.xy + xmn_ice.unproject.zw, 1.0) * z, view = normalize(p);
    vec3 dx = dFdx(p), dy = dFdy(p), n = normalize(cross(dx, dy));
    if (dot(n, view) > 0.0) n = -n;
    // The pattern of the texture as small dents.
    float gx = dFdx(grain), gy = dFdy(grain);
    n = normalize(n - (gx * dx / max(dot(dx, dx), 1e-9) + gy * dy / max(dot(dy, dy), 1e-9)) * 0.03 * xmn_ice.metre);
    float cosine = clamp(-dot(n, view), 0.0, 1.0), edge = 0.02 + 0.98 * pow(1.0 - cosine, 5.0);
    // What is behind, bent by a slab of ice; things in front of the ice must not bleed in.
    vec2 bend = vec2(n.x, -n.y) * 0.05 * xmn_ice.metre * abs(xmn_ice.project.x) / z;
    vec2 at = clamp((gl_FragCoord.xy - bend) * xmn_ice.size.zw, vec2(0.001), vec2(0.999));
    if (textureLod(xmn_scene_distance, at, 0.0).r < z) at = gl_FragCoord.xy * xmn_ice.size.zw;
    vec3 behind = textureLod(xmn_scene, at, 0.0).rgb;
    float through = clamp((textureLod(xmn_scene_distance, at, 0.0).r - z) / xmn_ice.metre, 0.0, 1.0); // deep ice is darker and bluer
    behind *= mix(vec3(0.92, 0.98, 1.0), vec3(0.62, 0.84, 0.95), through);
    float cover = clamp(0.38 + 0.5 * grain, 0.0, 0.85);
    vec3 color = mix(behind, frost, cover);
    vec3 light = vec3(0.0);
    for (uint i = 0u; i < xmn_ice.lights; ++i) {
        XmnLight l = xmn_lights[i];
        vec3 to = -l.direction.xyz;
        float strength = 1.0;
        if (l.position.w > 0.0) {
            vec3 off = l.position.xyz - p;
            float away = max(length(off), 1e-4), part = away / l.position.w, d = max(away - l.falloff.w, 0.01);
            to = off / away;
            strength = clamp(1.0 - part * part * part * part, 0.0, 1.0) * min(1.0 / max(l.falloff.x + d * (l.falloff.y + d * l.falloff.z), 1e-4), 1.0);
        }
        float shine = pow(max(dot(n, normalize(to - view)), 0.0), 90.0);
        light += min(l.color.rgb, 1.5) * strength * shine;
    }
    // Reflected surroundings: pale above, dark below, as far as the edge shows them.
    float above = clamp(dot(reflect(view, n), xmn_ice.up.xyz) * 0.5 + 0.5, 0.0, 1.0);
    vec3 around = mix(vec3(0.05, 0.07, 0.1), vec3(0.55, 0.68, 0.78), above) * (0.25 + 0.75 * dot(frost, vec3(0.33)));
    color = mix(color, around, edge * 0.7) + light * 0.8;
    float clear = 1.0 - clamp((z - xmn_ice.fog.x) * xmn_ice.fog.y, 0.0, 1.0);
    return clamp(mix(xmn_ice.fog_color.rgb, color, clear), 0.0, 1.0);
}
)";
}
std::string_view ice_code() { return "    oC0.rgb = xmn_ice_color(oC0.rgb, dot(t0.rgb, vec3(0.33)));\n"; }

IceBlock ice_block(const FrameBlock& f) {
    IceBlock b{};
    std::copy_n(f.size, 4, b.size);
    std::copy_n(f.unproject, 4, b.unproject);
    std::copy_n(f.project, 4, b.project);
    std::copy_n(f.up, 4, b.up);
    std::copy_n(f.fog, 4, b.fog);
    std::copy_n(f.fog_color, 4, b.fog_color);
    b.lights = std::min(f.counts[1], 8u);
    b.metre = f.depth[2];
    return b;
}
} // namespace xmn::render::enhanced
