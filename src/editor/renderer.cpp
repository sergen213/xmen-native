#include "editor/renderer.h"

#include "editor/picture.h"

#include <algorithm>
#include <cstring>
#include <imgui.h>

namespace xmn::editor {
using namespace formats;
namespace {
constexpr const char* mesh_vertex = R"(
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 coordinates;
layout(location = 3) in vec4 tint;
layout(XMN_UBO(0), std140) uniform Item { mat4 view_projection; mat4 place; vec4 color; vec4 forward; vec4 options; };
layout(location = 0) out vec2 uv;
layout(location = 1) out vec4 shade;
void main() {
    uv = coordinates;
    vec3 n = normalize(mat3(place) * normal + vec3(1e-6));
    float light = options.y > 0.5 ? 0.35 + 0.65 * abs(dot(n, forward.xyz)) : 1.0;
    shade = (options.x > 0.5 ? tint : vec4(1.0, 1.0, 1.0, tint.a)) * color * vec4(vec3(light), 1.0);
    gl_Position = view_projection * place * vec4(position, 1.0);
}
)";
constexpr const char* mesh_fragment = R"(
layout(XMN_UBO(0), std140) uniform Item { mat4 view_projection; mat4 place; vec4 color; vec4 forward; vec4 options; };
layout(XMN_TEX(0)) uniform sampler2D image;
layout(location = 0) in vec2 uv;
layout(location = 1) in vec4 shade;
layout(location = 0) out vec4 result;
void main() {
    vec4 c = texture(image, uv) * shade;
    if (options.w > 0.5) c = shade;             // lines of a wire frame
    if (options.z > 0.5) { if (c.a < 0.02) discard; }
    else c.a = 1.0;
    result = c;
}
)";
constexpr const char* line_vertex = R"(
layout(location = 0) in vec3 position;
layout(location = 1) in vec4 tint;
layout(XMN_UBO(0), std140) uniform View { mat4 view_projection; };
layout(location = 0) out vec4 shade;
void main() {
    shade = tint;
    gl_Position = view_projection * vec4(position, 1.0);
}
)";
constexpr const char* line_fragment = R"(
layout(location = 0) in vec4 shade;
layout(location = 0) out vec4 result;
void main() { result = shade; }
)";
constexpr const char* ui_vertex = R"(
layout(location = 0) in vec2 position;
layout(location = 1) in vec2 coordinates;
layout(location = 2) in vec4 tint;
layout(XMN_UBO(0), std140) uniform Screen { vec4 scale; };
layout(location = 0) out vec2 uv;
layout(location = 1) out vec4 shade;
void main() {
    uv = coordinates;
    shade = tint;
    gl_Position = vec4(position.x * scale.x - 1.0, 1.0 - position.y * scale.y, 0.0, 1.0);
}
)";
constexpr const char* ui_fragment = R"(
layout(XMN_TEX(0)) uniform sampler2D image;
layout(location = 0) in vec2 uv;
layout(location = 1) in vec4 shade;
layout(location = 0) out vec4 result;
void main() { result = shade * texture(image, uv); }
)";

struct ItemBlock {
    std::array<float, 16> view_projection, place;
    std::array<float, 4> color, forward, options;
};
std::array<float, 4> floats(std::uint32_t c) {
    return {float(c & 255) / 255, float(c >> 8 & 255) / 255, float(c >> 16 & 255) / 255, float(c >> 24) / 255};
}
template <class T> std::span<const std::byte> bytes_of(std::span<const T> data) { return std::as_bytes(data); }

gpu::BlendTarget blend_of(Blending b) {
    using enum gpu::Blend;
    gpu::BlendTarget t{.enable = b != Blending::Opaque, .src = SrcAlpha, .dst = InvSrcAlpha, .src_alpha = Zero, .dst_alpha = One};
    if (b == Blending::Add) t.dst = One;
    if (b == Blending::Subtract) t.dst = One, t.op = gpu::BlendOp::ReverseSubtract;
    if (b == Blending::Faint) t.src = Constant, t.dst = InvConstant;
    return t;
}
} // namespace

std::vector<Vertex> vertices_of(const Mesh& mesh) {
    std::vector<Vertex> out(mesh.positions.size());
    for (std::size_t i = 0; i < out.size(); ++i) {
        out[i].position = mesh.positions[i];
        if (i < mesh.normals.size()) out[i].normal = mesh.normals[i];
        if (i < mesh.uvs.size()) out[i].uv = mesh.uvs[i];
        if (i < mesh.colors.size()) out[i].color = mesh.colors[i];
    }
    return out;
}

// ---- data ------------------------------------------------------------------------------------------------------------
gpu::Ref<gpu::Texture> Renderer::upload(const formats::Texture& texture) {
    if (texture.levels.empty()) return {};
    const auto format = texture.levels[0].format;
    const auto native = format == PixelFormat::Dxt1 ? gpu::Format::BC1 : format == PixelFormat::Dxt3 ? gpu::Format::BC2 : format == PixelFormat::Dxt5 ? gpu::Format::BC3 : gpu::Format::None;
    const std::uint32_t width = texture.levels[0].width, height = texture.levels[0].height;
    if (native == gpu::Format::None || width % 4 || height % 4) {
        const auto image = decode(texture.levels[0]);
        return image ? upload(*image, true) : gpu::Ref<gpu::Texture>{};
    }
    std::uint32_t levels = 0; // only as many as really halve
    while (levels < texture.levels.size() && texture.levels[levels].width == std::max(1u, width >> levels) && texture.levels[levels].height == std::max(1u, height >> levels)) ++levels;
    auto out = device_.create_texture({.format = native, .width = width, .height = height, .levels = levels, .name = "editor texture"});
    if (!out) return {};
    for (std::uint32_t l = 0; l < levels; ++l) {
        const auto& p = texture.levels[l];
        device_.update_texture(out.get(), {.level = l, .width = p.width, .height = p.height}, std::as_bytes(std::span(p.pixels)), (p.width + 3) / 4 * gpu::block_bytes(native));
    }
    return out;
}

gpu::Ref<gpu::Texture> Renderer::upload(const Image& image, bool smaller_levels) {
    if (!image.width || !image.height) return {};
    std::uint32_t levels = 1;
    if (smaller_levels)
        while (std::max(image.width, image.height) >> levels) ++levels;
    auto out = device_.create_texture({.width = image.width, .height = image.height, .levels = levels, .name = "editor picture"});
    if (!out) return {};
    Image level = image;
    for (std::uint32_t l = 0; l < levels; ++l) {
        if (l) level = half_size(level);
        device_.update_texture(out.get(), {.level = l, .width = level.width, .height = level.height}, std::as_bytes(std::span(level.rgba)), level.width * 4);
    }
    return out;
}

std::vector<Drawable> Renderer::build(const std::vector<Source>& sources) {
    std::vector<Vertex> vertices;
    std::vector<std::uint16_t> indices;
    std::vector<Drawable> out(sources.size());
    for (std::size_t s = 0; s < sources.size(); ++s) {
        const Mesh& mesh = *sources[s].mesh;
        const auto base = static_cast<std::int32_t>(vertices.size());
        const auto own = vertices_of(mesh);
        vertices.insert(vertices.end(), own.begin(), own.end());
        std::vector<const Face*> faces;
        for (const auto& f : mesh.faces) faces.push_back(&f);
        std::ranges::stable_sort(faces, {}, [](const Face* f) { return f->slot; });
        for (std::size_t i = 0; i < faces.size();) {
            Batch batch;
            batch.first = static_cast<std::uint32_t>(indices.size());
            batch.base = base;
            const auto slot = faces[i]->slot;
            // All black: part of a movable thing that only the lights of the game light up.
            for (; i < faces.size() && faces[i]->slot == slot; ++i) {
                indices.insert(indices.end(), faces[i]->vertex.begin(), faces[i]->vertex.end());
                for (const auto v : faces[i]->vertex) batch.lit_by_vertices |= v < mesh.colors.size() && mesh.colors[v] != 0xff000000;
            }
            batch.count = static_cast<std::uint32_t>(indices.size()) - batch.first;
            if (sources[s].surface) sources[s].surface(slot, batch);
            out[s].batches.push_back(std::move(batch));
        }
    }
    if (indices.empty()) return out;
    auto vertex_buffer = device_.create_buffer({.size = vertices.size() * sizeof(Vertex), .vertex = true, .name = "editor vertices"});
    auto index_buffer = device_.create_buffer({.size = indices.size() * 2, .index = true, .name = "editor indices"});
    if (!vertex_buffer || !index_buffer) return out;
    if (indices.size() % 2) indices.push_back(0);
    device_.update_buffer(vertex_buffer.get(), 0, std::as_bytes(std::span(vertices)));
    device_.update_buffer(index_buffer.get(), 0, std::as_bytes(std::span(indices)).first(index_buffer->desc().size / 4 * 4));
    if (index_buffer->desc().size % 4) device_.update_buffer(index_buffer.get(), index_buffer->desc().size - 2, std::as_bytes(std::span(indices)).subspan(index_buffer->desc().size - 2, 2));
    for (auto& d : out) d.vertices = vertex_buffer, d.indices = index_buffer;
    return out;
}

// ---- drawing ---------------------------------------------------------------------------------------------------------
bool Renderer::prepare() {
    if (!mesh_) mesh_ = device_.create_program({mesh_vertex, mesh_fragment, "editor mesh"});
    if (!line_) line_ = device_.create_program({line_vertex, line_fragment, "editor lines"});
    if (!white_) white_ = upload(Image{1, 1, {255, 255, 255, 255}});
    if (mesh_ && line_ && white_) return true;
    error_ = device_.last_error();
    return false;
}

void Renderer::draw_items(const Picture3D& picture, std::span<const DrawItem> items, bool helpers) {
    const Vec3 eye = picture.camera.position, forward = picture.camera.forward();
    struct Draw { const DrawItem* item; const Batch* batch; float distance; int group; };
    std::vector<Draw> draws;
    for (const auto& item : items) {
        if (!item.drawable || !item.drawable->vertices) continue;
        const Vec3 at{item.place.m[12], item.place.m[13], item.place.m[14]};
        for (const auto& b : item.drawable->batches) {
            const int group = helpers ? 2 : b.look.blending != Blending::Opaque ? 2 : b.look.decal ? 1 : 0;
            draws.push_back({&item, &b, dot(at - eye, at - eye), group});
        }
    }
    std::ranges::stable_sort(draws, [](const Draw& a, const Draw& b) { return a.group != b.group ? a.group < b.group : a.group == 2 && a.distance > b.distance; });
    gpu::PipelineDesc p;
    p.program = mesh_.get();
    p.attribute_count = 4;
    p.attributes[0] = {0, 0, gpu::VertexFormat::Float3, offsetof(Vertex, position)};
    p.attributes[1] = {1, 0, gpu::VertexFormat::Float3, offsetof(Vertex, normal)};
    p.attributes[2] = {2, 0, gpu::VertexFormat::Float2, offsetof(Vertex, uv)};
    p.attributes[3] = {3, 0, gpu::VertexFormat::UByte4N, offsetof(Vertex, color)};
    p.strides[0] = sizeof(Vertex);
    p.depth_test = true;
    p.wireframe = picture.options.wireframe && !helpers;
    gpu::SamplerDesc sampler{.mip = gpu::MipFilter::Linear, .u = gpu::Address::Wrap, .v = gpu::Address::Wrap, .anisotropy = std::uint8_t(std::min(8u, device_.info().max_anisotropy))};
    device_.set_blend_constant({0.44f, 0.44f, 0.44f, 0.44f});
    const gpu::Buffer* bound = nullptr;
    const void* bound_moved = nullptr;
    for (const auto& d : draws) {
        const Blending blending = helpers ? Blending::Mix : d.batch->look.blending;
        p.cull = picture.options.cull && !d.batch->look.two_sided && !helpers && !p.wireframe ? gpu::Cull::Clockwise : gpu::Cull::None; // counter-clockwise is the outside
        p.blend[0] = blend_of(blending);
        p.depth_write = blending == Blending::Opaque;
        p.depth_compare = gpu::Compare::LessEqual;
        device_.set_pipeline(p);
        device_.set_depth_bias(d.batch->look.decal ? -2e-6f : 0, d.batch->look.decal ? -1.f : 0);
        if (!d.item->moved.empty()) {
            if (bound_moved != d.item->moved.data()) {
                const auto slice = device_.upload(std::as_bytes(d.item->moved));
                if (!slice.buffer) continue;
                device_.set_vertex_buffer(0, slice.buffer, slice.offset);
                device_.set_index_buffer(d.item->drawable->indices.get(), 0, false);
                bound_moved = d.item->moved.data();
                bound = nullptr;
            }
        } else if (bound != d.item->drawable->vertices.get()) {
            device_.set_vertex_buffer(0, d.item->drawable->vertices.get(), 0);
            device_.set_index_buffer(d.item->drawable->indices.get(), 0, false);
            bound = d.item->drawable->vertices.get();
            bound_moved = nullptr;
        }
        const bool textured = picture.options.textures && d.batch->texture && !helpers;
        ItemBlock block{view_projection_.m, d.item->place.m, floats(d.item->tint), {forward.x, forward.y, forward.z, 0}, {}};
        // The program's vertex shaders take only the colour of the vertices; that of the material is baked into them.
        const auto own = floats(d.batch->color);
        if (!helpers && !(d.batch->lit_by_vertices && picture.options.vertex_colors))
            for (std::size_t c = 0; c < 4; ++c) block.color[c] *= own[c];
        for (std::size_t c = 0; c < 3; ++c) block.color[c] *= picture.options.brightness;
        block.options = {picture.options.vertex_colors && d.batch->lit_by_vertices && !helpers ? 1.f : 0.f, picture.options.shade || !d.batch->lit_by_vertices || helpers ? 1.f : 0.f, blending != Blending::Opaque ? 1.f : 0.f,
                         p.wireframe ? 1.f : 0.f};
        device_.set_uniforms(0, device_.upload(bytes_of(std::span<const ItemBlock>(&block, 1))));
        device_.set_texture(0, textured ? d.batch->texture.get() : white_.get(), sampler);
        device_.draw_indexed(d.batch->first, d.batch->count, d.item->moved.empty() ? d.batch->base : d.batch->base - d.item->drawable->batches[0].base);
    }
    device_.set_depth_bias(0, 0);
}

void Renderer::draw_lines(const std::vector<LineVertex>& lines, gpu::Topology topology, bool depth) {
    if (lines.empty()) return;
    gpu::PipelineDesc p;
    p.program = line_.get();
    p.topology = topology;
    p.attribute_count = 2;
    p.attributes[0] = {0, 0, gpu::VertexFormat::Float3, offsetof(LineVertex, position)};
    p.attributes[1] = {1, 0, gpu::VertexFormat::UByte4N, offsetof(LineVertex, color)};
    p.strides[0] = sizeof(LineVertex);
    p.depth_test = depth;
    p.blend[0] = blend_of(Blending::Mix);
    // Uploads are kept small; a level can have more lines than one upload may hold.
    constexpr std::size_t most = 60000;
    const std::size_t unit = topology == gpu::Topology::Triangles ? 3 : 2;
    device_.set_pipeline(p);
    device_.set_uniforms(0, device_.upload(bytes_of(std::span<const float>(view_projection_.m))));
    for (std::size_t at = 0; at < lines.size(); at += most / unit * unit) {
        const auto part = std::span(lines).subspan(at, std::min(lines.size() - at, most / unit * unit));
        const auto slice = device_.upload(std::as_bytes(part));
        if (!slice.buffer) return;
        device_.set_vertex_buffer(0, slice.buffer, slice.offset);
        device_.draw(0, static_cast<std::uint32_t>(part.size()));
    }
}

gpu::Texture* Renderer::render(int slot, std::uint32_t width, std::uint32_t height, const Picture3D& picture) {
    if (!prepare()) return nullptr;
    width = std::clamp(width, 16u, 8192u), height = std::clamp(height, 16u, 8192u);
    auto& t = targets_[slot];
    const std::uint32_t samples = std::min(4u, device_.info().max_samples);
    if (!t.color || t.color->desc().width != width || t.color->desc().height != height) {
        t.color = device_.create_texture({.width = width, .height = height, .samples = samples, .target = true, .name = "editor view"});
        t.depth = device_.create_texture({.format = gpu::Format::D32F, .width = width, .height = height, .samples = samples, .target = true, .name = "editor depth"});
        t.resolved = samples > 1 ? device_.create_texture({.width = width, .height = height, .target = true, .name = "editor picture"}) : t.color;
        if (!t.color || !t.depth || !t.resolved) {
            error_ = device_.last_error();
            t = {};
            return nullptr;
        }
    }
    view_projection_ = picture.camera.view_projection(float(width) / float(height));
    gpu::PassDesc pass;
    pass.name = "editor view";
    pass.color[0] = {.texture = t.color.get(), .load = gpu::Load::Clear, .resolve = samples > 1 ? t.resolved.get() : nullptr};
    pass.clear_color[0] = picture.background;
    pass.depth = {.texture = t.depth.get(), .load = gpu::Load::Clear, .store = false};
    device_.begin_pass(pass);
    draw_items(picture, picture.items, false);
    draw_items(picture, picture.helpers, true);
    if (!picture.outlined.empty()) {
        Picture3D wires;
        wires.camera = picture.camera;
        wires.options = {.textures = false, .vertex_colors = false, .wireframe = true};
        draw_items(wires, picture.outlined, false);
    }
    draw_lines(picture.triangles, gpu::Topology::Triangles, true);
    draw_lines(picture.lines, gpu::Topology::Lines, true);
    draw_lines(picture.front_lines, gpu::Topology::Lines, false);
    device_.end_pass();
    return t.resolved.get();
}

// ---- Dear ImGui ------------------------------------------------------------------------------------------------------
void Renderer::draw_ui(ImDrawData& data, gpu::Texture* target, bool clear) {
    if (data.Textures)
        for (ImTextureData* t : *data.Textures) {
            auto* own = reinterpret_cast<gpu::Texture*>(std::uintptr_t(t->TexID));
            const auto pitch = std::uint32_t(t->GetPitch());
            if (t->Status == ImTextureStatus_WantCreate) {
                auto made = device_.create_texture({.width = std::uint32_t(t->Width), .height = std::uint32_t(t->Height), .name = "editor letters"});
                if (!made) continue;
                device_.update_texture(made.get(), {.width = std::uint32_t(t->Width), .height = std::uint32_t(t->Height)}, {static_cast<const std::byte*>(t->GetPixels()), std::size_t(pitch) * std::size_t(t->Height)}, pitch);
                t->SetTexID(ImTextureID(reinterpret_cast<std::uintptr_t>(made.get())));
                t->SetStatus(ImTextureStatus_OK);
                ui_textures_.push_back(std::move(made));
            } else if (t->Status == ImTextureStatus_WantUpdates) {
                for (const ImTextureRect& r : t->Updates)
                    device_.update_texture(own, {.x = r.x, .y = r.y, .width = r.w, .height = r.h},
                                           {static_cast<const std::byte*>(t->GetPixelsAt(r.x, r.y)), std::size_t(pitch) * (r.h - 1u) + std::size_t(r.w) * std::size_t(t->BytesPerPixel)}, pitch);
                t->SetStatus(ImTextureStatus_OK);
            } else if (t->Status == ImTextureStatus_WantDestroy && t->UnusedFrames > 0) {
                std::erase_if(ui_textures_, [&](const auto& r) { return r.get() == own; });
                t->SetTexID(ImTextureID_Invalid);
                t->SetStatus(ImTextureStatus_Destroyed);
            }
        }
    if (!ui_) ui_ = device_.create_program({ui_vertex, ui_fragment, "editor windows"});
    if (!ui_) {
        error_ = device_.last_error();
        return;
    }
    gpu::PipelineDesc p;
    p.program = ui_.get();
    p.attribute_count = 3;
    p.attributes[0] = {0, 0, gpu::VertexFormat::Float2, offsetof(ImDrawVert, pos)};
    p.attributes[1] = {1, 0, gpu::VertexFormat::Float2, offsetof(ImDrawVert, uv)};
    p.attributes[2] = {2, 0, gpu::VertexFormat::UByte4N, offsetof(ImDrawVert, col)};
    p.strides[0] = sizeof(ImDrawVert);
    p.blend[0] = {.enable = true, .src = gpu::Blend::SrcAlpha, .dst = gpu::Blend::InvSrcAlpha, .src_alpha = gpu::Blend::One, .dst_alpha = gpu::Blend::InvSrcAlpha};
    const std::array<float, 4> scale{2 / data.DisplaySize.x, 2 / data.DisplaySize.y, 0, 0};
    struct List { gpu::Slice vertices, indices; };
    std::vector<List> lists;
    for (const ImDrawList* l : data.CmdLists)
        lists.push_back({device_.upload(std::as_bytes(std::span(l->VtxBuffer.Data, std::size_t(l->VtxBuffer.Size)))), device_.upload(std::as_bytes(std::span(l->IdxBuffer.Data, std::size_t(l->IdxBuffer.Size))))});
    device_.set_uniforms(0, device_.upload(std::as_bytes(std::span(scale))));
    gpu::PassDesc pass;
    pass.name = "editor windows";
    pass.color[0] = {.texture = target, .load = clear ? gpu::Load::Clear : gpu::Load::Load};
    pass.clear_color[0] = {0.06f, 0.07f, 0.08f, 1};
    device_.begin_pass(pass);
    device_.set_pipeline(p);
    // Pictures of the game are shown pixel by pixel when they are enlarged; letters are never scaled.
    const gpu::SamplerDesc sampler{.min = gpu::Filter::Linear, .mag = gpu::Filter::Linear};
    const int width = int(target->desc().width), height = int(target->desc().height);
    for (int n = 0; n < data.CmdLists.Size; ++n) {
        const auto& list = lists[std::size_t(n)];
        if (!list.vertices.buffer || !list.indices.buffer) continue;
        device_.set_vertex_buffer(0, list.vertices.buffer, list.vertices.offset);
        device_.set_index_buffer(list.indices.buffer, list.indices.offset, sizeof(ImDrawIdx) == 4);
        for (const ImDrawCmd& c : data.CmdLists[n]->CmdBuffer) {
            auto* texture = reinterpret_cast<gpu::Texture*>(std::uintptr_t(c.GetTexID()));
            const int x = std::max(0, int(c.ClipRect.x)), y = std::max(0, int(c.ClipRect.y)), w = std::min(int(c.ClipRect.z), width) - x, h = std::min(int(c.ClipRect.w), height) - y;
            if (c.UserCallback || w <= 0 || h <= 0 || !texture) continue;
            device_.set_scissor({x, y, w, h});
            device_.set_texture(0, texture, sampler);
            device_.draw_indexed(c.IdxOffset, c.ElemCount, std::int32_t(c.VtxOffset));
        }
    }
    device_.end_pass();
}

Image read_back(gpu::Device& device, gpu::Texture* texture) {
    const auto& d = texture->desc();
    const auto data = device.read_texture(texture, {.width = d.width, .height = d.height});
    Image image{d.width, d.height, std::vector<std::uint8_t>(data.size())};
    if (!data.empty()) std::memcpy(image.rgba.data(), data.data(), data.size());
    if (d.format == gpu::Format::BGRA8)
        for (std::size_t i = 0; i + 3 < image.rgba.size(); i += 4) std::swap(image.rgba[i], image.rgba[i + 2]);
    for (std::size_t i = 3; i < image.rgba.size(); i += 4) image.rgba[i] = 255;
    return image;
}
} // namespace xmn::editor
