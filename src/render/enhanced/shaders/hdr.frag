// The game's finished picture, interface included, as the signal of an HDR10 display (PQ, BT.2020). Where the interface covers the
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
    vec3 nits = pow(c, vec3(2.2)) * parameters.paper_white * brighter;
    nits = mat3(0.6274, 0.0691, 0.0164, 0.3293, 0.9195, 0.0880, 0.0433, 0.0114, 0.8956) * nits; // BT.709 to BT.2020
    vec3 y = pow(clamp(nits / 10000.0, 0.0, 1.0), vec3(0.1593017578125));
    out_color = vec4(pow((0.8359375 + 18.8515625 * y) / (1.0 + 18.6875 * y), vec3(78.84375)), 1.0);
}
