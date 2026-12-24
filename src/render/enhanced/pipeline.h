#pragma once
// Runs the passes in order around the game's own draws:
//   begin_picture()                       before the first draw; jitter() is then the shift for the draws of the 3D scene
//   opaque_done()   between the opaque and the blended draws: occlusion, contact shadows, bounced light, reflections
//   scene_done()    before the interface: light in air, bloom, exposure and tone curve, anti-aliasing, sharpening
//   hdr_signal()    after the interface, for HDR displays only
// All on the render thread, between begin_frame and end_frame, outside passes. With every option off nothing touches the device.
// The bindings of textures, uniforms and storage are lost afterwards.
#include "render/enhanced/ice.h"
#include "render/enhanced/passes.h"
#include "render/enhanced/soft_particles.h"
#include <string>

namespace xmn::render::enhanced {
class Pipeline {
public:
    explicit Pipeline(gpu::Device&);

    // headroom: how much brighter than its white the display can show highlights; 1 = no HDR.
    void configure(const Graphics&, float headroom = 1);
    bool active() const { return opaque_active() || finish_active(); }

    void begin_picture();
    std::array<float, 2> jitter() const { return jitter_; } // pixels to add to the viewport of the scene's draws; 0 without TAA
    void opaque_done(const SceneInput&);
    void scene_done(const SceneInput&);
    void reset_history();                          // after a change of level, a film, a lost picture

    // For soft particles, valid from opaque_done() to the end of the picture. Null: draw them as they are.
    gpu::Texture* scene_distance() const { return distance_valid_ ? surfaces_.distance.get() : nullptr; }
    SoftBlock soft() const { return soft_block(tools_.frame()); }
    // For draws that come between opaque_done() and the blended draws and look through to what is behind them.
    gpu::Texture* copy_scene(gpu::Texture* color) { return tools_.single(color, scene_copy_, true); }
    IceBlock ice() const { return ice_block(tools_.frame()); }
    void bind_lights(uint32_t slot) { tools_.device.set_storage(slot, lights_slice_); }
    void depth_changed(const SceneInput&);         // afterwards, when they wrote depth

    // The game's finished picture as PQ, BT.2020, in RGB10A2. gamma: Frame::gamma, or null.
    gpu::Texture* hdr_signal(gpu::Texture* picture, float paper_white, const std::array<uint16_t, 768>* gamma);

    std::vector<gpu::Timing> timings() const;      // of the passes, some frames ago
    const std::string& notes() const { return notes_; } // options that something simpler stands in for; empty: none

private:
    bool opaque_active() const;
    bool finish_active() const;
    bool prepare(const SceneInput&, bool depth);

    Toolbox tools_;
    Graphics options_;
    float headroom_ = 1;
    std::string notes_;

    uint64_t picture_ = 0;
    std::array<float, 2> jitter_{};
    View now_, before_;
    bool prepared_ = false, distance_valid_ = false, normals_valid_ = false, scene_seen_ = false, reset_ = true;
    uint32_t lights_ = 0;
    gpu::Slice lights_slice_;                      // of this picture

    Surfaces surfaces_;
    Occlusion occlusion_;
    ContactShadows contact_;
    CharacterShadows shadows_;
    Radiance radiance_;
    Bounce bounce_;
    ScreenReflections reflections_;
    LightInAir air_;
    Bloom bloom_;
    ExposureMeter meter_;
    Grading grading_;
    TemporalAa taa_;
    Fxaa fxaa_;
    Smaa smaa_;
    Sharpening sharpening_;
    gpu::Ref<gpu::Texture> scene_copy_, depth_copy_, picture_copy_, hdr_, gamma_;
    gpu::Ref<gpu::Texture> shown_;                 // what scene_done() wrote
};
} // namespace xmn::render::enhanced
