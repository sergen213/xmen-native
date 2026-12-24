#include "gpu/gpu.h"
#include <SDL3/SDL.h>

namespace xmn::gpu {
bool is_depth(Format f) { return f >= Format::D16 && f <= Format::D32FS8; }
bool has_stencil(Format f) { return f == Format::D24S8 || f == Format::D32FS8; }
bool is_compressed(Format f) { return f >= Format::BC1 && f <= Format::BC3; }
uint32_t block_bytes(Format f) {
    switch (f) {
    case Format::None: return 0;
    case Format::R8: return 1;
    case Format::RG8: case Format::RG8S: case Format::R16: case Format::R16F: case Format::D16: return 2;
    case Format::RGBA8: case Format::BGRA8: case Format::RGBA8S: case Format::RGB10A2: case Format::RG16: case Format::RG16S:
    case Format::RG16F: case Format::R32F: case Format::R11G11B10F: case Format::R32U: case Format::D24S8: case Format::D32F: return 4;
    case Format::RGBA16: case Format::RGBA16S: case Format::RGBA16F: case Format::RG32F: case Format::RG32U: case Format::BC1: case Format::D32FS8: return 8;
    case Format::RGBA32F: case Format::BC2: case Format::BC3: return 16;
    }
    return 0;
}

uint64_t prepare_window(Api api) {
    if (api == Api::Vulkan) return SDL_WINDOW_VULKAN;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 5);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    return SDL_WINDOW_OPENGL;
}
std::unique_ptr<Device> create_device(Api api, const DeviceDesc& d, std::string& error) {
    return api == Api::Vulkan ? create_vulkan_device(d, error) : create_opengl_device(d, error);
}
} // namespace xmn::gpu
