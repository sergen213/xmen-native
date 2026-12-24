#include "frames.h"
#include <algorithm>
#include <bit>

namespace xmn::render::test {
using d3d9::Command;
using d3d9::CommandType;
using d3d9::Draw;

namespace {
std::array<float, 4> color_of(uint32_t argb) { return {float(argb >> 16 & 255) / 255, float(argb >> 8 & 255) / 255, float(argb & 255) / 255, float(argb >> 24) / 255}; }
uint64_t hash_of(std::span<const uint32_t> code) { uint64_t h = 0xcbf29ce484222325; for (const uint32_t c : code) h = (h ^ c) * 0x100000001b3; return h; }

// The bytecode of a vs_1_1 shader: dcl_position v0; dp4 oPos.x..w, v0, c10..c13; mov oD0, c0.
std::vector<uint32_t> solid_code() {
    const auto reg = [](uint32_t type, uint32_t number) { return 0x80000000u | (type & 7) << 28 | (type & 0x18) << 8 | number; };
    const auto dst = [&](uint32_t type, uint32_t number, uint32_t mask) { return reg(type, number) | mask << 16; };
    const auto src = [&](uint32_t type, uint32_t number) { return reg(type, number) | 0xe4u << 16; };
    std::vector<uint32_t> c{0xfffe0101, 0x0000001f, 0x80000000, dst(1, 0, 15)};
    for (uint32_t n = 0; n < 4; ++n) c.insert(c.end(), {0x00000009, dst(4, 0, 1u << n), src(1, 0), src(2, 10 + n)});
    c.insert(c.end(), {0x00000001, dst(5, 0, 15), src(2, 0), 0x0000ffff});
    return c;
}
} // namespace

// ---- Scene --------------------------------------------------------------------------------------------------
d3d9::TextureResource* Scene::texture(uint32_t width, uint32_t height, gpu::Format format) {
    auto* t = new d3d9::TextureResource;
    t->id = next_++;
    t->desc = {.format = format, .width = width, .height = height};
    return t;
}
d3d9::TextureResource* Scene::target(uint32_t width, uint32_t height, gpu::Format format, uint32_t samples) {
    auto* t = texture(width, height, format);
    t->desc.target = true;
    t->desc.samples = samples;
    (gpu::is_depth(format) ? t->depth_stencil : t->render_target) = true;
    return t;
}
d3d9::BufferResource* Scene::buffer(uint32_t size, bool index, bool dynamic) {
    auto* b = new d3d9::BufferResource;
    b->id = next_++;
    b->size = size;
    b->index = index;
    b->dynamic = dynamic;
    return b;
}
d3d9::QueryResource* Scene::query() {
    auto* q = new d3d9::QueryResource;
    q->id = next_++;
    return q;
}
d3d9::PipelineState* Scene::copy(const d3d9::PipelineState& p) {
    pipelines_.push_back(std::make_unique<d3d9::PipelineState>(p));
    pipelines_.back()->id = uint32_t(pipelines_.size());
    pipelines_.back()->render_data = nullptr;
    return pipelines_.back().get();
}
d3d9::PipelineState* Scene::flat(bool textured, bool depth, bool blend) {
    d3d9::PipelineState p;
    p.fixed_vertex.pretransformed = true;
    p.fixed_vertex.has_color0 = true;
    p.fixed_vertex.diffuse_source = 1;
    p.fixed_vertex.texcoord_count = 1;
    p.fixed_vertex.texcoord_sizes = 1;
    for (uint8_t n = 0; n < 8; ++n) p.fixed_vertex.texcoord_index[n] = n;
    auto& s = p.fixed_pixel.stages[0];
    s.color_op = s.alpha_op = textured ? 4 : 3;    // modulate : select argument 2
    s.color_arg1 = s.alpha_arg1 = 2;               // texture
    s.color_arg2 = s.alpha_arg2 = 0;               // diffuse
    s.texture_bound = textured;
    p.desc.attribute_count = 3;
    p.desc.attributes[0] = {shader::InPosition, 0, gpu::VertexFormat::Float4, offsetof(Vertex, x)};
    p.desc.attributes[1] = {shader::InColor0, 0, gpu::VertexFormat::Color, offsetof(Vertex, argb)};
    p.desc.attributes[2] = {shader::InTexCoord0, 0, gpu::VertexFormat::Float2, offsetof(Vertex, u)};
    p.desc.strides[0] = sizeof(Vertex);
    p.desc.depth_test = p.desc.depth_write = depth;
    if (blend) p.desc.blend[0] = {.enable = true, .src = gpu::Blend::SrcAlpha, .dst = gpu::Blend::InvSrcAlpha, .src_alpha = gpu::Blend::SrcAlpha, .dst_alpha = gpu::Blend::InvSrcAlpha};
    p.position_stream = 0;
    p.position_format = gpu::VertexFormat::Float4;
    return copy(p);
}
d3d9::PipelineState* Scene::solid() {
    if (!solid_shader_) {
        shaders_.push_back(std::make_unique<d3d9::ShaderResource>());
        solid_shader_ = shaders_.back().get();
        solid_shader_->id = next_++;
        solid_shader_->vertex = true;
        solid_shader_->code = solid_code();
        solid_shader_->hash = hash_of(solid_shader_->code);
        std::string error;
        shader::inspect(solid_shader_->code, solid_shader_->info, error);
    }
    d3d9::PipelineState p;
    p.vs = solid_shader_;
    p.vs_hash = solid_shader_->hash;
    auto& s = p.fixed_pixel.stages[0];
    s.color_op = s.alpha_op = 3;
    s.color_arg2 = s.alpha_arg2 = 0;
    p.desc.attribute_count = 1;
    p.desc.attributes[0] = {0, 0, gpu::VertexFormat::Float3, 0};
    p.desc.strides[0] = 12;
    p.desc.depth_test = p.desc.depth_write = true;
    p.position_stream = 0;
    p.position_format = gpu::VertexFormat::Float3;
    return copy(p);
}

// ---- FrameBuilder ----------------------------------------------------------------------------------------------
FrameBuilder::FrameBuilder(uint64_t number, uint64_t step) : frame_(std::make_unique<d3d9::Frame>()) {
    frame_->number = number;
    frame_->step = step;
}
std::unique_ptr<d3d9::Frame> FrameBuilder::finish(d3d9::TextureResource* back_buffer) {
    frame_->presents = back_buffer != nullptr;
    frame_->back_buffer = back_buffer;
    return std::move(frame_);
}
uint32_t FrameBuilder::data(std::span<const std::byte> bytes, uint32_t alignment) {
    auto& d = frame_->data;
    d.resize((d.size() + alignment - 1) / alignment * alignment);
    const uint32_t at = uint32_t(d.size());
    d.insert(d.end(), bytes.begin(), bytes.end());
    return at;
}
FrameBuilder& FrameBuilder::create(d3d9::TextureResource* t) { command({.type = CommandType::CreateTexture, .texture = t}); return *this; }
FrameBuilder& FrameBuilder::create(d3d9::BufferResource* b) { command({.type = CommandType::CreateBuffer, .buffer = b}); return *this; }
FrameBuilder& FrameBuilder::destroy(d3d9::TextureResource* t) { command({.type = CommandType::DestroyTexture, .texture = t}); return *this; }
FrameBuilder& FrameBuilder::destroy(d3d9::BufferResource* b) { command({.type = CommandType::DestroyBuffer, .buffer = b}); return *this; }
FrameBuilder& FrameBuilder::destroy(d3d9::QueryResource* q) { command({.type = CommandType::DestroyQuery, .query = q}); return *this; }
FrameBuilder& FrameBuilder::fill(d3d9::TextureResource* t, uint32_t argb) {
    const std::vector<uint32_t> pixels(size_t(t->desc.width) * t->desc.height, argb);
    const uint32_t at = data(pixels);
    command({.type = CommandType::UpdateTexture, .texture = t, .region = {.width = t->desc.width, .height = t->desc.height}, .data = at,
             .bytes = uint32_t(pixels.size() * 4), .pitch = t->desc.width * 4});
    return *this;
}
FrameBuilder& FrameBuilder::update(d3d9::BufferResource* b, uint32_t offset, std::span<const std::byte> bytes, bool discard) {
    const uint32_t at = data(bytes);
    command({.type = CommandType::UpdateBuffer, .flags = uint8_t(discard), .buffer = b, .region = {.x = offset}, .data = at, .bytes = uint32_t(bytes.size())});
    return *this;
}
FrameBuilder& FrameBuilder::targets(d3d9::TextureResource* color, d3d9::TextureResource* depth) {
    d3d9::Targets t;
    t.color[0] = color;
    t.depth = depth;
    t.width = (color ? color : depth)->desc.width;
    t.height = (color ? color : depth)->desc.height;
    frame_->targets.push_back(t);
    return *this;
}
FrameBuilder& FrameBuilder::clear(uint32_t argb, float z, gpu::Region r) {
    const d3d9::Targets& t = frame_->targets.back();
    if (r.width == 0) r = {.width = t.width, .height = t.height};
    command({.type = CommandType::Clear, .flags = uint8_t(1 | (t.depth ? 2 : 0)), .index = uint32_t(frame_->targets.size() - 1), .region = r, .color = color_of(argb), .depth = z});
    return *this;
}
FrameBuilder& FrameBuilder::stretch(d3d9::TextureResource* from, d3d9::TextureResource* to, bool linear) {
    command({.type = CommandType::StretchRect, .flags = uint8_t(linear), .texture = to, .source = from, .region = {.width = to->desc.width, .height = to->desc.height},
             .source_region = {.width = from->desc.width, .height = from->desc.height}});
    return *this;
}
FrameBuilder& FrameBuilder::read(d3d9::TextureResource* t, std::promise<std::vector<std::byte>>* p) {
    command({.type = CommandType::ReadTexture, .texture = t, .region = {.width = t->desc.width, .height = t->desc.height}, .result = p});
    return *this;
}
FrameBuilder& FrameBuilder::query(d3d9::QueryResource* q, bool begin) {
    command({.type = begin ? CommandType::QueryBegin : CommandType::QueryEnd, .query = q});
    return *this;
}
Draw& FrameBuilder::add(d3d9::PipelineState* p) {
    const d3d9::Targets& t = frame_->targets.back();
    Draw d;
    d.pipeline = p;
    d.vs = p->vs;
    d.ps = p->ps;
    d.targets = uint32_t(frame_->targets.size() - 1);
    d.viewport = {0, 0, float(t.width), float(t.height), 0, 1};
    d.scissor = {0, 0, int(t.width), int(t.height)};
    d.stream_count = 1;
    shader::DrawParams params;
    params.viewport[2] = float(t.width);
    params.viewport[3] = float(t.height);
    d.params = data(std::as_bytes(std::span(&params, 1)));
    frame_->draws.push_back(d);
    command({.type = CommandType::Draw, .index = uint32_t(frame_->draws.size() - 1)});
    return frame_->draws.back();
}
Draw& FrameBuilder::rectangle(d3d9::PipelineState* p, float x0, float y0, float x1, float y1, uint32_t argb, d3d9::TextureResource* t, float z) {
    const uint32_t at = data(rectangle_vertices(x0, y0, x1, y1, argb, z));
    Draw& d = add(p);
    d.streams[0] = {nullptr, at};
    d.count = d.vertex_count = 6;
    if (t) { d.textures[0].texture = t; d.texture_count = 1; }
    static const shader::FixedVertex fixed{};
    d.fixed_vertex = data(std::as_bytes(std::span(&fixed, 1)));
    return d;
}
Draw& FrameBuilder::from_buffer(d3d9::PipelineState* p, d3d9::BufferResource* b, uint32_t offset, uint32_t count, d3d9::TextureResource* t) {
    Draw& d = add(p);
    d.streams[0] = {b, offset};
    d.count = d.vertex_count = count;
    if (t) { d.textures[0].texture = t; d.texture_count = 1; }
    static const shader::FixedVertex fixed{};
    d.fixed_vertex = data(std::as_bytes(std::span(&fixed, 1)));
    return d;
}
Draw& FrameBuilder::square(d3d9::PipelineState* p, d3d9::BufferResource* b, const std::array<float, 16>& matrix, std::array<float, 4> color) {
    std::vector<float> c(size_t(std::max(14u, p->vs->info.float_constants)) * 4);
    std::ranges::copy(color, c.begin());
    std::ranges::copy(matrix, c.begin() + 40);
    const uint32_t at = data(c);
    Draw& d = add(p);
    d.streams[0] = {b, 0};
    d.count = d.vertex_count = 6;
    d.vs_float = at;
    d.vs_float_bytes = uint32_t(c.size() * 4);
    return d;
}

std::vector<Vertex> rectangle_vertices(float x0, float y0, float x1, float y1, uint32_t argb, float z) {
    const Vertex a{x0, y0, z, 1, argb, 0, 0}, b{x1, y0, z, 1, argb, 1, 0}, c{x0, y1, z, 1, argb, 0, 1}, d{x1, y1, z, 1, argb, 1, 1};
    return {a, b, c, c, b, d};
}
std::vector<float> square_vertices() { return {-.5f, .5f, 0, .5f, .5f, 0, -.5f, -.5f, 0, -.5f, -.5f, 0, .5f, .5f, 0, .5f, -.5f, 0}; }
std::array<float, 16> placed(float x, float y, float z) {
    constexpr float near = 0.1f, far = 1000, q = far / (far - near); // 90 degrees in both directions
    return {1, 0, 0, x, 0, 1, 0, y, 0, 0, q, z * q - near * q, 0, 0, 1, z};
}
} // namespace xmn::render::test
