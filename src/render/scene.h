#pragma once
// What the draws of a recorded frame are: characters, their shadow volumes, particles, mirroring surfaces, lights, fog.
// Read from the game's vertex shaders and their constants; docs/enhanced-graphics.md says which.
#include "d3d9/frame.h"
#include "render/enhanced/geometry.h"
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace xmn::render {
// Where a vertex shader finds its constants. The game packs them, so the registers differ from shader to shader.
struct VertexFacts {
    struct LightRegisters { enhanced::Light::Kind kind{}; int16_t color = -1, position = -1, direction = -1, attenuation = -1; };
    int16_t clip = -1;                             // first of four rows, object to clip space; -1: not found
    std::vector<LightRegisters> lights;
    bool skinned = false;
    bool mirrors = false;                          // the second texture is a picture of the surroundings, looked up by reflection
    int16_t volume_light = -1;                     // of shadow volumes: where the light stands, in object space
    int16_t volume_limit = -1;                     // float in the constants (register * 4 + part) that decides what is stretched; very low: nothing
};
VertexFacts read_vertex_shader(std::span<const uint32_t> code);

// Engine functions that draw, by the return address of the call.
namespace caller {
constexpr uint32_t kWorld = 0x4560d3, kCharacter = 0x621f0f, kCharacter2 = 0x6223fc, kShadowVolume = 0x6212e8, kShadowOverlay = 0x4adcfc;
constexpr bool particles(uint32_t c) { return c == 0x425178 || c == 0x425225 || c == 0x425283 || c == 0x46e9ba; }
constexpr bool character(uint32_t c) { return c == kCharacter || c == kCharacter2; }
}

using Rows = std::array<double, 12>;               // 3 x 4, for column vectors: object to world space
struct SceneFacts {
    struct Shadow {                                // one character as the game shadows it
        Rows world{};
        enhanced::Vec3 light{}, center{};          // world space
        float radius = 1.4f;                       // of a sphere around the character
        uint32_t volume = 0;                       // its first draw
        std::vector<uint32_t> casters;             // in Frame::draws; empty: only the volume shows its shape
    };
    std::vector<enhanced::Light> lights;           // world space, each once
    std::vector<Shadow> shadows;
    bool shadows_complete = false;                 // every shadow volume could be read
    std::vector<uint32_t> solid;                   // of the main scene, without the sky and what has holes in its texture
    std::vector<uint32_t> mirrors;                 // solid draws of the main scene with VertexFacts::mirrors
    std::vector<const d3d9::Draw*> ice;            // those of them that are ice
    enhanced::Fog fog;
    gpu::Viewport viewport;                        // of most solid draws; the sky is drawn first, with a depth range of its own
};

// The game names only the lights of what it draws, and fades each of them for every object, so one may be reported dark for a single
// picture. Here lamps come and go within a quarter of a second and a second, and their brightness changes no faster.
class LampMemory {
public:
    void follow(std::span<const enhanced::Light> found, double seconds, bool cut); // cut: everything is taken as it is
    std::span<const enhanced::Light> lights() const { return lights_; }
private:
    struct Lamp { enhanced::Light light; float level = 0, most = 0; bool seen = false; }; // most: brightest since its colour last stood still
    std::vector<Lamp> lamps_;
    std::vector<enhanced::Light> lights_;
};

class SceneReader {
public:
    using Contents = std::span<const std::byte> (*)(const d3d9::BufferResource&);
    explicit SceneReader(Contents contents = nullptr) : contents_(contents) {} // null: buffers cannot be read
    // targets: of the main scene. data: as ScenePoint::data. view as Direct3D gets it.
    const SceneFacts& read(const d3d9::Frame&, const d3d9::Targets&, std::span<const std::byte> data, const enhanced::Camera&);
    const SceneFacts& facts() const { return facts_; }
    const VertexFacts& of(const d3d9::ShaderResource&);
    bool object_to_world(const d3d9::Draw&, std::span<const std::byte> data, Rows&); // with the camera of the last read()
private:
    void measure(const d3d9::Frame&, const d3d9::Draw&, std::span<const std::byte> data, SceneFacts::Shadow&) const;
    Contents contents_;
    std::unordered_map<uint64_t, VertexFacts> shaders_;
    SceneFacts facts_;
    std::array<double, 16> world_from_view_{};
    double scale_[3]{};                            // of the projection: x, y, w
};
} // namespace xmn::render
