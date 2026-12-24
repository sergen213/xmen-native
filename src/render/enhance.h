#pragma once
// Connects the enhanced passes (src/render/enhanced) with the frames of the game.
#include "core/config.h"
#include "render/enhanced/pipeline.h"
#include "render/executor.h"
#include "render/ray_scene.h"
#include "render/scene.h"
#include <memory>
#include <string>

namespace xmn::render {
class Enhancer final : public Hooks {
public:
    Enhancer(Executor& e, PipelineCache& c) : executor_(e), cache_(c) {}
    // headroom: how much brighter than white highlights can be; 1 = no HDR.
    void configure(const Graphics& g, float headroom = 1) { graphics_ = g; headroom_ = headroom; changed_ = true; }
    // The finished picture for an HDR window, as linear light with 1.0 = 80 cd/m2. Also for pictures without enhancements.
    gpu::Texture* hdr_light(gpu::Texture* picture, float paper_white, const std::array<uint16_t, 768>* gamma);
    void cut() { cut_ = true; }                    // the next picture has nothing in common with the last one
    std::string notes() const { return pipeline_ ? pipeline_->notes() : std::string(); }

    void frame_begins(const ScenePoint&) override;
    void opaque_done(const ScenePoint&) override;
    void scene_done(const ScenePoint&) override;
    std::array<float, 2> scene_shift() const override { return shift_; }
    const gpu::PipelineDesc* scene_pipeline(Pipeline&, const d3d9::Draw&) override; // soft particles
    bool leave_out(const d3d9::Draw&) override;    // the game's own shadows and ice, when others replace them
    void device_lost() override;

private:
    void prepare();                                // the pipeline, with the options of now
    bool describe(const ScenePoint&, enhanced::SceneInput&);
    void draw_shadow_maps(const ScenePoint&, bool draw); // false: only finds out where they would be
    void follow_lights(std::span<const enhanced::Light>);
    void draw_ice(const enhanced::SceneInput&);
    gpu::Texture* draw_materials(const ScenePoint&, const enhanced::SceneInput&);
    bool wants_materials() const { return graphics_.reflections != Reflections::Off || graphics_.post_aa == PostAa::Taa; }
    Executor& executor_;
    PipelineCache& cache_;
    std::unique_ptr<enhanced::Pipeline> pipeline_;
    Graphics graphics_;
    float headroom_ = 1;
    SceneReader scene_{&Executor::contents};
    RayScene rays_{&Executor::contents};
    struct Lamp { enhanced::Light light; float level = 0; bool seen = false; };
    std::vector<Lamp> lamps_;                      // the game names only the lights of what it draws; they fade in and out here
    std::vector<enhanced::Light> lights_;
    std::vector<enhanced::ShadowTile> tiles_;
    gpu::Ref<gpu::Texture> atlas_, materials_, materials_resolved_;
    bool changed_ = true, cut_ = true;
    bool soft_ = false;                            // the distance of the scene is bound for soft particles
    bool replace_shadows_ = false, replace_ice_ = false, kept_shadows_ = false;
    gpu::Texture* material_ = nullptr;             // of this picture
    std::array<float, 2> shift_{};
    int64_t last_ns_ = 0;
    double seconds_ = 1.0 / 60;
};
} // namespace xmn::render
