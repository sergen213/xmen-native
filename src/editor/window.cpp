#include "editor/window.h"

#include "core/log.h"
#include "core/paths.h"
#include "editor/app.h"
#include "editor/picture.h"

#include <SDL3/SDL.h>
#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>
#include <thread>

namespace xmn::editor {
namespace {
ImGuiKey key_of(SDL_Keycode k) {
    if (k >= SDLK_A && k <= SDLK_Z) return ImGuiKey(ImGuiKey_A + int(k - SDLK_A));
    if (k >= SDLK_0 && k <= SDLK_9) return ImGuiKey(ImGuiKey_0 + int(k - SDLK_0));
    if (k >= SDLK_F1 && k <= SDLK_F12) return ImGuiKey(ImGuiKey_F1 + int(k - SDLK_F1));
    switch (k) {
    case SDLK_TAB: return ImGuiKey_Tab;
    case SDLK_LEFT: return ImGuiKey_LeftArrow;
    case SDLK_RIGHT: return ImGuiKey_RightArrow;
    case SDLK_UP: return ImGuiKey_UpArrow;
    case SDLK_DOWN: return ImGuiKey_DownArrow;
    case SDLK_PAGEUP: return ImGuiKey_PageUp;
    case SDLK_PAGEDOWN: return ImGuiKey_PageDown;
    case SDLK_HOME: return ImGuiKey_Home;
    case SDLK_END: return ImGuiKey_End;
    case SDLK_INSERT: return ImGuiKey_Insert;
    case SDLK_DELETE: return ImGuiKey_Delete;
    case SDLK_BACKSPACE: return ImGuiKey_Backspace;
    case SDLK_SPACE: return ImGuiKey_Space;
    case SDLK_RETURN: return ImGuiKey_Enter;
    case SDLK_KP_ENTER: return ImGuiKey_KeypadEnter;
    case SDLK_ESCAPE: return ImGuiKey_Escape;
    case SDLK_LCTRL: return ImGuiKey_LeftCtrl;
    case SDLK_RCTRL: return ImGuiKey_RightCtrl;
    case SDLK_LSHIFT: return ImGuiKey_LeftShift;
    case SDLK_RSHIFT: return ImGuiKey_RightShift;
    case SDLK_LALT: return ImGuiKey_LeftAlt;
    case SDLK_RALT: return ImGuiKey_RightAlt;
    default: return ImGuiKey_None;
    }
}

void handle(const SDL_Event& e, float density) {
    ImGuiIO& io = ImGui::GetIO();
    switch (e.type) {
    case SDL_EVENT_MOUSE_MOTION: io.AddMousePosEvent(e.motion.x * density, e.motion.y * density); break;
    case SDL_EVENT_MOUSE_WHEEL: io.AddMouseWheelEvent(-e.wheel.x, e.wheel.y); break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (e.button.button >= 1 && e.button.button <= 3) io.AddMouseButtonEvent(e.button.button == 1 ? 0 : e.button.button == 3 ? 1 : 2, e.button.down);
        break;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE: io.AddMousePosEvent(-FLT_MAX, -FLT_MAX); break;
    case SDL_EVENT_WINDOW_FOCUS_GAINED: io.AddFocusEvent(true); break;
    case SDL_EVENT_WINDOW_FOCUS_LOST: io.AddFocusEvent(false); break;
    case SDL_EVENT_TEXT_INPUT: io.AddInputCharactersUTF8(e.text.text); break;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        io.AddKeyEvent(ImGuiMod_Ctrl, e.key.mod & SDL_KMOD_CTRL);
        io.AddKeyEvent(ImGuiMod_Shift, e.key.mod & SDL_KMOD_SHIFT);
        io.AddKeyEvent(ImGuiMod_Alt, e.key.mod & SDL_KMOD_ALT);
        if (const auto k = key_of(e.key.key); k != ImGuiKey_None) io.AddKeyEvent(k, e.key.down);
        break;
    default: break;
    }
}

ImVec4 hex(std::uint32_t rgb, float alpha = 1) { return {float(rgb >> 16) / 255, float(rgb >> 8 & 255) / 255, float(rgb & 255) / 255, alpha}; }

// The colours of the launcher's dark theme.
void set_style(float scale) {
    ImGuiStyle style;
    ImGui::StyleColorsDark(&style);
    const std::pair<ImGuiCol, ImVec4> colors[] = {
        {ImGuiCol_Text, hex(0xedf2f7)}, {ImGuiCol_TextDisabled, hex(0x8fa1b3)}, {ImGuiCol_WindowBg, hex(0x0f161e)}, {ImGuiCol_ChildBg, hex(0x182330)}, {ImGuiCol_PopupBg, hex(0x182330)},
        {ImGuiCol_Border, hex(0x33445a)}, {ImGuiCol_FrameBg, hex(0x213040)}, {ImGuiCol_FrameBgHovered, hex(0x2b3e53)}, {ImGuiCol_FrameBgActive, hex(0x33495f)}, {ImGuiCol_TitleBg, hex(0x0a1119)},
        {ImGuiCol_TitleBgActive, hex(0x213346)}, {ImGuiCol_MenuBarBg, hex(0x0a1119)}, {ImGuiCol_ScrollbarBg, hex(0x0f161e, 0)}, {ImGuiCol_ScrollbarGrab, hex(0x33445a)}, {ImGuiCol_ScrollbarGrabHovered, hex(0x445a75)},
        {ImGuiCol_ScrollbarGrabActive, hex(0x5a7391)}, {ImGuiCol_CheckMark, hex(0xf3bf5c)}, {ImGuiCol_SliderGrab, hex(0x3480ca)}, {ImGuiCol_SliderGrabActive, hex(0x7dbdf0)}, {ImGuiCol_Button, hex(0x2a4a6b)},
        {ImGuiCol_ButtonHovered, hex(0x2a6cae)}, {ImGuiCol_ButtonActive, hex(0x3480ca)}, {ImGuiCol_Header, hex(0x2a4a6b)}, {ImGuiCol_HeaderHovered, hex(0x2b3e53)}, {ImGuiCol_HeaderActive, hex(0x2a6cae)},
        {ImGuiCol_Separator, hex(0x33445a)}, {ImGuiCol_Tab, hex(0x182330)}, {ImGuiCol_TabHovered, hex(0x2a6cae)}, {ImGuiCol_TabSelected, hex(0x2a4a6b)}, {ImGuiCol_TabSelectedOverline, hex(0xf3bf5c)},
        {ImGuiCol_TableHeaderBg, hex(0x213040)}, {ImGuiCol_TableBorderLight, hex(0x263648)}, {ImGuiCol_TableBorderStrong, hex(0x33445a)}, {ImGuiCol_TableRowBgAlt, hex(0xffffff, 0.03f)},
        {ImGuiCol_TextSelectedBg, hex(0x2a6cae, 0.6f)}, {ImGuiCol_NavCursor, hex(0xf3bf5c)}};
    for (const auto& [index, color] : colors) style.Colors[index] = color;
    style.FrameRounding = 4, style.ChildRounding = 4, style.PopupRounding = 5, style.WindowRounding = 6, style.TabRounding = 4, style.ScrollbarRounding = 6, style.GrabRounding = 4;
    style.WindowPadding = {8, 8}, style.FramePadding = {7, 4}, style.ItemSpacing = {8, 5};
    style.FontSizeBase = 16;
    style.ScaleAllSizes(scale);
    style.FontScaleDpi = scale;
    ImGui::GetStyle() = style;
}

void load_font() {
    // A font of the desktop with many letters; the built-in one has only the Latin ones.
    for (const char* path : {"/usr/share/fonts/noto/NotoSans-Regular.ttf", "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf", "/usr/share/fonts/google-noto/NotoSans-Regular.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf",
                             "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf"}) {
        std::error_code ignored;
        if (fs::is_regular_file(path, ignored) && ImGui::GetIO().Fonts->AddFontFromFileTTF(path)) return;
    }
    ImGui::GetIO().Fonts->AddFontDefaultVector();
}

struct Context {
    explicit Context(float scale) {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = io.LogFilename = nullptr;
        io.BackendRendererName = "xmn_gpu";
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_RendererHasVtxOffset | ImGuiBackendFlags_HasMouseCursors;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        ImGuiPlatformIO& platform = ImGui::GetPlatformIO();
        platform.Platform_SetClipboardTextFn = [](ImGuiContext*, const char* s) { SDL_SetClipboardText(s); };
        platform.Platform_GetClipboardTextFn = [](ImGuiContext*) -> const char* {
            static std::string kept;
            char* s = SDL_GetClipboardText();
            kept = s ? s : "";
            SDL_free(s);
            return kept.c_str();
        };
        load_font();
        set_style(scale);
    }
    ~Context() {
        for (ImTextureData* t : ImGui::GetPlatformIO().Textures) t->SetTexID(ImTextureID_Invalid), t->SetStatus(ImTextureStatus_Destroyed);
        ImGui::DestroyContext();
    }
    Context(const Context&) = delete;
};

// Input for pictures of the window: move X Y, click X Y, rclick X Y, drag X Y X Y, wheel N, key NAME, type TEXT, wait FRAMES, shot FILE.
struct Script {
    std::vector<std::vector<std::string>> lines;
    std::size_t at = 0;
    int pause = 0, phase = 0;

    static Script read(const std::string& path) {
        Script s;
        std::ifstream in(path);
        for (std::string line; std::getline(in, line);) {
            std::istringstream words(line);
            std::vector<std::string> parts;
            std::string w;
            if (!(words >> w) || w[0] == '#') continue;
            parts.push_back(w);
            if (w == "type" || w == "shot") {
                std::getline(words >> std::ws, w);
                parts.push_back(w);
            } else while (words >> w) parts.push_back(w);
            s.lines.push_back(std::move(parts));
        }
        return s;
    }
    bool done() const { return at >= lines.size() && !pause; }
    // Input for the next picture; returns a file name when the last one is wanted.
    std::string step() {
        if (pause) return --pause, "";
        if (at >= lines.size()) return "";
        const auto& l = lines[at];
        ImGuiIO& io = ImGui::GetIO();
        const auto number = [&](std::size_t i) { return i < l.size() ? std::strtof(l[i].c_str(), nullptr) : 0.f; };
        const auto next = [&](int wait) { ++at, phase = 0, pause = wait; };
        if (l[0] == "move") io.AddMousePosEvent(number(1), number(2)), next(1);
        else if (l[0] == "click" || l[0] == "rclick") {
            const int button = l[0] == "click" ? 0 : 1;
            if (phase == 0) io.AddMousePosEvent(number(1), number(2)), phase = 1, pause = 1;
            else if (phase == 1) io.AddMouseButtonEvent(button, true), phase = 2, pause = 1;
            else io.AddMouseButtonEvent(button, false), next(3);
        } else if (l[0] == "drag") {
            constexpr int steps = 8;
            if (phase == 0) io.AddMousePosEvent(number(1), number(2)), phase = 1, pause = 1;
            else if (phase == 1) io.AddMouseButtonEvent(0, true), phase = 2, pause = 1;
            else if (phase < 2 + steps) {
                const float t = float(phase - 1) / steps;
                io.AddMousePosEvent(number(1) + (number(3) - number(1)) * t, number(2) + (number(4) - number(2)) * t), ++phase, pause = 1;
            } else io.AddMouseButtonEvent(0, false), next(4);
        } else if (l[0] == "wheel") io.AddMouseWheelEvent(0, number(1)), next(2);
        else if (l[0] == "type") io.AddInputCharactersUTF8(l[1].c_str()), next(2);
        else if (l[0] == "key") {
            std::string name = l.size() > 1 ? l[1] : "";
            const bool down = phase == 0;
            for (const auto& [prefix, mod] : {std::pair("ctrl+", ImGuiMod_Ctrl), std::pair("shift+", ImGuiMod_Shift), std::pair("alt+", ImGuiMod_Alt)})
                if (lower(name).starts_with(prefix)) io.AddKeyEvent(mod, down), name = name.substr(std::string_view(prefix).size());
            io.AddKeyEvent(key_of(SDL_GetKeyFromName(name.c_str())), down);
            if (down) phase = 1, pause = 1;
            else next(2);
        } else if (l[0] == "wait") next(int(number(1)));
        else if (l[0] == "shot") {
            const std::string file = l.size() > 1 ? l[1] : "";
            next(0);
            return file;
        } else std::cerr << "unknown command " << l[0] << '\n', next(0);
        return "";
    }
};

int run_shot(const Options& o, const fs::path& game) {
    std::string error;
    gpu::DeviceDesc desc;
    desc.validation = o.validation;
    auto device = gpu::create_device(o.api, desc, error);
    if (!device && !o.api_chosen) device = gpu::create_device(gpu::Api::OpenGL, desc, error);
    if (!device) {
        std::cerr << "no graphics driver works: " << error << '\n';
        return 1;
    }
    Context context(o.scale > 0 ? o.scale : 1);
    int code = 0;
    {
        Renderer renderer(*device);
        App app(renderer, nullptr, o, game);
        const std::uint32_t width = o.width ? o.width : 1920, height = o.height ? o.height : 1080;
        auto target = device->create_texture({.width = width, .height = height, .target = true, .name = "window"});
        Script script = o.script.empty() ? Script{} : Script::read(o.script);
        int calm = 0;
        const auto start = std::chrono::steady_clock::now();
        for (bool more = true; more && target && !device->lost();) {
            ImGuiIO& io = ImGui::GetIO();
            io.DisplaySize = {float(width), float(height)};
            io.DeltaTime = 1 / 60.f;
            std::string file;
            if (app.settled()) {
                if (calm < 4) ++calm;
                else if (!script.done()) file = script.step();
                else file = o.out.string(), more = false;
            } else {
                calm = 0;
                if (std::chrono::steady_clock::now() - start > std::chrono::seconds(300)) std::cerr << "the editor is still reading after five minutes\n", code = 1, more = false;
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            device->begin_frame();
            ImGui::NewFrame();
            app.frame();
            ImGui::Render();
            renderer.draw_ui(*ImGui::GetDrawData(), target.get(), true);
            if (!file.empty())
                if (const auto problem = save_png(read_back(*device, target.get()), file); !problem.empty()) std::cerr << problem << '\n', code = 1;
            device->end_frame();
        }
        if (!target || device->lost()) std::cerr << "the graphics device failed: " << device->last_error() << '\n', code = 1;
    }
    return code;
}
} // namespace

int run_window(const Options& o, const fs::path& game) {
    if (o.task == Options::Task::UiShot) return run_shot(o, game);
    SDL_SetAppMetadata("X-Men Editor", nullptr, "io.github.sergen213.XmenNative.Editor");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::cerr << "no window is possible: " << SDL_GetError() << '\n';
        return 1;
    }
    SDL_Window* window = nullptr;
    std::unique_ptr<gpu::Device> device;
    std::string error;
    for (const auto api : {o.api, gpu::Api::OpenGL}) {
        if (device || (api != o.api && o.api_chosen)) break;
        window = SDL_CreateWindow("X-Men Editor", int(o.width ? o.width : 1600), int(o.height ? o.height : 900), gpu::prepare_window(api) | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
        if (!window) {
            error = SDL_GetError();
            continue;
        }
        gpu::DeviceDesc desc;
        desc.window = window;
        desc.validation = o.validation;
        desc.cache_dir = (Paths::from_environment().cache / "shaders").string();
        device = gpu::create_device(api, desc, error);
        if (!device) SDL_DestroyWindow(window), window = nullptr;
    }
    if (!device) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "X-Men Editor", ("No graphics driver works.\n" + error).c_str(), nullptr);
        SDL_Quit();
        return 1;
    }
    const auto scale_now = [&] { return o.scale > 0 ? o.scale : std::max(0.5f, SDL_GetWindowDisplayScale(window)); };
    float scale = scale_now();
    int code = 0;
    {
        Context context(scale);
        Renderer renderer(*device);
        App app(renderer, window, o, game);
        SDL_Cursor* cursors[ImGuiMouseCursor_COUNT]{};
        cursors[ImGuiMouseCursor_TextInput] = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_TEXT);
        cursors[ImGuiMouseCursor_ResizeEW] = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_EW_RESIZE);
        cursors[ImGuiMouseCursor_ResizeNS] = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_NS_RESIZE);
        cursors[ImGuiMouseCursor_Hand] = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER);
        SDL_Cursor* normal = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_DEFAULT);
        auto last = std::chrono::steady_clock::now(), touched = last;
        while (!app.wants_quit()) {
            SDL_Event e;
            const float density = SDL_GetWindowPixelDensity(window);
            // Without input or something that moves a few pictures a second are enough.
            const bool rest = std::chrono::steady_clock::now() - touched > std::chrono::seconds(1) && app.settled() && !app.moving();
            for (bool any = rest ? SDL_WaitEventTimeout(&e, 250) : SDL_PollEvent(&e); any; any = SDL_PollEvent(&e)) {
                touched = std::chrono::steady_clock::now();
                if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) app.ask_quit();
                if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) device->window_resized(std::uint32_t(e.window.data1), std::uint32_t(e.window.data2));
                handle(e, density);
            }
            int width = 0, height = 0;
            SDL_GetWindowSizeInPixels(window, &width, &height);
            if (const float s = scale_now(); s != scale) set_style(scale = s);
            ImGuiIO& io = ImGui::GetIO();
            io.DisplaySize = {float(std::max(1, width)), float(std::max(1, height))};
            const auto now = std::chrono::steady_clock::now();
            io.DeltaTime = std::clamp(std::chrono::duration<float>(now - last).count(), 1e-4f, 0.1f);
            last = now;
            device->begin_frame();
            ImGui::NewFrame();
            app.frame();
            ImGui::Render();
            gpu::Texture* target = device->acquire_backbuffer();
            if (target) renderer.draw_ui(*ImGui::GetDrawData(), target, true);
            device->end_frame();
            if (target) device->present();
            else SDL_Delay(50);
            if (device->lost()) {
                std::cerr << "the graphics device was lost\n";
                code = 1;
                break;
            }
            if (io.WantTextInput != SDL_TextInputActive(window)) io.WantTextInput ? SDL_StartTextInput(window) : SDL_StopTextInput(window);
            SDL_Cursor* cursor = cursors[std::clamp(int(ImGui::GetMouseCursor()), 0, ImGuiMouseCursor_COUNT - 1)];
            if (SDL_GetCursor() != (cursor ? cursor : normal)) SDL_SetCursor(cursor ? cursor : normal);
        }
        for (SDL_Cursor* c : cursors)
            if (c) SDL_DestroyCursor(c);
        SDL_DestroyCursor(normal);
    }
    device.reset();
    SDL_DestroyWindow(window);
    SDL_Quit();
    return code;
}
} // namespace xmn::editor
