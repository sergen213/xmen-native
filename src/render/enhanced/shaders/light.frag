// Puts occlusion, contact shadows, bounced light and reflections into the opaque scene. Written so that the target is blended as
// `colour + target * alpha`: every sample of a multisampled target keeps its own colour, and pixels without a change are left out.
#include "frame.glsl"
#include "tone.glsl"
layout(XMN_UBO(1), std140) uniform Parameters { float occlusion, contact, bounce, reflections, shadows; } parameters; // strengths, 0 = off
layout(XMN_TEX(0)) uniform sampler2D distance_tex;
layout(XMN_TEX(1)) uniform sampler2D normal_tex;
layout(XMN_TEX(2)) uniform sampler2D scene_tex;
layout(XMN_TEX(3)) uniform sampler2D material_tex;
layout(XMN_TEX(4)) uniform sampler2D occlusion_tex;
layout(XMN_TEX(5)) uniform sampler2D contact_tex;
layout(XMN_TEX(6)) uniform sampler2D bounce_tex;
layout(XMN_TEX(7)) uniform sampler2D reflect_tex;
layout(XMN_TEX(8)) uniform sampler2D shadow_tex;
#include "mirror.glsl"
layout(location = 0) out vec4 out_color;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    float z = texelFetch(distance_tex, p, 0).r;
    if (background(z)) discard;
    // The game mixes its fog into the colours: take it out, change the light of the surface, and put it back.
    float clear = 1.0 - clamp((z - frame.fog.x) * frame.fog.y, 0.0, 1.0);
    if (clear < 0.02) discard;
    vec3 was = texelFetch(scene_tex, p, 0).rgb, mist = frame.fog_color.rgb * (1.0 - clear), bare = clamp((was - mist) / clear, 0.0, 1.0), light = expand(bare);
    // Four neighbours of the half-size pictures; those of another surface count little.
    float occlusion = 0.0, contact = 0.0, weights = 0.0;
    vec3 bounced = vec3(0.0);
    vec4 mirrored = vec4(0.0);
    ivec2 last = textureSize(distance_tex, 1) - 1;
    for (int i = 0; i < 4; ++i) {
        ivec2 o = ivec2(i & 1, i >> 1), q = min((p >> 1) + o, last);
        vec2 b = mix(1.0 - vec2(p & 1) * 0.5, vec2(p & 1) * 0.5, vec2(o));
        float w = b.x * b.y * max(1.0 - abs(texelFetch(distance_tex, q, 1).r - z) / z * 24.0, 0.002) + 1e-6;
        if (parameters.occlusion > 0.0) occlusion += texelFetch(occlusion_tex, q, 0).r * w;
        if (parameters.contact > 0.0) contact += texelFetch(contact_tex, q, 0).r * w;
        if (parameters.bounce > 0.0) bounced += texelFetch(bounce_tex, q, 0).rgb * w;
        if (parameters.reflections > 0.0) mirrored += texelFetch(reflect_tex, q, 0) * w;
        weights += w;
    }
    vec3 is = light;
    if (parameters.occlusion > 0.0) {
        // Only light from all around is hidden. How much of a pixel's light that is, the game does not say; bright surfaces are
        // likely lit directly.
        float share = parameters.occlusion * (1.0 - 0.6 * smoothstep(0.35, 0.9, luma(bare)));
        is *= mix(1.0, min(occlusion / weights * 1.02, 1.0), share);
    }
    if (parameters.contact > 0.0) is *= mix(1.0, contact / weights, parameters.contact);
    if (parameters.shadows > 0.0) is *= mix(1.0, texelFetch(shadow_tex, p, 0).r, 0.92);
    if (parameters.bounce > 0.0) {
        // The colour of the surface is hidden in its own light: take the hue, and call dark what is much darker than middle grey.
        vec3 surface = max(light, 0.0) / max(most(light), 0.18) * 0.6;
        is += surface * bounced / weights * parameters.bounce;
    }
    if (parameters.reflections > 0.0 && mirrored.a > 0.0) {
        vec3 n = decode_normal(texelFetch(normal_tex, p, 0).xy);
        vec2 mirror = mirror_of(p, z, n);
        float share = fresnel(mirror.x, mirror.y, clamp(dot(n, -normalize(view_at(vec2(p) + 0.5, z))), 0.0, 1.0)) * parameters.reflections;
        mirrored /= weights;
        is = is * (1.0 - share * mirrored.a) + mirrored.rgb * share;
    }
    vec3 now = min(was + (compress(is) - compress(light)) * clear, 1.0);
    if (all(lessThan(abs(now - was), vec3(0.4 / 255.0)))) discard;
    vec3 ratio = now / max(was, vec3(1e-4));
    float keep = clamp(min(ratio.r, min(ratio.g, ratio.b)), 0.0, 1.0);
    out_color = vec4(max(now - was * keep, 0.0), keep);
}
