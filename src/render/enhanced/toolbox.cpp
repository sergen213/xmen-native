#include "render/enhanced/toolbox.h"
#include "core/log.h"
#include <algorithm>

namespace xmn::render::enhanced {
namespace {
std::string text_of(std::string_view name, std::string_view defines) {
    for (const ShaderText& t : shader_texts()) if (t.name == name) return std::string(defines) + std::string(t.text);
    return {};
}
} // namespace

gpu::Program* Toolbox::compute(std::string_view file, std::string_view defines) {
    std::string key = std::string(file) + '\n' + std::string(defines);
    if (const auto i = programs_.find(key); i != programs_.end()) return i->second.get();
    const std::string text = text_of(file, defines), name(file);
    gpu::Ref<gpu::Program> p = device.create_compute({text, name.c_str()});
    if (!p) log::error(log::Cat::Renderer, "enhanced graphics: {}: {}", name, device.last_error());
    return programs_.emplace(std::move(key), std::move(p)).first->second.get();
}
gpu::Program* Toolbox::graphics(std::string_view vertex, std::string_view fragment, std::string_view defines) {
    std::string key = std::string(vertex) + '\n' + std::string(fragment) + '\n' + std::string(defines);
    if (const auto i = programs_.find(key); i != programs_.end()) return i->second.get();
    const std::string v = text_of(vertex, defines), f = text_of(fragment, defines), name(fragment);
    gpu::Ref<gpu::Program> p = device.create_program({v, f, name.c_str()});
    if (!p) log::error(log::Cat::Renderer, "enhanced graphics: {}: {}", name, device.last_error());
    return programs_.emplace(std::move(key), std::move(p)).first->second.get();
}

bool Toolbox::shape(gpu::Ref<gpu::Texture>& t, const char* name, gpu::Format format, uint32_t width, uint32_t height, Use use, uint32_t levels) {
    width = std::max(width, 1u);
    height = std::max(height, 1u);
    if (t) {
        const gpu::TextureDesc& d = t->desc();
        if (d.width == width && d.height == height && d.format == format && d.levels == levels) return false;
    }
    t = device.create_texture({.format = format, .width = width, .height = height, .levels = levels, .target = use == Use::Target,
                               .storage = use == Use::Storage, .name = name});
    if (!t) log::error(log::Cat::Renderer, "enhanced graphics: {} {}x{}: {}", name, width, height, device.last_error());
    return true;
}

void Toolbox::run(gpu::Program* p, const gpu::Texture* size_of, uint32_t level) {
    if (p && size_of) {
        const uint32_t width = std::max(size_of->desc().width >> level, 1u), height = std::max(size_of->desc().height >> level, 1u);
        device.dispatch(p, (width + 7) / 8, (height + 7) / 8, 1);
    }
    for (uint32_t slot = 0; slot < 5; ++slot) device.set_image(slot, nullptr);
}

void Toolbox::draw(gpu::Program* p, gpu::Texture* target, const gpu::BlendTarget* blend, gpu::Load load) {
    if (!p || !target) return;
    gpu::PassDesc pass;
    pass.name = "enhanced";
    pass.color[0] = {.texture = target, .load = load};
    gpu::PipelineDesc desc;
    desc.program = p;
    if (blend) desc.blend[0] = *blend;
    else desc.blend[0].write_mask = 7;
    device.begin_pass(pass);
    device.set_pipeline(desc);
    device.draw(0, 3);
    device.end_pass();
}

gpu::Texture* Toolbox::single(gpu::Texture* t, gpu::Ref<gpu::Texture>& storage, bool copy) {
    const gpu::TextureDesc& d = t->desc();
    if (d.samples <= 1 && !copy) return t;
    if (!storage || storage->desc().width != d.width || storage->desc().height != d.height || storage->desc().format != d.format) {
        gpu::TextureDesc n = d;
        n.samples = 1;
        n.levels = 1;
        n.sampled = n.target = true;
        n.storage = false;
        n.name = "enhanced copy";
        storage = device.create_texture(n);
        if (!storage) return nullptr;
    }
    const gpu::Region all{.width = d.width, .height = d.height};
    if (d.samples > 1) device.resolve_texture(t, storage.get());
    else device.copy_texture(t, all, storage.get(), all);
    return storage.get();
}
} // namespace xmn::render::enhanced
