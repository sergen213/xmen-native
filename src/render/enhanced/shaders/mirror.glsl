// What a pixel mirrors. x: share of light at a right angle, y: roughness; x = 0 where nothing is mirrored.
// The game says nothing about roughness. Unless its draws are recognised (material_tex), only floors are assumed to be a little
// smooth: even, level and near surfaces, with the reflection of any polished non-metal, 4 percent at a right angle.
vec2 mirror_of(ivec2 pixel, float z, vec3 n) {
    if (frame.up.w > 0.0) {
        vec4 known = texelFetch(material_tex, pixel, 0);
        if (known.a > 0.5) return known.rg;
    }
    float level = smoothstep(0.96, 0.99, dot(n, frame.up.xyz)) * (1.0 - smoothstep(20.0, 35.0, z / METRE));
    if (level <= 0.0) return vec2(0.0);
    for (int i = 0; i < 4; ++i) {
        ivec2 q = inside(pixel + ivec2((i & 1) * 2 - 1, (i & 2) - 1) * 5);
        level *= smoothstep(0.98, 0.995, dot(n, decode_normal(texelFetch(normal_tex, q, 0).xy)));
    }
    return vec2(0.04 * level, 0.25);
}
float fresnel(float share, float roughness, float cosine) { return share + (max(1.0 - roughness, share) - share) * pow(1.0 - cosine, 5.0) * step(1e-5, share); }
