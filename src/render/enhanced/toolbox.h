#pragma once
// What all passes share: programs from the embedded shaders, targets that follow the size of the picture, small helpers.
#include "gpu/gpu.h"
#include "render/enhanced/geometry.h"
#include <map>
#include <span>
#include <string>
#include <string_view>

namespace xmn::render::enhanced {
struct ShaderText { std::string_view name, text; };
std::span<const ShaderText> shader_texts();        // generated

inline constexpr gpu::SamplerDesc kPoint{.min = gpu::Filter::Nearest, .mag = gpu::Filter::Nearest};
inline constexpr gpu::SamplerDesc kLinear{};
inline constexpr gpu::SamplerDesc kLinearMips{.mip = gpu::MipFilter::Linear};

class Toolbox {
public:
    explicit Toolbox(gpu::Device& d) : device(d) {}
    gpu::Device& device;

    // Null when the shader does not compile; the reason goes to the log once. `defines` is GLSL text in front.
    gpu::Program* compute(std::string_view file, std::string_view defines = {});
    gpu::Program* graphics(std::string_view vertex, std::string_view fragment, std::string_view defines = {});

    // Makes sure that `t` exists with this shape. True when it is a new, empty one.
    enum class Use : uint8_t { Storage, Target };
    bool shape(gpu::Ref<gpu::Texture>& t, const char* name, gpu::Format, uint32_t width, uint32_t height, Use = Use::Storage, uint32_t levels = 1);

    void frame(const FrameBlock& f) { frame_ = f; upload(0, frame_); }
    const FrameBlock& frame() const { return frame_; }
    template <class T> void parameters(const T& p) { upload(1, p); } // block 1
    void read(uint32_t slot, gpu::Texture* t, const gpu::SamplerDesc& s = kPoint) { device.set_texture(slot, t, s); }
    void write(uint32_t slot, const gpu::Ref<gpu::Texture>& t, uint32_t level = 0) { device.set_image(slot, t.get(), level); }
    // One group of 8 x 8 for every 8 x 8 texels of a level of `size_of`. The images are unbound afterwards.
    void run(gpu::Program*, const gpu::Texture* size_of, uint32_t level = 0);
    // One triangle over the target. Without `blend` its colours are replaced, and its alpha stays.
    void draw(gpu::Program*, gpu::Texture* target, const gpu::BlendTarget* blend = nullptr, gpu::Load = gpu::Load::Load);
    // The first sample, or the average of all, in a texture that shaders can read; `t` itself when it is one.
    gpu::Texture* single(gpu::Texture* t, gpu::Ref<gpu::Texture>& storage, bool copy);

    struct Scope {                                 // GPU time of a pass; names start with "fx "
        explicit Scope(Toolbox& t, const char* name) : device(t.device) { device.begin_scope(name); }
        ~Scope() { device.end_scope(); }
        Scope(const Scope&) = delete;
        gpu::Device& device;
    };
private:
    template <class T> void upload(uint32_t slot, const T& v) { device.set_uniforms(slot, device.upload(std::as_bytes(std::span<const T, 1>(&v, 1)))); }
    std::map<std::string, gpu::Ref<gpu::Program>, std::less<>> programs_;
    FrameBlock frame_;
};
} // namespace xmn::render::enhanced
