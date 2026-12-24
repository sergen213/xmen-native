#pragma once
// Connects the enhanced passes (src/render/enhanced) with the frames of the game.
#include "core/config.h"
#include "render/enhanced/pipeline.h"
#include "render/executor.h"
#include <memory>
#include <string>

namespace xmn::render {
class Enhancer final : public Hooks {
public:
    explicit Enhancer(Executor& e) : executor_(e) {}
    void configure(const Graphics& g) { graphics_ = g; changed_ = true; }
    void cut() { cut_ = true; }                    // the next picture has nothing in common with the last one
    std::string notes() const { return pipeline_ ? pipeline_->notes() : std::string(); }

    void frame_begins(const ScenePoint&) override;
    void opaque_done(const ScenePoint&) override;
    void scene_done(const ScenePoint&) override;
    std::array<float, 2> scene_shift() const override { return shift_; }
    void device_lost() override { pipeline_.reset(); changed_ = true; }

private:
    bool describe(const ScenePoint&, enhanced::SceneInput&);
    Executor& executor_;
    std::unique_ptr<enhanced::Pipeline> pipeline_;
    Graphics graphics_;
    bool changed_ = true, cut_ = true;
    std::array<float, 2> shift_{};
    int64_t last_ns_ = 0;
    double seconds_ = 1.0 / 60;
};
} // namespace xmn::render
