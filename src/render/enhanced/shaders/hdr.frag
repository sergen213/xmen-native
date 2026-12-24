// The game's finished picture, interface included, as light: linear, 1.0 = 80 cd/m2. Where the interface covers the
// 3D scene, the colours differ from those the scene had, and the extra brightness of its highlights goes away with that.
layout(XMN_UBO(1), std140) uniform Parameters { float paper_white; int has_scene, has_gamma; } parameters;
layout(XMN_TEX(0)) uniform sampler2D picture;
layout(XMN_TEX(1)) uniform sampler2D scene;
layout(XMN_TEX(2)) uniform sampler2D gain;
layout(XMN_TEX(3)) uniform sampler2D gamma_ramp;
layout(location = 0) out vec4 out_color;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    vec3 c = texelFetch(picture, p, 0).rgb;
    float brighter = 1.0;
    if (parameters.has_scene != 0) {
        vec3 off = abs(c - texelFetch(scene, p, 0).rgb);
        brighter = mix(texelFetch(gain, p, 0).r, 1.0, smoothstep(0.02, 0.15, max(off.r, max(off.g, off.b))));
    }
    if (parameters.has_gamma != 0) for (int i = 0; i < 3; ++i) c[i] = texelFetch(gamma_ramp, ivec2(int(c[i] * 255.0 + 0.5), 0), 0)[i];
    out_color = vec4(pow(c, vec3(2.2)) * parameters.paper_white * brighter / 80.0, 1.0);
}
