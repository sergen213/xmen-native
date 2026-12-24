// Mirrors FrameBlock in geometry.h. View space: x right, y up, z = distance along the view axis.
layout(XMN_UBO(0), std140) uniform FrameBlock {
    vec4 size;              // width, height, 1 / width, 1 / height
    vec4 unproject;         // view.xy = (pixel * xy + zw) * distance
    vec4 project;           // pixel = view.xy / distance * xy + zw
    vec4 depth_scale;       // distance = x / (depth - y); z: metre; w: seconds
    mat4 world_from_view;   // directions
    mat4 previous_pixel;
    vec4 jitter;
    vec4 up;                // in view space; w: material_tex is there
    vec4 fog;               // distance where it starts, 1 / (end - start)
    vec4 fog_color;         // display colour
    uvec4 counts;           // number of the picture, lights, tone curve, previous_pixel is valid
} frame;

const float kPi = 3.14159265;
const float kBackground = 60000.0;  // distance where nothing was drawn; fits a half float
#define METRE frame.depth_scale.z

bool background(float distance) { return distance > 50000.0; }
vec3 view_at(vec2 pixel, float distance) { return vec3(pixel * frame.unproject.xy + frame.unproject.zw, 1.0) * distance; }
vec2 pixel_of(vec3 view) { return view.xy / view.z * frame.project.xy + frame.project.zw; }
ivec2 inside(ivec2 p) { return clamp(p, ivec2(0), ivec2(frame.size.xy) - 1); }
bool inside_picture(vec2 pixel) { return all(greaterThanEqual(pixel, vec2(0.0))) && all(lessThan(pixel, frame.size.xy)); }
// Where the point was in the picture before, in pixels.
vec2 previous_at(vec3 view) { vec4 h = frame.previous_pixel * vec4(view, 1.0); return h.w > 0.0 ? h.xy / h.w : vec2(-1e6); }

vec2 encode_normal(vec3 n) {
    n /= abs(n.x) + abs(n.y) + abs(n.z);
    return n.z >= 0.0 ? n.xy : (1.0 - abs(n.yx)) * mix(vec2(-1.0), vec2(1.0), greaterThanEqual(n.xy, vec2(0.0)));
}
vec3 decode_normal(vec2 e) {
    vec3 n = vec3(e, 1.0 - abs(e.x) - abs(e.y));
    if (n.z < 0.0) n.xy = (1.0 - abs(n.yx)) * mix(vec2(-1.0), vec2(1.0), greaterThanEqual(n.xy, vec2(0.0)));
    return normalize(n);
}

float still_noise(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }
// The 16 different values of a square of 4 x 4 pixels, which smooth.comp averages.
const float kOrder[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);
float pattern(ivec2 p) { return (kOrder[(p.y & 3) * 4 + (p.x & 3)] + 0.5) / 16.0; }
float most(vec3 c) { return max(c.r, max(c.g, c.b)); }
float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
