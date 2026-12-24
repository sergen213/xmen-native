#pragma once
// Developer overlay (Dear ImGui): frame times, passes, draws, pipelines, textures, render state, a frozen frame that can be
// stepped through draw by draw. The main thread offers it SDL events; everything else runs on the render thread.
#include "d3d9/frame.h"
#include "gpu/gpu.h"
#include "render/executor.h"
#include "render/interpolate.h"
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

union SDL_Event;

namespace xmn::render {
struct OverlayInput {
    const d3d9::Frame* frame = nullptr;            // the frame on the screen; null when none is held
    Executor* executor = nullptr;
    const gpu::DeviceInfo* info = nullptr;
    const std::vector<gpu::Timing>* timings = nullptr;
    gpu::Statistics gpu;                           // of this frame so far
    InterpolationReport interpolation;
    bool interpolating = false;
    uint32_t pipelines_created = 0;
    std::string status;
    gpu::ColorSpace space = gpu::ColorSpace::Srgb; // of the target
    float white = 200;                             // cd/m2, for the other spaces
};

class Overlay {
public:
    Overlay();
    ~Overlay();

    // Main thread.
    bool event(const SDL_Event&);                  // true: not for the game
    void toggle() { visible_ = !visible_; }

    // Any thread.
    bool visible() const { return visible_.load(std::memory_order_relaxed); }

    // Render thread.
    void add_frame(float present_ms, float cpu_ms, float gpu_ms);
    bool frozen() const { return visible() && frozen_; }
    void apply(ExecuteOptions&) const;             // wireframe, draw limit, highlighted draw
    void draw(gpu::Device&, gpu::Texture* target, const OverlayInput&);
    void reset();                                  // device lost

private:
    struct Ui;
    std::unique_ptr<Ui> ui_;
    std::atomic<bool> visible_{false}, wants_mouse_{false}, wants_keyboard_{false};
    bool frozen_ = false;
    std::mutex mutex_;                             // events_
    std::vector<SDL_Event> events_;
};
} // namespace xmn::render
