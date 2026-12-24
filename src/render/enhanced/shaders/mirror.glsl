// What a pixel mirrors. x: share of light at a right angle, y: roughness; x = 0 where nothing is known to mirror.
vec2 mirror_of(ivec2 pixel) {
    vec4 known = texelFetch(material_tex, pixel, 0);
    return known.a > 0.5 ? known.rg : vec2(0.0);
}
float fresnel(float share, float roughness, float cosine) { return share + (max(1.0 - roughness, share) - share) * pow(1.0 - cosine, 5.0) * step(1e-5, share); }
