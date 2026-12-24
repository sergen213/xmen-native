#pragma once
// Checks of what callers hand to a backend. Hardware does not check: a pass whose attachments do not fit together writes outside
// their memory and can take the graphics card down with it.
#include <algorithm>
#include <format>
#include <string>
#include <unordered_set>
#include "core/log.h"
#include "gpu/gpu.h"

namespace xmn::gpu {
struct PassShape { uint32_t width = 0, height = 0, samples = 0; }; // the area that every attachment has

// Empty when the pass can be drawn. Attachments of different sizes are fine, as in Direct3D 9: the smallest one decides.
inline std::string check_pass(const PassDesc& p, PassShape& shape) {
    shape = {UINT32_MAX, UINT32_MAX, 0};
    std::string error;
    const auto size = [](uint32_t v, uint32_t level) { return std::max(1u, v >> level); };
    const auto look = [&](const Attachment& a, const std::string& name, bool depth) {
        if (!a.texture || !error.empty()) return;
        const TextureDesc& d = a.texture->desc();
        const uint32_t layers = d.kind == TextureKind::Cube ? 6 : d.kind == TextureKind::Tex2DArray ? d.depth : d.kind == TextureKind::Tex3D ? size(d.depth, a.level) : 1;
        if (!d.target || is_depth(d.format) != depth) { error = std::format("{} is not a {} target", name, depth ? "depth" : "colour"); return; }
        if (a.level >= d.levels || a.layer >= layers) { error = std::format("{} has no level {}, layer {}", name, a.level, a.layer); return; }
        if (shape.samples && shape.samples != d.samples) { error = std::format("{} has {} samples, another attachment {}", name, d.samples, shape.samples); return; }
        shape = {std::min(shape.width, size(d.width, a.level)), std::min(shape.height, size(d.height, a.level)), d.samples};
        if (!a.resolve || d.samples == 1) return;
        const TextureDesc& r = a.resolve->desc();
        if (!r.target || r.samples != 1 || r.format != d.format || r.width != size(d.width, a.level) || r.height != size(d.height, a.level))
            error = std::format("{} cannot be resolved to a texture of {}x{}, {} samples, format {}", name, r.width, r.height, r.samples, int(r.format));
    };
    for (uint32_t i = 0; i < kMaxTargets; ++i) {
        look(p.color[i], std::format("colour attachment {}", i), false);
        for (uint32_t j = 0; j < i; ++j)
            if (p.color[i].texture && p.color[i].texture == p.color[j].texture && p.color[i].level == p.color[j].level && p.color[i].layer == p.color[j].layer && error.empty())
                error = std::format("colour attachments {} and {} are the same", j, i);
    }
    look(p.depth, "the depth attachment", true);
    if (error.empty() && !shape.samples) error = "there is no attachment";
    return error;
}

// Every distinct message once, so that a mistake in every picture does not fill the log.
class RefusalLog {
public:
    void add(const char* pass, const std::string& why) {
        std::string text = std::format("pass \"{}\" is left out: {}", pass ? pass : "", why);
        if (seen_.size() < 64 && seen_.insert(text).second) log::error(log::Cat::Renderer, "{}", text);
    }
private:
    std::unordered_set<std::string> seen_;
};
} // namespace xmn::gpu
