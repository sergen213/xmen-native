#include "app/display.h"
#include "app/session.h"
#include "core/log.h"
#include "runtime/guest.h"
#include "win32/input.h"
#include "win32/sound.h"
#include <SDL3/SDL.h>
#include <ctime>
#include <format>
#include <future>
#include <thread>
#include <utility>

namespace fs = std::filesystem;
namespace xmn::app {
using clock = std::chrono::steady_clock;
namespace {
constexpr const char* kTitle = "X-Men: The Official Game";
constexpr int kIdOk = 1, kIdCancel = 2, kIdYes = 6, kIdNo = 7;
int default_answer(uint32_t flags) { return (flags & 0xf) == 4 || (flags & 0xf) == 3 ? kIdYes : kIdOk; }

SDL_DisplayID chosen_display(int index) {
    int n = 0;
    SDL_DisplayID* ids = SDL_GetDisplays(&n);
    const SDL_DisplayID id = n > 0 ? ids[std::clamp(index, 0, n - 1)] : SDL_GetPrimaryDisplay();
    SDL_free(ids);
    return id;
}
} // namespace

std::unique_ptr<render::Renderer> create_renderer(const Settings& s, const Paths& paths, bool validation,
    const std::function<SDL_Window*(gpu::Api, uint64_t, std::string&)>& make_window, std::string& error) {
    std::vector<gpu::Api> order;
    if (s.renderer != Backend::OpenGL) order.push_back(gpu::Api::Vulkan);
    if (s.renderer != Backend::Vulkan) order.push_back(gpu::Api::OpenGL);
    std::string problems;
    for (const gpu::Api api : order) {
        std::string problem;
        render::RendererDesc d;
        d.api = api;
        d.cache_dir = paths.cache / "shaders";
        d.settings = s;
        d.validation = validation;
        if (make_window) {
            const uint64_t flags = gpu::prepare_window(api);
            d.window = make_window(api, flags, problem);
        }
        if (d.window || !make_window)
            if (auto r = render::Renderer::create(d, problem)) {
                const auto& info = r->info();
                log::info(log::Cat::Renderer, "{} on {} ({}){}", info.api_version, info.name, info.driver, info.software ? ", software" : "");
                return r;
            }
        problem = std::string(api == gpu::Api::Vulkan ? "Vulkan: " : "OpenGL: ") + problem;
        log::warn(log::Cat::Renderer, "{}", problem);
        problems += (problems.empty() ? "" : "\n") + problem;
    }
    error = problems;
    return nullptr;
}

Display::Display(const Settings& s, const Paths& p, Input& input)
    : settings_(s), paths_(p), input_(input),
      pads_(s, {.connect = [&input](int slot, std::string name) { input.pad_connect(slot, std::move(name)); },
                .disconnect = [&input](int slot) { input.pad_disconnect(slot); },
                .state = [&input](int slot, const win32::input::PadState& state) { input.pad_state(slot, state); },
                .key = [&input](uint8_t dik, bool down) { input.game_key(dik, down); }}) {}
Display::~Display() { close(); }
void Display::close() {
    renderer_.reset();
    if (window_) SDL_DestroyWindow(std::exchange(window_, nullptr));
}

bool Display::open(bool validation, std::string& error) {
    SDL_SetHint(SDL_HINT_APP_ID, "xmen-native");
    SDL_SetHint(SDL_HINT_APP_NAME, kTitle);
    SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");
    if (!SDL_Init(SDL_INIT_VIDEO)) { error = std::string("no display: ") + SDL_GetError(); return false; }
    wake_event_ = SDL_RegisterEvents(1);
    renderer_ = create_renderer(settings_, paths_, validation, [this](gpu::Api, uint64_t flags, std::string& problem) { return create_window(flags, problem); }, error);
    if (!renderer_) return false;
    if (!pads_.open()) log::warn(log::Cat::Input, "no controller support: {}", SDL_GetError());
    game_size_ = game_size(settings_, window_size());
    focused_ = SDL_GetWindowFlags(window_) & SDL_WINDOW_INPUT_FOCUS;
    update_focus();
    return true;
}
SDL_Window* Display::create_window(uint64_t flags, std::string& error) {
    if (window_) SDL_DestroyWindow(std::exchange(window_, nullptr)); // of the interface that did not work
    const SDL_DisplayID display = chosen_display(settings_.display);
    SDL_Rect area{0, 0, 1280, 800};
    SDL_GetDisplayUsableBounds(display, &area);
    Size size{settings_.width, settings_.height};
    if (size.width <= 0 || size.height <= 0) size = fit({area.w * 4 / 5, area.h * 4 / 5}, settings_.aspect == Aspect::Original ? Aspect::Original : Aspect::Widescreen);
    else { // the setting counts pixels, SDL its own units
        const float scale = settings_.hidpi && settings_.window_mode == WindowMode::Windowed ? SDL_GetDisplayContentScale(display) : 1;
        if (scale > 1 && SDL_strcmp(SDL_GetCurrentVideoDriver(), "wayland") == 0) size = {int(std::lround(size.width / scale)), int(std::lround(size.height / scale))};
    }

    flags |= SDL_WINDOW_RESIZABLE;
    if (settings_.hidpi) flags |= SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (settings_.window_mode != WindowMode::Windowed) flags |= SDL_WINDOW_FULLSCREEN;
    const SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetStringProperty(p, SDL_PROP_WINDOW_CREATE_TITLE_STRING, kTitle);
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_X_NUMBER, Sint64(SDL_WINDOWPOS_CENTERED_DISPLAY(display)));
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_Y_NUMBER, Sint64(SDL_WINDOWPOS_CENTERED_DISPLAY(display)));
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, size.width);
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, size.height);
    SDL_SetNumberProperty(p, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER, Sint64(flags));
    window_ = SDL_CreateWindowWithProperties(p);
    SDL_DestroyProperties(p);
    if (!window_) { error = SDL_GetError(); return nullptr; }
    if (settings_.window_mode == WindowMode::Exclusive) {
        SDL_DisplayMode mode;
        const SDL_DisplayMode* desktop = SDL_GetDesktopDisplayMode(display);
        const Size wanted = settings_.width > 0 && settings_.height > 0 ? Size{settings_.width, settings_.height} : desktop ? Size{desktop->w, desktop->h} : Size{};
        if (SDL_GetClosestFullscreenDisplayMode(display, wanted.width, wanted.height, 0, true, &mode) && SDL_SetWindowFullscreenMode(window_, &mode)) {
            log::info(log::Cat::Renderer, "display mode {}x{} at {:.2f} Hz", mode.w, mode.h, mode.refresh_rate);
        } else log::warn(log::Cat::Renderer, "no display mode {}x{}: {}; using the desktop's", wanted.width, wanted.height, SDL_GetError());
    }
    SDL_SetWindowMinimumSize(window_, 320, 240);
    SDL_SyncWindow(window_);                          // the compositor decides the size of a full-screen window
    const auto patience = clock::now() + std::chrono::seconds(1);
    while (settings_.window_mode != WindowMode::Windowed && !(SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN) && clock::now() < patience) { SDL_PumpEvents(); SDL_Delay(5); }
    SDL_GetWindowSizeInPixels(window_, &width_, &height_);
    log::info(log::Cat::Renderer, "window {}x{} pixels on {}, scale {:.2f}", width_, height_, SDL_GetCurrentVideoDriver(), SDL_GetWindowDisplayScale(window_));
    return window_;
}

// ---- the game's threads --------------------------------------------------------------------------------------------
void Display::on_main(std::function<void()> f) {
    { std::lock_guard l(tasks_mutex_); tasks_.push_back(std::move(f)); }
    SDL_Event e{};
    e.type = wake_event_;
    SDL_PushEvent(&e);
}
void Display::set_cursor(uint32_t cursor) { if (cursor_.exchange(cursor) != cursor) on_main([] {}); }
// The game puts the pointer somewhere on every pass of its loop: in the middle while playing, where the mouse is captured anyway,
// and at least 10 pixels from the right and lower edge in menus. The desktop's pointer is left alone, or it could not leave the window.
void Display::warp_mouse(int, int) {}
int Display::message_box(std::string_view text, std::string_view caption, uint32_t flags) {
    const auto answer = std::make_shared<std::promise<int>>(); // the caller may give up first when the game is told to exit
    auto result = answer->get_future();
    on_main([this, answer, t = std::string(text), c = std::string(caption), flags] {
        const uint32_t kind = flags & 0xf; // 1 OK/Cancel, 3 Yes/No/Cancel, 4 Yes/No
        const SDL_MessageBoxButtonData yes_no[] = {{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, kIdNo, "No"}, {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, kIdYes, "Yes"}};
        const SDL_MessageBoxButtonData ok_cancel[] = {{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, kIdCancel, "Cancel"}, {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, kIdOk, "OK"}};
        const SDL_MessageBoxButtonData ok[] = {{SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT | SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, kIdOk, "OK"}};
        const bool question = kind == 3 || kind == 4;
        SDL_MessageBoxData d{};
        d.flags = flags & 0x10 ? SDL_MESSAGEBOX_ERROR : SDL_MESSAGEBOX_INFORMATION;
        d.window = window_; d.title = c.c_str(); d.message = t.c_str();
        d.buttons = question ? yes_no : kind == 1 ? ok_cancel : ok;
        d.numbuttons = question || kind == 1 ? 2 : 1;
        if (captured_) SDL_SetWindowRelativeMouseMode(window_, captured_ = false);
        SDL_ShowCursor();
        pointer_shown_ = true;
        int id = -1;
        if (!SDL_ShowMessageBox(&d, &id) || id < 0) id = question ? kIdNo : kIdOk;
        answer->set_value(id);
    });
    while (result.wait_for(std::chrono::milliseconds(100)) != std::future_status::ready) if (guest::has_exited()) return kIdCancel;
    return result.get();
}
int SilentHost::message_box(std::string_view text, std::string_view caption, uint32_t flags) {
    log::warn(log::Cat::App, "message box '{}': {}", caption, text);
    return default_answer(flags);
}

// ---- window --------------------------------------------------------------------------------------------------------
void Display::update_focus() {
    renderer_->set_active(visible_, focused_);
    win32::sound_mixer().set_focused(focused_);
    win32::sound_mixer().set_paused(!visible_);
    if (focused_ == told_focus_) return;
    told_focus_ = focused_;
    log::debug(log::Cat::Input, "focus {}", focused_ ? "gained" : "lost");
    if (!focused_) input_.release_all();
    pads_.focus(focused_);
    win32::input::focus(focused_);                    // before the message: the game acquires its devices while handling it
    win32::post_focus(focused_);
}
void Display::update_pointer() {
    const InputMode mode = input_mode();
    const bool capture = focused_ && visible_ && mode == InputMode::Play && win32::window_ready();
    if (capture != captured_) {
        captured_ = capture;
        log::debug(log::Cat::Input, "mouse {}", capture ? "captured" : "free");
        if (!SDL_SetWindowRelativeMouseMode(window_, capture)) log::warn(log::Cat::Input, "the mouse cannot be captured: {}", SDL_GetError());
        if (!capture && focused_) { // back in a menu: the pointer appears where the game has it
            const auto [x, y] = input_.pointer();
            double px, py;
            to_window(renderer_->picture(), x, y, px, py);
            const float density = SDL_GetWindowPixelDensity(window_);
            SDL_WarpMouseInWindow(window_, float(px / density), float(py / density));
        }
    }
    const bool show = cursor_ != 0;                   // the game draws its own
    if (show != pointer_shown_) { pointer_shown_ = show; if (show) SDL_ShowCursor(); else SDL_HideCursor(); }
    const bool typing = mode == InputMode::Text && focused_;
    if (typing != text_input_) { text_input_ = typing; if (typing) SDL_StartTextInput(window_); else SDL_StopTextInput(window_); }
}
void Display::update_size() {
    if (resize_due_ == clock::time_point{} || clock::now() < resize_due_) return;
    resize_due_ = {};
    const Size size = game_size(settings_, window_size());
    if (size == game_size_ || width_ <= 0 || height_ <= 0) return;
    if (!resized_ || resized_(size)) game_size_ = size;
    else resize_due_ = clock::now() + std::chrono::milliseconds(400);
}
void Display::screenshot() {
    char name[64];
    const time_t t = time(nullptr);
    tm v;
    localtime_r(&t, &v);
    std::strftime(name, sizeof name, "xmen-%Y%m%d-%H%M%S", &v);
    std::error_code ec;
    const fs::path folder = paths_.data / "screenshots";
    fs::create_directories(folder, ec);
    fs::path file = folder / (std::string(name) + ".png");
    for (int i = 2; fs::exists(file, ec); ++i) file = folder / std::format("{}-{}.png", name, i);
    const bool saved = renderer_->save_picture(file, true);
    if (saved) log::info(log::Cat::App, "screenshot {}", file.string());
    else log::warn(log::Cat::App, "the screenshot {} was not saved", file.string());
}

// ---- events --------------------------------------------------------------------------------------------------------
bool Display::shortcut(const SDL_Event& e) {
    const SDL_Scancode key = e.key.scancode;
    const bool down = e.type == SDL_EVENT_KEY_DOWN;
    if (shortcut_key_ && int(key) == shortcut_key_) { if (!down) shortcut_key_ = 0; return true; }
    if (!down || e.key.repeat) return false;
    const bool screen = key == SDL_SCANCODE_F11 || (key == SDL_SCANCODE_RETURN && e.key.mod & SDL_KMOD_ALT);
    if (screen) {
        input_.release_all();                         // the game has seen Alt go down
        const bool full = SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN;
        if (!SDL_SetWindowFullscreen(window_, !full)) log::warn(log::Cat::App, "{}", SDL_GetError());
    } else if (key == SDL_SCANCODE_F10) renderer_->toggle_overlay();
    else if (key == SDL_SCANCODE_F12 || key == SDL_SCANCODE_PRINTSCREEN) screenshot(); // the game has a function of its own behind Print Screen
    else return false;
    shortcut_key_ = key;
    return true;
}
void Display::handle(const SDL_Event& e) {
    if (pads_.handle(e)) return;
    const bool release = e.type == SDL_EVENT_KEY_UP || e.type == SDL_EVENT_MOUSE_BUTTON_UP;
    if (renderer_->overlay_event(&e) && !release) return; // the game must hear of a release whoever got the press
    const float density = SDL_GetWindowPixelDensity(window_);
    const auto point = [&](float x, float y) {
        int gx, gy;
        if (!captured_ && to_game(renderer_->picture(), x * density, y * density, gx, gy)) input_.pointer(gx, gy);
    };
    switch (e.type) {
    case SDL_EVENT_QUIT: case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        if (win32::window_ready()) win32::post_close(); else guest::request_exit(0);
        break;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        SDL_GetWindowSizeInPixels(window_, &width_, &height_);
        renderer_->window_resized(width_, height_);
        log::info(log::Cat::Renderer, "the window has {}x{} pixels now", width_, height_);
        resize_due_ = clock::now() + std::chrono::milliseconds(400);
        break;
    case SDL_EVENT_WINDOW_EXPOSED: case SDL_EVENT_WINDOW_RESTORED: case SDL_EVENT_WINDOW_SHOWN: case SDL_EVENT_WINDOW_MAXIMIZED:
        if (!std::exchange(visible_, true)) update_focus();
        break;
    case SDL_EVENT_WINDOW_MINIMIZED: case SDL_EVENT_WINDOW_OCCLUDED: case SDL_EVENT_WINDOW_HIDDEN:
        if (std::exchange(visible_, false)) update_focus();
        break;
    case SDL_EVENT_WINDOW_FOCUS_GAINED: focused_ = true; update_focus(); break;
    case SDL_EVENT_WINDOW_FOCUS_LOST: focused_ = false; update_focus(); break;
    case SDL_EVENT_MOUSE_MOTION:
        point(e.motion.x, e.motion.y);
        if (settings_.mouse_look || input_mode() != InputMode::Play) input_.motion(e.motion.xrel, e.motion.yrel);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP:
        point(e.button.x, e.button.y);
        input_.button(e.button.button, e.type == SDL_EVENT_MOUSE_BUTTON_DOWN);
        break;
    case SDL_EVENT_MOUSE_WHEEL: if (e.wheel.y != 0) input_.wheel(e.wheel.y); break;
    case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP:
        if (!shortcut(e)) input_.key(e.key.scancode, e.type == SDL_EVENT_KEY_DOWN, e.key.repeat, e.key.mod & SDL_KMOD_CTRL && !(e.key.mod & SDL_KMOD_ALT));
        break;
    case SDL_EVENT_TEXT_INPUT: input_.text(e.text.text); break;
    default: break;
    }
}

void Display::run(const std::function<bool()>& keep_going) {
    while (keep_going()) {
        SDL_Event e;
        // The game changes between playing and menus without an event.
        if (SDL_WaitEventTimeout(&e, 16))
            do if (e.type != wake_event_) handle(e); while (SDL_PollEvent(&e));
        std::vector<std::function<void()>> todo;
        { std::lock_guard l(tasks_mutex_); todo.swap(tasks_); }
        for (auto& f : todo) f();
        // The original turns Wolverine's view against the stick and the others' with it.
        pads_.mirror_camera(settings_.preset != Preset::Classic && character() == 0);
        pads_.update();
        update_pointer();
        update_size();
        if (renderer_->lost()) {
            log::error(log::Cat::Renderer, "the graphics device was lost");
            guest::request_exit(1);
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, kTitle, "The graphics device was lost and could not be started again. Your saved games are untouched.", window_);
            return;
        }
    }
}
} // namespace xmn::app
