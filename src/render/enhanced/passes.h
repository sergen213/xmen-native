#pragma once
// The passes. Each works alone: it takes textures and gives one back, and owns nothing but its targets. None is run by an option
// that is off. Slots of every shader: uniform block 0 = FrameBlock, 1 = its parameters.
#include "core/config.h"
#include "render/enhanced/toolbox.h"
#include <vector>

namespace xmn::render::enhanced {
// ---- what the depth buffer tells ---------------------------------------------------------------------
struct Surfaces {
    gpu::Ref<gpu::Texture> distance;               // R32F with 5 levels: along the view axis
    gpu::Ref<gpu::Texture> normals;                // RG16F, octahedral, view space
    void find_distance(Toolbox&, gpu::Texture* depth);
    void find_normals(Toolbox&);
};

struct GpuLight { float position[4], color[4], direction[4], falloff[4]; }; // shaders/lights.glsl
// The lights in view space, strongest at the camera first; sets storage slot 0.
constexpr uint32_t kMostLights = 32;
std::vector<GpuLight> sort_lights(const SceneInput&, const View&);
gpu::Slice bind_lights(Toolbox&, std::span<const GpuLight>);

void bind_rays(Toolbox&, const RayWorld&);         // the scene and storage slot 3

// ---- opaque scene ------------------------------------------------------------------------------------
class Occlusion {                                  // half size: open share, distance
public:
    gpu::Texture* run(Toolbox&, const Surfaces&, AmbientOcclusion, float metre); // RayTraced: after bind_rays()
private:
    gpu::Ref<gpu::Texture> rough_, smooth_;
};
class ContactShadows {                             // half size: light left, distance
public:
    gpu::Texture* run(Toolbox&, const Surfaces&, uint32_t lights, float metre);
private:
    gpu::Ref<gpu::Texture> rough_, smooth_;
};
struct Radiance {                                  // half size with mipmaps: the scene as light
    gpu::Ref<gpu::Texture> texture;
    void run(Toolbox&, gpu::Texture* scene);
};
class Denoiser {                                   // for half-size signals: over time, then over the neighbours
public:
    struct How { float longest, clamp_width; int blurs; };
    gpu::Texture* run(Toolbox&, gpu::Texture* signal, const Surfaces&, gpu::Texture* motion, const How&);
    void reset() { valid_ = false; }
private:
    gpu::Ref<gpu::Texture> joined_[2], memory_[2], blurred_[2];
    int now_ = 0;
    bool valid_ = false;
};
class Bounce {                                     // half size: light
public:
    gpu::Texture* run(Toolbox&, const Surfaces&, const Radiance&, gpu::Texture* motion, float metre, bool rays = false);
    void reset() { denoiser_.reset(); }
private:
    gpu::Ref<gpu::Texture> rough_;
    Denoiser denoiser_;
};
class ScreenReflections {                          // half size: light * certainty, certainty
public:
    gpu::Texture* run(Toolbox&, const Surfaces&, const Radiance&, gpu::Texture* material, gpu::Texture* motion, float metre, bool rays = false);
    void reset() { denoiser_.reset(); }
private:
    gpu::Ref<gpu::Texture> rough_;
    Denoiser denoiser_;
};
class CharacterShadows {                           // full size: light left, distance
public:
    gpu::Texture* run(Toolbox&, const Surfaces&, const SceneInput&, const View&, Shadows);
    static uint32_t tile_size(Shadows s) { return s == Shadows::Medium ? 512 : s == Shadows::High ? 1024 : 2048; }
private:
    gpu::Ref<gpu::Texture> rough_, smooth_;
};
struct Lighting {                                  // null = off
    gpu::Texture *occlusion = nullptr, *contact = nullptr, *bounce = nullptr, *reflections = nullptr, *shadows = nullptr;
};
// Blends the changes into `target`, whose resolved copy is `scene`.
void apply_lighting(Toolbox&, const Surfaces&, const Lighting&, gpu::Texture* scene, gpu::Texture* material, gpu::Texture* target);

// ---- finished scene ----------------------------------------------------------------------------------
class LightInAir {                                 // a quarter of the size: light, distance
public:
    gpu::Texture* run(Toolbox&, const Surfaces&, gpu::Texture* scene, Volumetrics, uint32_t lights);
private:
    gpu::Ref<gpu::Texture> rough_, smooth_;
};
class Bloom {                                      // half size: light
public:
    gpu::Texture* run(Toolbox&, gpu::Texture* scene);
private:
    std::vector<gpu::Ref<gpu::Texture>> down_, up_;
};
class ExposureMeter {                              // keeps its result in a buffer on the GPU
public:
    void run(Toolbox&, gpu::Texture* scene);
    void bind(Toolbox&);
    void reset() { restart_ = true; }
    gpu::Buffer* buffer() const { return state_.get(); }
private:
    gpu::Ref<gpu::Buffer> state_;
    bool restart_ = true;
};
struct GradeInput {
    gpu::Texture *scene = nullptr, *fog = nullptr, *bloom = nullptr; // fog, bloom: null = off
    float bloom_strength = 0, stops = 0;
    ExposureMeter* meter = nullptr;                // null: no adaptation
    float headroom = 1;                            // above 1: also fills `gain`
};
class Grading {
public:
    gpu::Texture* run(Toolbox&, const Surfaces&, const GradeInput&);
    gpu::Texture* gain() const { return gain_.get(); }
private:
    gpu::Ref<gpu::Texture> result_, gain_;
};

class TemporalAa {
public:
    // material: where its blue says that things move by themselves and `motion` does not tell how, the past is not used.
    gpu::Texture* run(Toolbox&, gpu::Texture* scene, const Surfaces&, gpu::Texture* motion, gpu::Texture* material = nullptr);
    void reset() { valid_ = false; }
    static std::array<float, 2> jitter(uint64_t picture); // in pixels, -0.5 to 0.5
private:
    gpu::Ref<gpu::Texture> history_[2];
    int now_ = 0;
    bool valid_ = false;
};
class Fxaa {
public:
    gpu::Texture* run(Toolbox&, gpu::Texture* picture);
private:
    gpu::Ref<gpu::Texture> result_;
};
class Smaa {
public:
    gpu::Texture* run(Toolbox&, gpu::Texture* picture);
private:
    gpu::Ref<gpu::Texture> area_, search_, edges_, weights_, result_;
};
class Sharpening {
public:
    gpu::Texture* run(Toolbox&, gpu::Texture* picture, int percent);
private:
    gpu::Ref<gpu::Texture> result_;
};
void store_picture(Toolbox&, gpu::Texture* picture, gpu::Texture* target);
} // namespace xmn::render::enhanced
