#pragma once
// Connects the enhanced passes (src/render/enhanced) with the frames of the game.
#include "core/config.h"
#include "render/enhanced/pipeline.h"
#include "render/executor.h"
#include "render/scene.h"
#include <memory>
#include <string>

namespace xmn::render {
class Enhancer final : public Hooks {
public:
    Enhancer(Executor& e, PipelineCache& c) : executor_(e), cache_(c) {}
    void configure(const Graphics& g) { graphics_ = g; changed_ = true; }
    void cut() { cut_ = true; }                    // the next picture has nothing in common with the last one
    std::string notes() const { return pipeline_ ? pipeline_->notes() : std::string(); }

    void frame_begins(const ScenePoint&) override;
    void opaque_done(const ScenePoint&) override;
    void scene_done(const ScenePoint&) override;
    std::array<float, 2> scene_shift() const override { return shift_; }
    const gpu::PipelineDesc* scene_pipeline(Pipeline&, const d3d9::Draw&) override; // soft particles
    bool leave_out(const d3d9::Draw&) override;    // the game's own shadows, when shadow maps replace them
    void device_lost() override;

private:
    bool describe(const ScenePoint&, enhanced::SceneInput&);
    void draw_shadow_maps(const ScenePoint&);
    gpu::Texture* draw_materials(const ScenePoint&, const enhanced::SceneInput&);
    Executor& executor_;
    PipelineCache& cache_;
    std::unique_ptr<enhanced::Pipeline> pipeline_;
    Graphics graphics_;
    SceneReader scene_{&Executor::contents};
    std::vector<enhanced::ShadowTile> tiles_;
    gpu::Ref<gpu::Texture> atlas_, materials_, materials_resolved_;
    bool changed_ = true, cut_ = true;
    bool soft_ = false;                            // the distance of the scene is bound for soft particles
    bool replace_shadows_ = false;
    std::array<float, 2> shift_{};
    int64_t last_ns_ = 0;
    double seconds_ = 1.0 / 60;
};
} // namespace xmn::render
