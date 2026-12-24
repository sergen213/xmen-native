#pragma once
// The render thread: executes the frames of the Direct3D 9 front end and presents them.
//
// The main thread owns the SDL window and calls the functions below; they are safe from any thread and never wait for the
// GPU unless noted. Classic runs every command as recorded. Enhanced options (Graphics in core/config.h) add passes around
// and between the recorded draws and must not change what a ReadTexture command returns to the game.
#include "core/config.h"
#include "d3d9/frame.h"
#include "gpu/gpu.h"
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

struct SDL_Window;

namespace xmn::render {
struct RendererDesc {
    SDL_Window* window = nullptr;                     // null: headless; frames are executed but not presented
    gpu::Api api = gpu::Api::Vulkan;
    std::filesystem::path cache_dir;
    Settings settings;
    bool validation = false;
};
// Where the game's picture lies in the window, in physical pixels; the main thread maps the mouse with it.
struct PictureRect { float x = 0, y = 0, width = 0, height = 0; int game_width = 0, game_height = 0; };
struct FrameStats {
    std::vector<float> present_ms;                    // time between presents since the last call
    double cpu_ms = 0, gpu_ms = 0;                    // averages: render thread work per picture, GPU time
    uint64_t presents = 0, game_frames = 0;
    uint32_t draws = 0, passes = 0, pipelines_created = 0;
    uint64_t uploaded_bytes = 0, video_memory = 0;
    std::vector<gpu::Timing> passes_gpu;
};

class Renderer : public d3d9::FrameSink {
public:
    static std::unique_ptr<Renderer> create(const RendererDesc&, std::string& error); // starts the thread; waits until the device works
    ~Renderer() override = default;                   // stops the thread and releases the GPU

    virtual void set_settings(const Settings&) = 0;   // applies at the next frame; everything except the api and HDR can change while running
    virtual void window_resized(int width, int height) = 0; // pixels
    virtual void set_active(bool visible, bool focused) = 0; // hidden: stop presenting; unfocused: background_fps
    virtual PictureRect picture() const = 0;
    virtual FrameStats take_stats() = 0;
    virtual const gpu::DeviceInfo& info() const = 0;
    virtual bool lost() const = 0;                    // device loss that could not be repaired

    // Saves the picture that is presented next, or again, as PNG: the game's back buffer, or the whole window.
    // from: Frame::number of the first picture that will do; older ones may still be waiting. With frame interpolation the
    // picture is then the finished step and not one in between.
    virtual bool save_picture(const std::filesystem::path&, bool window, uint64_t from = 0) = 0;
    // Writes the next frame's command list, shaders, state and target pictures into a folder (developer tool, --dump-frame).
    virtual bool dump_frame(const std::filesystem::path& folder) = 0;

    // Developer overlay (Dear ImGui). Events are offered to it first; true when it consumed one.
    virtual bool overlay_event(const void* sdl_event) = 0;
    virtual void toggle_overlay() = 0;
    virtual void set_status_text(std::string) = 0;    // short text for the frame-rate overlay
};
} // namespace xmn::render
