// Rays through the solid draws of the picture, in view space.
layout(XMN_TLAS) uniform accelerationStructureEXT ray_scene;
layout(XMN_SSBO(3), std430) readonly buffer RayColors { vec4 ray_colors[]; };   // average of each mesh, display values
const uint kEverything = 0xffu;
bool blocked(vec3 from, vec3 to, float reach, uint mask) {
    rayQueryEXT q;
    rayQueryInitializeEXT(q, ray_scene, gl_RayFlagsOpaqueEXT | gl_RayFlagsTerminateOnFirstHitEXT, mask, from, 0.0, to, reach);
    while (rayQueryProceedEXT(q)) {}
    return rayQueryGetIntersectionTypeEXT(q, true) != gl_RayQueryCommittedIntersectionNoneEXT;
}
// Distance to the nearest thing, or -1; mesh: its number.
float nearest(vec3 from, vec3 to, float reach, out int mesh) {
    rayQueryEXT q;
    rayQueryInitializeEXT(q, ray_scene, gl_RayFlagsOpaqueEXT, kEverything, from, 0.0, to, reach);
    while (rayQueryProceedEXT(q)) {}
    mesh = 0;
    if (rayQueryGetIntersectionTypeEXT(q, true) == gl_RayQueryCommittedIntersectionNoneEXT) return -1.0;
    mesh = rayQueryGetIntersectionInstanceCustomIndexEXT(q, true);
    return rayQueryGetIntersectionTEXT(q, true);
}
vec3 across(vec3 n, float part, float turn) {       // directions as light from everywhere arrives
    vec3 side = normalize(cross(n, abs(n.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0)));
    float r = sqrt(part), a = turn * 2.0 * kPi;
    return side * (cos(a) * r) + cross(n, side) * (sin(a) * r) + n * sqrt(1.0 - part);
}
