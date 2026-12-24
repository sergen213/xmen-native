#include "render/dump.h"
#include "core/log.h"
#include "render/picture.h"
#include <cmath>
#include <format>
#include <fstream>
#include <set>

namespace xmn::render {
using d3d9::Command;
using d3d9::CommandType;
using d3d9::Draw;
using d3d9::kNone;
namespace {
const char* name_of(CommandType t) {
    constexpr const char* names[] = {"CreateTexture", "CreateBuffer", "DestroyTexture", "DestroyBuffer", "DestroyQuery", "UpdateTexture", "UpdateBuffer",
        "GenerateMips", "Clear", "Draw", "StretchRect", "ColorFill", "ReadTexture", "QueryBegin", "QueryEnd", "QueryDone", "Marker"};
    return names[size_t(t)];
}
std::string number(double v) { return std::isfinite(v) ? std::format("{:g}", v) : "null"; }
template <class R> std::string list(const R& values) {
    std::string s = "[";
    for (const auto& v : values) { if (s.size() > 1) s += ", "; s += number(double(v)); }
    return s + "]";
}
std::string rows(const float* v, size_t registers) {
    std::string s = "[";
    for (size_t n = 0; n < registers; ++n) s += (n ? ", " : "") + list(std::span(v + n * 4, 4));
    return s + "]";
}
std::string id_of(const d3d9::TextureResource* t) { return t ? std::to_string(t->id) : "null"; }
std::string region(const gpu::Region& r) { return std::format("{{\"level\": {}, \"layer\": {}, \"rect\": [{}, {}, {}, {}]}}", r.level, r.layer, r.x, r.y, r.width, r.height); }
void write(const std::filesystem::path& path, const std::string& text) { std::ofstream(path, std::ios::binary) << text; }

std::string state(const gpu::PipelineDesc& p) {
    std::string s = std::format("\"topology\": {}, \"cull\": {}, \"depth_test\": {}, \"depth_write\": {}, \"depth_compare\": {}", int(p.topology), int(p.cull),
                                p.depth_test, p.depth_write, int(p.depth_compare));
    const gpu::BlendTarget& b = p.blend[0];
    s += std::format(", \"blend\": {}, \"blend_src\": {}, \"blend_dst\": {}, \"blend_op\": {}, \"write_mask\": {}", b.enable, int(b.src), int(b.dst), int(b.op), b.write_mask);
    if (p.stencil) s += std::format(", \"stencil\": {{\"compare\": {}, \"pass\": {}, \"fail\": {}, \"depth_fail\": {}, \"read\": {}, \"write\": {}}}", int(p.front.compare),
                                    int(p.front.pass), int(p.front.fail), int(p.front.depth_fail), p.stencil_read, p.stencil_write);
    s += ", \"attributes\": [";
    for (uint32_t n = 0; n < p.attribute_count; ++n) {
        const gpu::Attribute& a = p.attributes[n];
        s += std::format("{}{{\"location\": {}, \"stream\": {}, \"format\": {}, \"offset\": {}, \"stride\": {}}}", n ? ", " : "", a.location, a.stream, int(a.format), a.offset, p.strides[a.stream]);
    }
    return s + "]";
}
} // namespace

FrameDump::FrameDump(Executor& e, std::filesystem::path folder) : executor_(e), folder_(std::move(folder)) {
    std::error_code ignored;
    std::filesystem::create_directories(folder_ / "shaders", ignored);
    std::filesystem::create_directories(folder_ / "textures", ignored);
}

void FrameDump::save_target(d3d9::TextureResource& t, uint32_t level, uint32_t layer, const std::string& name) {
    gpu::Texture* source = executor_.readable(t);
    if (!source || t.desc.kind == gpu::TextureKind::Tex3D) return;
    if (t.desc.samples > 1) level = layer = 0;
    const uint32_t width = std::max(1u, t.desc.width >> level), height = std::max(1u, t.desc.height >> level);
    gpu::Format format = t.desc.format;
    gpu::Ref<gpu::Texture> copy;
    if (gpu::is_compressed(format)) {              // let the GPU decode it
        if (t.desc.kind != gpu::TextureKind::Tex2D) return;
        copy = executor_.device().create_texture({.format = gpu::Format::RGBA8, .width = width, .height = height, .target = true, .name = "dump"});
        if (!copy) return;
        executor_.draw_quad(source, {level, layer, 0, 0, 0, width, height}, copy.get(), {0, 0, 0, 0, 0, width, height}, gpu::Filter::Nearest);
        source = copy.get();
        format = gpu::Format::RGBA8;
        level = layer = 0;
    }
    const auto bytes = executor_.device().read_texture(source, {level, layer, 0, 0, 0, width, height});
    if (const Picture p = to_picture(bytes, width, height, format, !is_depth(format) && !t.render_target); !p.rgba.empty()) save_png(p, folder_ / (name + ".png"));
}

void FrameDump::pass_done(const d3d9::Frame&, const d3d9::Targets& t, std::span<const uint32_t> commands) {
    for (const uint32_t c : commands) pass_of_[c] = passes_;
    const std::string name = std::format("pass_{:02}", passes_++);
    for (size_t n = 0; n < t.color.size(); ++n)
        if (t.color[n]) save_target(*t.color[n], t.color_level[n], t.color_layer[n], std::format("{}_color{}", name, n));
    if (t.depth) save_target(*t.depth, t.depth_level, t.depth_layer, name + "_depth");
}

bool FrameDump::finish(const d3d9::Frame& f) {
    std::string out = std::format("{{\n\"number\": {}, \"step\": {}, \"back_buffer\": {}, \"data_bytes\": {},\n", f.number, f.step, id_of(f.back_buffer), f.data.size());
    if (f.has_camera) out += std::format("\"view\": {}, \"projection\": {},\n", list(f.view), list(f.projection));
    out += "\"targets\": [";
    for (size_t n = 0; n < f.targets.size(); ++n) {
        const d3d9::Targets& t = f.targets[n];
        out += std::format("{}\n  {{\"color\": [{}, {}, {}, {}], \"depth\": {}, \"size\": [{}, {}]}}", n ? "," : "", id_of(t.color[0]), id_of(t.color[1]), id_of(t.color[2]),
                           id_of(t.color[3]), id_of(t.depth), t.width, t.height);
    }
    out += "],\n\"commands\": [";
    std::map<uint32_t, d3d9::TextureResource*> textures;
    std::set<std::string> written;
    for (size_t n = 0; n < f.commands.size(); ++n) {
        const Command& c = f.commands[n];
        out += std::format("{}\n  {{\"n\": {}, \"type\": \"{}\"", n ? "," : "", n, name_of(c.type));
        if (const auto pass = pass_of_.find(uint32_t(n)); pass != pass_of_.end()) out += std::format(", \"pass\": {}", pass->second);
        switch (c.type) {
        case CommandType::Clear:
            out += std::format(", \"targets\": {}, \"flags\": {}, \"color\": {}, \"depth\": {}, \"stencil\": {}, \"region\": {}", c.index, c.flags, list(c.color), number(c.depth), c.stencil, region(c.region));
            break;
        case CommandType::StretchRect:
            out += std::format(", \"linear\": {}, \"from\": {}, \"to\": {}", c.flags & 1, region(c.source_region), region(c.region));
            break;
        case CommandType::UpdateBuffer: out += std::format(", \"offset\": {}, \"bytes\": {}, \"discard\": {}", c.region.x, c.bytes, bool(c.flags & 1)); break;
        case CommandType::UpdateTexture: out += std::format(", \"bytes\": {}, \"region\": {}", c.bytes, region(c.region)); break;
        case CommandType::Marker: out += std::format(", \"value\": {}", c.index); break;
        case CommandType::Draw: {
            const Draw& d = f.draws[c.index];
            const auto* p = static_cast<const Pipeline*>(d.pipeline->render_data);
            const std::string program = p ? p->program->name : "none";
            out += std::format(", \"draw\": {}, \"targets\": {}, \"pipeline\": {}, \"program\": \"{}\", \"caller\": \"{:08x}\", \"flat\": {}", c.index, d.targets, d.pipeline->id,
                               program, d.caller, is_flat_draw(f, d));
            out += std::format(", \"indexed\": {}, \"first\": {}, \"count\": {}, \"instances\": {}, \"base_vertex\": {}, \"min_vertex\": {}, \"vertex_count\": {}", d.indexed, d.first,
                               d.count, d.instances, d.base_vertex, d.min_vertex, d.vertex_count);
            out += std::format(", \"viewport\": [{}, {}, {}, {}, {}, {}], \"scissor\": [{}, {}, {}, {}]", d.viewport.x, d.viewport.y, d.viewport.width, d.viewport.height,
                               d.viewport.min_depth, d.viewport.max_depth, d.scissor.x, d.scissor.y, d.scissor.width, d.scissor.height);
            out += std::format(", \"depth_bias\": {}, \"slope_bias\": {}, \"stencil_reference\": {}, {}", number(d.depth_bias), number(d.slope_bias), d.stencil_reference, state(d.pipeline->desc));
            out += ", \"streams\": [";
            for (uint32_t s = 0; s < d.stream_count; ++s)
                out += std::format("{}{{\"buffer\": {}, \"offset\": {}}}", s ? ", " : "", d.streams[s].buffer ? std::to_string(d.streams[s].buffer->id) : "null", d.streams[s].offset);
            out += "], \"textures\": [";
            for (uint32_t s = 0; s < d.texture_count; ++s) {
                d3d9::TextureResource* t = d.textures[s].texture;
                out += std::format("{}{}", s ? ", " : "", id_of(t));
                if (t) textures[t->id] = t;
            }
            out += "]";
            if (d.vs_float != kNone) out += ", \"vs_float\": " + rows(f.at<float>(d.vs_float), d.vs_float_bytes / 16);
            if (d.ps_float != kNone) out += ", \"ps_float\": " + rows(f.at<float>(d.ps_float), d.ps_float_bytes / 16);
            if (d.params != kNone) {
                const auto& v = *f.at<shader::DrawParams>(d.params);
                out += std::format(", \"alpha\": [{}, {}], \"fog\": {{\"enable\": {}, \"mode\": {}, \"start\": {}, \"end\": {}, \"density\": {}, \"color\": {}}}, \"texture_factor\": {}",
                                   v.alpha_func, number(v.alpha_ref), v.fog_enable, v.fog_mode, number(v.fog_start), number(v.fog_end), number(v.fog_density), list(v.fog_color), list(v.texture_factor));
            }
            if (d.fixed_vertex != kNone) {
                const auto& v = *f.at<shader::FixedVertex>(d.fixed_vertex);
                out += std::format(", \"world_view\": {}, \"projection\": {}", list(v.world_view[0]), list(v.projection));
            }
            if (p && written.insert(program).second) {
                const auto& [vertex, fragment] = std::pair(p->program->vertex, p->program->fragment);
                write(folder_ / "shaders" / (program + ".txt"), "// ---- vertex\n" + vertex->result.text + "\n// ---- fragment\n" + fragment->result.text);
                std::string original;
                for (const StageText* s : {vertex, fragment})
                    original += s->code.empty() ? std::string("; fixed function\n\n") : shader::disassemble(s->code) + "\n\n";
                write(folder_ / "shaders" / (program + ".asm.txt"), original);
            }
            break;
        }
        default: break;
        }
        out += "}";
    }
    out += "],\n\"textures\": {";
    bool first = true;
    for (const auto& [id, t] : textures) {
        out += std::format("{}\n  \"{}\": {{\"size\": [{}, {}, {}], \"levels\": {}, \"kind\": {}, \"format\": {}, \"d3d_format\": {}, \"samples\": {}, \"target\": {}, \"hash\": \"{:016x}\"}}",
                           first ? "" : ",", id, t->desc.width, t->desc.height, t->desc.depth, t->desc.levels, int(t->desc.kind), int(t->desc.format), t->d3d_format, t->desc.samples,
                           t->render_target || t->depth_stencil, t->content_hash.load(std::memory_order_relaxed));
        first = false;
        if (!t->render_target && !t->depth_stencil) save_target(*t, 0, 0, "textures/" + std::to_string(id));
    }
    out += "}\n}\n";
    write(folder_ / "frame.json", out);
    log::info(log::Cat::Renderer, "frame {} written to {}", f.number, folder_.string());
    return std::filesystem::exists(folder_ / "frame.json");
}
} // namespace xmn::render
