#pragma once
// What the passes know about a picture besides its pixels.
#include "gpu/gpu.h"
#include <array>
#include <cstdint>
#include <span>

namespace xmn::render::enhanced {
using Vec3 = std::array<float, 3>;
using Matrix = std::array<float, 16>;              // D3DMATRIX: row vectors, v * M

struct Camera { Matrix view{}, projection{}; };

// Lights are never invented: without any, contact shadows and volumetrics do nothing.
struct Light {
    enum class Kind : uint8_t { Directional, Point, Spot };
    Kind kind = Kind::Point;
    Vec3 position{};                               // world space
    Vec3 direction{0, -1, 0};                      // the way the light travels; Directional and Spot
    Vec3 color{1, 1, 1};                           // linear, before it fades
    // Point and Spot: colour / (x + y d + z d^2), never above the colour, with d = distance - core, in units of the world.
    Vec3 falloff{0, 0, 1};
    float core = 0;
    float range = 10;                              // nothing is lit beyond
    float inner = 0.9f, outer = 0.8f;              // cosines of the cone of a Spot
};

struct Fog {                                       // linear, by distance along the view axis; display colour, as the game mixes it
    bool enabled = false;
    float start = 0, end = 1;
    Vec3 color{};
};

// A shadow map in a square of an atlas. Depth 0 to 1 from the light, as Direct3D has it.
struct ShadowTile {
    Matrix clip_from_world{};                      // row vectors: world * M, for the draws that cast
    std::array<float, 4> area{};                   // in the atlas: x, y, width, height in pixels
    Vec3 light{}, center{};                        // world space
    float radius = 1, near = 0, far = 1;           // of what casts; distances along the axis of the light
};
constexpr uint32_t kMostShadows = 16;
// Looks from the light at the sphere that holds everything that casts.
ShadowTile make_shadow_tile(Vec3 light, Vec3 center, float radius, std::array<float, 4> area);

// Solid geometry for ray tracing, in the shaders' view space. Null: this picture has none.
struct RayWorld { gpu::AccelerationStructure* scene = nullptr; gpu::Slice colors; };
constexpr uint8_t character_mask(size_t shadow) { return uint8_t(2u << shadow % 7); } // bit 0: everything else

struct SceneInput {
    gpu::Texture* color = nullptr;                 // as the game draws it: display gamma. Read and written
    gpu::Texture* depth = nullptr;                 // may be multisampled. Read only
    Camera camera;
    gpu::Viewport viewport;                        // of the scene's draws as recorded, with Direct3D's half-pixel shift; empty: the whole target
    bool jittered = false;                         // Pipeline::jitter() was added to that viewport while drawing
    bool cut = false;                              // the camera jumped; Pipeline also finds that out by itself
    double seconds = 1.0 / 60;                     // since the picture before
    float metre = 1;                               // length of a metre in units of the world
    Vec3 up{0, 1, 0};
    std::span<const Light> lights;
    Fog fog;                                       // that the colours already contain
    std::span<const ShadowTile> shadows;           // of characters, drawn into shadow_atlas
    gpu::Texture* shadow_atlas = nullptr;          // depth
    RayWorld rays;
    // Optional pictures of the size of `color`, from draws that are repeated with other shaders.
    gpu::Texture* motion = nullptr;                // RG: previous pixel position minus this one, for moving objects; both 0: nothing known
    gpu::Texture* material = nullptr;              // R: share of light mirrored at a right angle, G: roughness, B: 1 on what moves by itself, A: 1 where known
};

// Uniform block 0 of every shader (shaders/frame.glsl). "View space" there is x right, y up, z = distance along the view axis,
// whatever the handedness of the game's camera.
struct alignas(16) FrameBlock {
    float size[4]{};                               // width, height, 1 / width, 1 / height
    float unproject[4]{};                          // view.xy = (pixel * xy + zw) * distance
    float project[4]{};                            // pixel = view.xy / distance * xy + zw
    float depth[4]{};                              // distance = x / (depth - y); z: metre; w: seconds
    float world_from_view[16]{};
    float previous_pixel[16]{};                    // view space to (pixel * w, unused, w) of the picture before
    float jitter[4]{};                             // in pixels, of this picture
    float up[4]{};                                 // in view space
    float fog[4]{};                                // distance where it starts, 1 / (end - start); 0, 0: none
    float fog_color[4]{};
    uint32_t counts[4]{};                          // number of the picture, lights, tone curve, 1 = `previous_pixel` is valid
};

// The numbers of one picture, in the precision that large world coordinates need.
struct View {
    std::array<double, 16> view{}, projection{};   // row vectors
    std::array<double, 3> eye{}, forward{};
    double viewport[4]{};                          // x, y, width, height without jitter
    bool valid = false;                            // a perspective camera with an invertible view matrix
};
View make_view(const SceneInput&);
// `before` may be invalid. jitter: that of this picture, already part of what was drawn.
FrameBlock make_frame(const SceneInput&, const View& now, const View& before, std::array<float, 2> jitter);
bool invert_affine(const std::array<double, 16>&, std::array<double, 16>& out); // last column (0, 0, 0, 1); false when singular
bool is_cut(const View& now, const View& before, float metre);
} // namespace xmn::render::enhanced
