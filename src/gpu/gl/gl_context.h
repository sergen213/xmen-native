#pragma once
#include "gpu/gl/gl_api.h"
#include "gpu/gpu.h"

struct SDL_GLContextState;

namespace xmn::gpu::gl {
// The OpenGL context of one device, current on the thread that called create() until it is destroyed.
//
// With a window the context is made by the main thread through SDL_RunOnMainThread, because SDL allows it nowhere else. The
// main thread must therefore keep pumping events until create() returns. Without a window it is a surfaceless EGL context.
class Context {
public:
    Context() = default;
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;
    ~Context();
    bool create(const DeviceDesc&, std::string& error);
    GetProc loader() const;
    bool swap();
    void set_vsync(bool);
    uint32_t initial_width() const { return width_; }
    uint32_t initial_height() const { return height_; }

private:
    bool create_window_context(std::string& error);
    bool create_surfaceless(std::string& error);
    bool try_display(void* display, std::string& error);
    void make_on_main_thread();

    SDL_Window* window_ = nullptr;
    SDL_GLContextState* sdl_ = nullptr;
    void* display_ = nullptr;
    void* egl_ = nullptr;
    std::string gpu_, main_error_;
    bool debug_ = false;
    uint32_t width_ = 0, height_ = 0;
};
} // namespace xmn::gpu::gl
