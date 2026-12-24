#pragma once
// The window on the main thread. It owns the render thread's front (render::Renderer), turns SDL events into input, and
// runs requests of the game's threads that need the main thread.
#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "app/gamepad.h"
#include "app/input.h"
#include "app/picture.h"
#include "core/config.h"
#include "core/paths.h"
#include "render/renderer.h"
#include "win32/host.h"

union SDL_Event;

namespace xmn::app {
// The renderer for the wanted interface; Auto tries Vulkan, then OpenGL. `make_window` is called before each attempt with the
// interface and its window flags and returns the window, or null for a run without one.
std::unique_ptr<render::Renderer> create_renderer(const Settings&, const Paths&, bool validation,
    const std::function<SDL_Window*(gpu::Api, uint64_t flags, std::string& error)>& make_window, std::string& error);

class Display final : public win32::Host {
public:
    Display(const Settings&, const Paths&, Input&);
    ~Display() override;
    bool open(bool validation, std::string& error);
    void close();                                     // main thread: window and GPU objects; other threads may still call in
    void run(const std::function<bool()>& keep_going); // handles events until it returns false
    Size window_size() const { return {width_, height_}; } // physical pixels
    render::Renderer& renderer() { return *renderer_; }
    // The window has kept another size for a moment, and the game's picture should follow it. Asked again while it returns false.
    void on_resize(std::function<bool(Size game)> f) { resized_ = std::move(f); }

    // win32::Host, on the game's threads
    void set_cursor(uint32_t) override;
    void warp_mouse(int x, int y) override;
    int message_box(std::string_view text, std::string_view caption, uint32_t flags) override;

private:
    SDL_Window* create_window(uint64_t flags, std::string& error);
    void handle(const SDL_Event&);
    bool shortcut(const SDL_Event&);                  // our own keys; the game never hears of them
    void update_focus();
    void update_pointer();                            // captured, hidden or shown
    void update_size();
    void on_main(std::function<void()>);              // any thread; runs soon, does not wait
    void screenshot();

    Settings settings_;
    Paths paths_;
    Input& input_;
    Gamepads pads_;
    SDL_Window* window_ = nullptr;
    std::unique_ptr<render::Renderer> renderer_;
    std::function<bool(Size)> resized_;
    int width_ = 0, height_ = 0;
    Size game_size_;
    bool focused_ = false, visible_ = true, told_focus_ = false;
    bool captured_ = false, pointer_shown_ = true, text_input_ = false;
    int shortcut_key_ = 0;                            // scancode of our own shortcut being held
    std::chrono::steady_clock::time_point resize_due_{};
    std::atomic<uint32_t> cursor_{0x7f00};
    uint32_t wake_event_ = 0;
    std::mutex tasks_mutex_;
    std::vector<std::function<void()>> tasks_;
};

// Runs without a window: nothing is shown, and the default answer is given to every question.
class SilentHost final : public win32::Host {
public:
    void set_cursor(uint32_t) override {}
    void warp_mouse(int, int) override {}
    int message_box(std::string_view text, std::string_view caption, uint32_t flags) override;
};
} // namespace xmn::app
