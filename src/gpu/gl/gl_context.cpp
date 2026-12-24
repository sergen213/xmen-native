#include "gpu/gl/gl_context.h"
#include "core/log.h"
#define EGL_NO_X11
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <SDL3/SDL.h>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <dlfcn.h>

namespace xmn::gpu::gl {
using log::Cat;
namespace {
// libEGL is opened only for contexts without a window, so that the program does not depend on it.
struct Egl {
#define XMN_EGL_FUNCTIONS(X) \
    X(BindAPI) X(ChooseConfig) X(CreateContext) X(DestroyContext) X(GetError) X(GetPlatformDisplay) X(GetProcAddress) X(Initialize) \
    X(MakeCurrent) X(QueryString)
#define X(n) decltype(&::egl##n) n = nullptr;
    XMN_EGL_FUNCTIONS(X)
#undef X
    PFNEGLQUERYDEVICESEXTPROC QueryDevices = nullptr;
    std::string error;

    Egl() {
        void* library = dlopen("libEGL.so.1", RTLD_NOW | RTLD_LOCAL);
        if (!library) { error = dlerror(); return; }
#define X(n) if (!(n = reinterpret_cast<decltype(n)>(dlsym(library, "egl" #n)))) { error = "libEGL lacks egl" #n; return; }
        XMN_EGL_FUNCTIONS(X)
#undef X
        const char* client = QueryString(EGL_NO_DISPLAY, EGL_EXTENSIONS);
        if (client && std::string_view(client).contains("EGL_EXT_platform_device"))
            QueryDevices = reinterpret_cast<PFNEGLQUERYDEVICESEXTPROC>(GetProcAddress("eglQueryDevicesEXT"));
    }
};
const Egl& egl() { static const Egl e; return e; }

bool contains_ignoring_case(std::string_view text, std::string_view part) {
    return !std::ranges::search(text, part, [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); }).empty();
}
bool set_in_environment(const char* name) {
    const char* value = std::getenv(name);
    return value && (*value == '1' || *value == 't' || *value == 'T' || *value == 'y' || *value == 'Y');
}
} // namespace

Context::~Context() {
    if (sdl_) {
        SDL_GL_MakeCurrent(window_, nullptr);
        SDL_GL_DestroyContext(sdl_);
    } else if (egl_) { // the display stays initialised: another device may use the same one
        egl().MakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        egl().DestroyContext(display_, egl_);
    }
}

bool Context::create(const DeviceDesc& d, std::string& error) {
    window_ = d.window;
    gpu_ = d.gpu;
    debug_ = d.validation;
    return window_ ? create_window_context(error) : create_surfaceless(error);
}

GetProc Context::loader() const { return sdl_ ? GetProc(SDL_GL_GetProcAddress) : reinterpret_cast<GetProc>(egl().GetProcAddress); }
bool Context::swap() { return SDL_GL_SwapWindow(window_); }
void Context::set_vsync(bool on) {
    if (sdl_ && !SDL_GL_SetSwapInterval(on ? 1 : 0)) log::warn(Cat::Renderer, "vsync {} was refused: {}", on, SDL_GetError());
}

// ---- window -----------------------------------------------------------------------------------------
void Context::make_on_main_thread() {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, debug_ ? SDL_GL_CONTEXT_DEBUG_FLAG : 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_RESET_NOTIFICATION, SDL_GL_CONTEXT_RESET_LOSE_CONTEXT);
    sdl_ = SDL_GL_CreateContext(window_);
    if (!sdl_) { // drivers without the robustness extension
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_RESET_NOTIFICATION, SDL_GL_CONTEXT_RESET_NO_NOTIFICATION);
        sdl_ = SDL_GL_CreateContext(window_);
    }
    if (!sdl_) { main_error_ = SDL_GetError(); return; }
    int width = 0, height = 0;
    SDL_GetWindowSizeInPixels(window_, &width, &height);
    width_ = uint32_t(std::max(width, 0));
    height_ = uint32_t(std::max(height, 0));
    SDL_GL_MakeCurrent(window_, nullptr); // creation made it current here
}

bool Context::create_window_context(std::string& error) {
    if (!SDL_RunOnMainThread([](void* self) { static_cast<Context*>(self)->make_on_main_thread(); }, this, true)) main_error_ = SDL_GetError();
    if (!sdl_) { error = "no OpenGL 4.5 context: " + main_error_; return false; }
    if (!SDL_GL_MakeCurrent(window_, sdl_)) { error = std::string("the OpenGL context is not usable: ") + SDL_GetError(); return false; }
    return true;
}

// ---- no window --------------------------------------------------------------------------------------
bool Context::try_display(void* display, std::string& error) {
    const Egl& e = egl();
    if (display == EGL_NO_DISPLAY || !e.Initialize(display, nullptr, nullptr)) { error = "the EGL display cannot be initialised"; return false; }
    const char* text = e.QueryString(display, EGL_EXTENSIONS);
    const std::string_view extensions = text ? text : "";
    if (!extensions.contains("EGL_KHR_surfaceless_context")) { error = "EGL_KHR_surfaceless_context is missing"; return false; }
    e.BindAPI(EGL_OPENGL_API);
    EGLConfig config = EGL_NO_CONFIG_KHR;
    if (!extensions.contains("EGL_KHR_no_config_context")) {
        const EGLint wanted[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_SURFACE_TYPE, 0, EGL_NONE};
        EGLint count = 0;
        if (!e.ChooseConfig(display, wanted, &config, 1, &count) || count < 1) { error = "no EGL configuration for OpenGL"; return false; }
    }
    EGLint attributes[] = {EGL_CONTEXT_MAJOR_VERSION, 4, EGL_CONTEXT_MINOR_VERSION, 5,
                           EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,
                           EGL_CONTEXT_OPENGL_DEBUG, debug_ ? EGL_TRUE : EGL_FALSE,
                           EGL_CONTEXT_OPENGL_RESET_NOTIFICATION_STRATEGY, EGL_LOSE_CONTEXT_ON_RESET, EGL_NONE};
    EGLContext context = e.CreateContext(display, config, EGL_NO_CONTEXT, attributes);
    if (context == EGL_NO_CONTEXT) { // drivers without the robustness extension
        attributes[8] = EGL_NONE;
        context = e.CreateContext(display, config, EGL_NO_CONTEXT, attributes);
    }
    if (context == EGL_NO_CONTEXT) { error = "no OpenGL 4.5 context without a window"; return false; }
    if (!e.MakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, context)) {
        e.DestroyContext(display, context);
        error = "the OpenGL context without a window is not usable";
        return false;
    }
    if (!gpu_.empty()) {
        const auto get_string = reinterpret_cast<decltype(&::glGetString)>(e.GetProcAddress("glGetString"));
        const std::string name = reinterpret_cast<const char*>(get_string(GL_RENDERER));
        if (!contains_ignoring_case(name, gpu_)) {
            e.MakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            e.DestroyContext(display, context);
            error = "the graphics device is " + name + ", not " + gpu_;
            return false;
        }
    }
    display_ = display;
    egl_ = context;
    return true;
}

bool Context::create_surfaceless(std::string& error) {
    const Egl& e = egl();
    if (!e.error.empty()) { error = e.error; return false; }
    // Mesa's own platform honours LIBGL_ALWAYS_SOFTWARE and touches no other vendor's driver, so it goes first when asked for.
    const bool software = set_in_environment("LIBGL_ALWAYS_SOFTWARE");
    const auto mesa = [&] { return try_display(e.GetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, nullptr, nullptr), error); };
    if (software) return mesa();
    if (e.QueryDevices) {
        std::array<EGLDeviceEXT, 16> devices{};
        EGLint count = 0;
        if (e.QueryDevices(EGLint(devices.size()), devices.data(), &count))
            for (EGLint n = 0; n < count; ++n)
                if (try_display(e.GetPlatformDisplay(EGL_PLATFORM_DEVICE_EXT, devices[size_t(n)], nullptr), error)) return true;
    }
    return mesa();
}
} // namespace xmn::gpu::gl
