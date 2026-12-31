#include "render/executor.h"
#include "core/log.h"
#include "render/profile.h"
#include <bit>
#include <cstring>

namespace xmn::render {
using d3d9::BufferResource;
using d3d9::Command;
using d3d9::CommandType;
using d3d9::Draw;
using d3d9::Frame;
using d3d9::kNone;
using d3d9::Targets;
using d3d9::TextureResource;
using log::Cat;

namespace {
constexpr uint32_t kLargePayload = 65536;          // updates of this size are left out of the per-frame upload
constexpr uint32_t kIntBlock = 16 * 16 + 16;
constexpr size_t kSpareBuffers = 32;
enum ClearFlags : uint8_t { ClearColor = 1, ClearDepth = 2, ClearStencil = 4 };

uint32_t level_size(uint32_t size, uint32_t level) { return std::max(1u, size >> level); }
uint32_t layers_of(const gpu::TextureDesc& d) {
    return d.kind == gpu::TextureKind::Cube ? 6 : d.kind == gpu::TextureKind::Tex2DArray ? d.depth : 1;
}
bool covers(const gpu::Region& r, const TextureResource& t, uint32_t level) {
    return r.x == 0 && r.y == 0 && r.width >= level_size(t.desc.width, level) && r.height >= level_size(t.desc.height, level);
}
gpu::Region whole(const TextureResource& t, uint32_t level = 0, uint32_t layer = 0) {
    return {level, layer, 0, 0, 0, level_size(t.desc.width, level), level_size(t.desc.height, level),
            t.desc.kind == gpu::TextureKind::Tex3D ? level_size(t.desc.depth, level) : 1};
}
bool is_target(const TextureResource* t) { return t->render_target || t->depth_stencil; }
bool attached_to(const Targets& t, const TextureResource* r) { return t.depth == r || std::ranges::find(t.color, r) != t.color.end(); }

constexpr const char* kQuadVertex = R"(
layout(XMN_UBO(0), std140) uniform Quad { vec4 rect; vec4 level; };
layout(location = 0) out vec2 uv;
void main() {
    vec2 p = vec2((VERTEX_INDEX << 1) & 2, VERTEX_INDEX & 2);
    uv = rect.xy + p * rect.zw;
    gl_Position = vec4(p.x * 2.0 - 1.0, 1.0 - p.y * 2.0, 0.0, 1.0);
}
)";
constexpr const char* kQuadFragment = R"(
layout(XMN_UBO(0), std140) uniform Quad { vec4 rect; vec4 level; };
layout(XMN_TEX(0)) uniform sampler2D source;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
void main() { color = textureLod(source, uv, level.x); }
)";
} // namespace

Executor::Executor(PipelineCache& cache) : cache_(cache) {}

Executor::~Executor() {
    set_device(nullptr);
    for (TextureResource* t : textures_) { delete static_cast<TextureData*>(t->render_data); t->render_data = nullptr; }
    for (BufferResource* b : buffers_) { delete static_cast<BufferData*>(b->render_data); b->render_data = nullptr; }
    for (d3d9::QueryResource* q : active_queries_) { delete static_cast<QueryData*>(q->render_data); q->render_data = nullptr; }
    for (d3d9::QueryResource* q : waiting_queries_) { delete static_cast<QueryData*>(q->render_data); q->render_data = nullptr; }
}

// ---- resources ----------------------------------------------------------------------------------------------
void Executor::set_device(gpu::Device* device) {
    if (!device) {
        for (TextureResource* t : textures_) { t->gpu = {}; t->resolved = {}; t->resolved_current = false; of(*t).snapshot = {}; }
        for (BufferResource* b : buffers_) b->gpu = {};
        defaults_ = {};
        quad_ = {};
        clears_.clear();
        segments_.clear();
        prepared_.clear();
        replaced_.clear();
        spare_.clear();
        sample_counts_.clear();
        for (auto& part : open_parts_) part->done = true;
        open_parts_.clear();
        running_part_.reset();
        device_ = nullptr;
        return;
    }
    device_ = device;
    const std::array<float, 4> value{0, 0, 0, 1};
    defaults_ = device_->create_buffer({.size = 256, .vertex = true, .name = "defaults"});
    device_->begin_frame();
    if (defaults_) device_->update_buffer(defaults_.get(), 0, std::as_bytes(std::span(value)));
    for (BufferResource* b : buffers_) {
        create_buffer(*b);
        if (const auto& c = of(*b).content; b->gpu && !c.empty()) device_->update_buffer(b->gpu.get(), 0, c);
    }
    for (TextureResource* t : textures_) { create_texture(*t); fill(*t); }
    flush_clears(nullptr);
    device_->end_frame();
}

void Executor::create_texture(TextureResource& t) {
    gpu::TextureDesc desc = t.desc;
    desc.samples = usable_samples(desc.samples);
    t.gpu = device_->create_texture(desc);
    t.resolved = {};
    t.resolved_current = false;
    if (!t.gpu) {
        log::error(Cat::Renderer, "texture {} ({}x{}, format {}) failed: {}", t.id, t.desc.width, t.desc.height, int(t.desc.format), device_->last_error());
        return;
    }
    // Direct3D leaves new targets undefined; black pictures are the same on every driver.
    if (t.desc.target)
        for (uint32_t layer = 0; layer < layers_of(t.desc); ++layer)
            for (uint32_t level = 0; level < t.desc.levels; ++level) {
                const bool depth = gpu::is_depth(t.desc.format);
                defer_clear({&t, uint8_t(level), uint8_t(layer), !depth, depth, gpu::has_stencil(t.desc.format), {}, 1, 0});
            }
}

// Drivers support some counts only, for example 1, 4 and 8: the next higher one, else the next lower one.
uint32_t Executor::usable_samples(uint32_t wanted) {
    if (wanted <= 1) return 1;
    for (const auto& [asked, given] : sample_counts_) if (asked == wanted) return given;
    const auto works = [&](uint32_t samples) {
        for (const gpu::Format f : {gpu::Format::BGRA8, gpu::Format::D24S8})
            if (!device_->create_texture({.format = f, .width = 4, .height = 4, .samples = samples, .sampled = false, .target = true, .name = "sample count"})) return false;
        return true;
    };
    uint32_t given = 1;
    for (uint32_t n = std::bit_ceil(wanted); given == 1 && n <= device_->info().max_samples; n *= 2) if (works(n)) given = n;
    for (uint32_t n = std::bit_ceil(wanted) / 2; given == 1 && n > 1; n /= 2) if (works(n)) given = n;
    if (given != wanted) log::info(Cat::Renderer, "{} samples instead of {}: the driver has no other", given, wanted);
    sample_counts_.emplace_back(wanted, given);
    return given;
}

void Executor::create_buffer(BufferResource& b) {
    b.gpu = device_->create_buffer({.size = b.size, .vertex = !b.index, .index = b.index, .acceleration_input = device_->info().ray_query, .name = "d3d9"});
    if (!b.gpu) log::error(Cat::Renderer, "buffer {} ({} bytes) failed: {}", b.id, b.size, device_->last_error());
}

void Executor::keep(TextureResource& t, const gpu::Region& r, const std::byte* data, uint32_t pitch) {
    TextureData& d = of(t);
    d.content.resize(size_t(t.desc.levels) * layers_of(t.desc));
    auto& level = d.content[r.layer * t.desc.levels + r.level];
    const uint32_t block = gpu::is_compressed(t.desc.format) ? 4 : 1, bytes = gpu::block_bytes(t.desc.format);
    const gpu::Region all = whole(t, r.level, r.layer);
    const size_t row = size_t(all.width + block - 1) / block * bytes, rows = (all.height + block - 1) / block;
    level.resize(row * rows * all.depth);
    const size_t part = size_t(r.width + block - 1) / block * bytes, count = (r.height + block - 1) / block;
    for (uint32_t z = 0; z < r.depth; ++z) {
        std::byte* to = level.data() + ((r.z + z) * rows + r.y / block) * row + size_t(r.x / block) * bytes;
        if (part == row && pitch == row) { std::memcpy(to, data, row * count); data += row * count; continue; }
        for (size_t y = 0; y < count; ++y, to += row, data += pitch) std::memcpy(to, data, part);
    }
}

void Executor::fill(TextureResource& t) {
    if (!t.gpu) return;
    const TextureData& d = of(t);
    const uint32_t block = gpu::is_compressed(t.desc.format) ? 4 : 1;
    for (size_t n = 0; n < d.content.size(); ++n) {
        if (d.content[n].empty()) continue;
        const gpu::Region r = whole(t, uint32_t(n % t.desc.levels), uint32_t(n / t.desc.levels));
        device_->update_texture(t.gpu.get(), r, d.content[n], (r.width + block - 1) / block * gpu::block_bytes(t.desc.format));
    }
    if (d.generated_mips) device_->generate_mips(t.gpu.get());
}

void Executor::destroy(const Command& c) {
    const auto remove = [](auto& list, size_t slot) {
        list[slot] = list.back();
        of(*list[slot]).slot = slot;
        list.pop_back();
    };
    if (c.type == CommandType::DestroyTexture) {
        TextureResource* t = c.texture;
        forget_clears(t);
        if (device_ && t->gpu) { unbind(t->gpu.get()); if (t->resolved) unbind(t->resolved.get()); }
        if (auto* d = static_cast<TextureData*>(t->render_data)) {
            if (device_ && d->snapshot) unbind(d->snapshot.get());
            remove(textures_, d->slot);
            delete d;
        }
        delete t;
    } else if (c.type == CommandType::DestroyBuffer) {
        if (auto* d = static_cast<BufferData*>(c.buffer->render_data)) { remove(buffers_, d->slot); delete d; }
        delete c.buffer;
    } else {
        std::erase(active_queries_, c.query);
        std::erase(waiting_queries_, c.query);
        delete static_cast<QueryData*>(c.query->render_data);
        delete c.query;
    }
}

void Executor::destroy_later(const Command& c) {
    if (hold_destroys_) held_.push_back(c);
    else if (!ops_.empty()) graveyard_.push_back(c);
    else destroy(c);
}

void Executor::release_held() {
    for (const Command& c : held_) destroy(c);
    held_.clear();
}

// ---- clears that wait for their target -------------------------------------------------------------------------
void Executor::defer_clear(PendingClear c) {
    for (PendingClear& p : clears_)
        if (p.texture == c.texture && p.level == c.level && p.layer == c.layer) {
            if (c.color) { p.color = true; p.value = c.value; }
            if (c.depth) { p.depth = true; p.z = c.z; }
            if (c.stencil) { p.stencil = true; p.s = c.s; }
            return;
        }
    clears_.push_back(c);
}

void Executor::clear_now(const PendingClear& c) {
    if (!c.texture->gpu) return;
    gpu::PassDesc pass;
    pass.name = "clear";
    if (c.color) {
        pass.color[0] = {.texture = c.texture->gpu.get(), .level = c.level, .layer = c.layer, .load = gpu::Load::Clear};
        pass.clear_color[0] = c.value;
    } else {
        pass.depth = {.texture = c.texture->gpu.get(), .level = c.level, .layer = c.layer, .load = c.depth ? gpu::Load::Clear : gpu::Load::Load};
        pass.stencil_load = c.stencil ? gpu::Load::Clear : gpu::Load::Load;
        pass.clear_depth = c.z;
        pass.clear_stencil = c.s;
    }
    unbind(c.texture->gpu.get());
    device_->begin_pass(pass);
    device_->end_pass();
    ++stats_.passes;
    c.texture->resolved_current = false;
}

void Executor::flush_clears(const TextureResource* t) {
    if (clears_.empty()) return;
    for (const PendingClear& c : clears_) if (!t || c.texture == t) clear_now(c);
    forget_clears(t);
}

void Executor::forget_clears(const TextureResource* t, int level, int layer) {
    std::erase_if(clears_, [&](const PendingClear& c) {
        return (!t || c.texture == t) && (level < 0 || c.level == level) && (layer < 0 || c.layer == layer);
    });
}

// ---- bindings that outlive a pass ----------------------------------------------------------------------------
void Executor::set_texture(uint32_t slot, gpu::Texture* t, const gpu::SamplerDesc& s, bool srgb) {
    Bound& b = bound_[slot];
    if (b.texture == t && b.srgb == srgb && b.sampler == s) return;
    b = {t, s, srgb};
    device_->set_texture(slot, t, s, srgb);
}
void Executor::set_uniforms(uint32_t slot, const gpu::Slice& s) {
    gpu::Slice& u = uniforms_[slot];
    if (u.buffer == s.buffer && u.offset == s.offset && u.size == s.size) return;
    u = s;
    device_->set_uniforms(slot, s);
}
void Executor::unbind(const gpu::Texture* t) {
    for (uint32_t n = 0; n < bound_.size(); ++n)
        if (bound_[n].texture == t) { bound_[n] = {}; device_->set_texture(n, nullptr, {}); }
}

// ---- copies ---------------------------------------------------------------------------------------------------
gpu::Texture* Executor::readable(TextureResource& t) {
    if (!t.gpu) return nullptr;
    if (is_target(&t)) flush_clears(&t);
    if (samples_of(t) <= 1) return t.gpu.get();
    if (!t.resolved) {
        gpu::TextureDesc d = t.desc;
        d.samples = 1;
        d.sampled = d.target = true;
        d.name = "resolved";
        t.resolved = device_->create_texture(d);
        t.resolved_current = false;
        if (!t.resolved) return nullptr;
    }
    if (!t.resolved_current) {
        device_->resolve_texture(t.gpu.get(), t.resolved.get());
        t.resolved_current = true;
        ++stats_.resolves;
    }
    return t.resolved.get();
}

gpu::Texture* Executor::lend(TextureResource& t) {
    flush_clears(&t);
    if (t.gpu) unbind(t.gpu.get());
    t.resolved_current = false;
    return t.gpu.get();
}

std::span<const std::byte> Executor::contents(const BufferResource& b) {
    if (!b.render_data) return {};
    return static_cast<const BufferData*>(b.render_data)->content;
}

void Executor::draw_again(const Draw& d, const gpu::PipelineDesc& pipeline, const gpu::Slice& vs_float) {
    device_->set_pipeline(pipeline);
    if (defaults_) device_->set_vertex_buffer(d3d9::kDefaultStream, defaults_.get(), 0);
    for (uint32_t s = 0; s < std::min<uint32_t>(d.stream_count, uint32_t(d.streams.size())); ++s) {
        const d3d9::StreamBinding& b = d.streams[s];
        const gpu::Slice from = b.buffer ? gpu::Slice{b.buffer->gpu.get(), b.offset, 0} : slice(b.offset, 0);
        if (!from.buffer) return;
        device_->set_vertex_buffer(s, from.buffer, from.offset);
    }
    const std::array<std::pair<uint32_t, uint32_t>, 6> blocks{{{d.vs_float, d.vs_float_bytes}, {d.vs_int, kIntBlock}, {d.ps_float, d.ps_float_bytes},
        {d.ps_int, kIntBlock}, {d.params, sizeof(shader::DrawParams)}, {d.fixed_vertex, sizeof(shader::FixedVertex)}}};
    for (uint32_t n = 0; n < blocks.size(); ++n)
        if (n == 0 && vs_float.buffer) device_->set_uniforms(0, vs_float);
        else if (blocks[n].first != kNone) device_->set_uniforms(n, slice(blocks[n].first, blocks[n].second));
    for (uint32_t n = 0; n < d.texture_count; ++n) {
        const TextureResource* t = d.textures[n].texture;
        device_->set_texture(n, t && !is_target(t) ? t->gpu.get() : nullptr, d.textures[n].sampler, d.textures[n].srgb);
    }
    if (!d.indexed) { device_->draw(d.first, d.count, d.instances); return; }
    const gpu::Slice indices = d.indices.buffer ? gpu::Slice{d.indices.buffer->gpu.get(), d.indices.offset, 0} : slice(d.indices.offset, 0);
    if (!indices.buffer) return;
    device_->set_index_buffer(indices.buffer, indices.offset, d.index32);
    device_->draw_indexed(d.first, d.count, d.base_vertex, d.instances);
}

void Executor::draw_quad(gpu::Texture* from, const gpu::Region& a, gpu::Texture* to, const gpu::Region& b, gpu::Filter filter) {
    if (!quad_) quad_ = device_->create_program({kQuadVertex, kQuadFragment, "quad"});
    if (!quad_) return;
    const float w = float(level_size(from->desc().width, a.level)), h = float(level_size(from->desc().height, a.level));
    const std::array<float, 8> block{float(a.x) / w, float(a.y) / h, float(a.width) / w, float(a.height) / h, float(a.level), 0, 0, 0};
    unbind(to);
    set_uniforms(0, device_->upload(std::as_bytes(std::span(block))));
    gpu::SamplerDesc s;
    s.min = s.mag = filter;
    s.mip = gpu::MipFilter::Nearest;
    set_texture(0, from, s, false);
    gpu::PassDesc pass;
    pass.name = "copy";
    pass.color[0] = {.texture = to, .level = uint8_t(b.level), .layer = uint16_t(b.layer)};
    device_->begin_pass(pass);
    device_->set_viewport({float(b.x), float(b.y), float(b.width), float(b.height), 0, 1});
    device_->set_scissor({int(b.x), int(b.y), int(b.width), int(b.height)});
    gpu::PipelineDesc p;
    p.program = quad_.get();
    device_->set_pipeline(p);
    device_->draw(0, 3);
    device_->end_pass();
    ++stats_.passes;
}

void Executor::stretch(const Command& c) {
    TextureResource &from = *c.source, &to = *c.texture;
    if (!from.gpu || !to.gpu || &from == &to) return;
    const gpu::Region &a = c.source_region, &b = c.region;
    const bool same_size = a.width == b.width && a.height == b.height, same_format = from.desc.format == to.desc.format;
    flush_clears(&from);
    if (covers(b, to, b.level)) forget_clears(&to, int(b.level), int(b.layer));
    flush_clears(&to);
    if (same_size && same_format && samples_of(from) == samples_of(to)) {
        device_->copy_texture(from.gpu.get(), a, to.gpu.get(), b);
    } else if (gpu::is_depth(from.desc.format) || gpu::is_depth(to.desc.format)) {
        if (same_size && same_format && samples_of(to) == 1) {
            if (gpu::Texture* t = readable(from)) device_->copy_texture(t, a, to.gpu.get(), b);
        } else log::warn(Cat::Renderer, "a depth surface cannot be scaled; copy ignored");
    } else if (gpu::Texture* t = readable(from)) {
        const auto filter = c.flags & 1 ? gpu::Filter::Linear : gpu::Filter::Nearest;
        if (samples_of(to) > 1) draw_quad(t, a, to.gpu.get(), b, filter);
        else if (same_size && same_format) device_->copy_texture(t, a, to.gpu.get(), b);
        else device_->blit_texture(t, a, to.gpu.get(), b, filter);
    }
    to.resolved_current = false;
}

void Executor::color_fill(const Command& c) {
    TextureResource& t = *c.texture;
    if (!t.gpu) return;
    const uint8_t level = uint8_t(c.region.level), layer = uint8_t(c.region.layer);
    if (!t.desc.target) {
        if (covers(c.region, t, level) && t.desc.levels == 1) device_->clear_texture(t.gpu.get(), c.color);
        else log::warn(Cat::Renderer, "ColorFill on a part of an ordinary texture ignored");
        return;
    }
    if (covers(c.region, t, level)) { defer_clear({&t, level, layer, true, false, false, c.color, 1, 0}); return; }
    flush_clears(&t);
    gpu::PassDesc pass;
    pass.name = "fill";
    pass.color[0] = {.texture = t.gpu.get(), .level = level, .layer = layer};
    unbind(t.gpu.get());
    device_->begin_pass(pass);
    device_->clear_attachments(1, c.color, false, 1, false, 0, {int(c.region.x), int(c.region.y), int(c.region.width), int(c.region.height)});
    device_->end_pass();
    ++stats_.passes;
    t.resolved_current = false;
}

void Executor::read_back(const Command& c) {
    std::vector<std::byte> bytes;
    if (gpu::Texture* t = readable(*c.texture)) bytes = device_->read_texture(t, c.region);
    c.result->set_value(std::move(bytes)); // the waiting thread may free the promise now
}

// ---- occlusion queries --------------------------------------------------------------------------------------
// Direct3D lets queries overlap and span render targets; the GPU counts inside one pass and one query at a time. The draws are
// cut into parts wherever a query or a pass begins or ends, and each query adds up the parts it was active in.
void Executor::close_part() {
    if (!running_part_) return;
    device_->end_query(running_part_->gpu);
    open_parts_.push_back(std::move(running_part_));
    running_part_.reset();
}
void Executor::split_query() {
    if (!recording_) return;
    close_part();
    if (active_queries_.empty()) return;
    running_part_ = std::make_shared<QueryPart>();
    running_part_->gpu = device_->begin_query();
    running_part_->divide = formats_.samples;
    for (d3d9::QueryResource* q : active_queries_) static_cast<QueryData*>(q->render_data)->parts.push_back(running_part_);
}
void Executor::begin_query(d3d9::QueryResource& q) {
    if (!q.render_data) q.render_data = new QueryData;
    static_cast<QueryData*>(q.render_data)->parts.clear();
    std::erase(waiting_queries_, &q);
    if (std::ranges::find(active_queries_, &q) == active_queries_.end()) active_queries_.push_back(&q);
    split_query();
}
void Executor::end_query(d3d9::QueryResource& q) {
    if (!q.render_data) q.render_data = new QueryData;
    std::erase(active_queries_, &q);
    if (std::ranges::find(waiting_queries_, &q) == waiting_queries_.end()) waiting_queries_.push_back(&q);
    split_query();
}
bool Executor::poll_queries(bool wait) {
    std::erase_if(open_parts_, [&](const std::shared_ptr<QueryPart>& p) {
        p->done = device_->query_result(p->gpu, p->samples, wait);
        return p->done;
    });
    std::erase_if(waiting_queries_, [](d3d9::QueryResource* q) {
        auto& parts = static_cast<QueryData*>(q->render_data)->parts;
        uint64_t samples = 0;
        for (const auto& p : parts) {
            if (!p->done) return false;
            samples += (p->samples + p->divide - 1) / p->divide;
        }
        parts.clear();
        q->samples.store(samples, std::memory_order_relaxed);
        q->ready.store(true, std::memory_order_release);
        return true;
    });
    return !waiting_queries_.empty();
}

void Executor::answer_with_nothing(Frame& frame) {
    for (const Command& c : frame.commands) {
        switch (c.type) {
        case CommandType::ReadTexture: c.result->set_value({}); break;
        case CommandType::QueryEnd: case CommandType::QueryDone: c.query->ready.store(true, std::memory_order_release); break;
        case CommandType::DestroyTexture: case CommandType::DestroyBuffer: case CommandType::DestroyQuery: destroy(c); break;
        default: break;
        }
    }
}

// ---- data of the frame ------------------------------------------------------------------------------------------
void Executor::upload(const Frame& frame) {
    segments_.clear();
    last_segment_ = 0;
    if (frame.draws.empty()) return;
    const uint32_t size = uint32_t(options_.data.empty() ? frame.data.size() : options_.data.size());
    uint32_t begin = 0;
    const auto add = [&](uint32_t from, uint32_t to) {
        if (from < to) segments_.push_back({from, to, device_->upload({data_ + from, to - from})});
    };
    for (const Command& c : frame.commands)
        if ((c.type == CommandType::UpdateTexture || c.type == CommandType::UpdateBuffer) && c.bytes >= kLargePayload && c.data >= begin) {
            add(begin, c.data);
            begin = (c.data + c.bytes) & ~255u;    // keeps the alignment of what follows
        }
    add(begin, size);
}

gpu::Slice Executor::slice(uint32_t offset, uint64_t size) {
    if (last_segment_ >= segments_.size() || offset < segments_[last_segment_].begin || offset >= segments_[last_segment_].end) {
        const auto it = std::ranges::upper_bound(segments_, offset, {}, &Segment::begin);
        if (it == segments_.begin()) return {};
        last_segment_ = size_t(it - segments_.begin()) - 1;
    }
    const Segment& s = segments_[last_segment_];
    return {s.slice.buffer, s.slice.offset + (offset - s.begin), size};
}

// When the front end forces multisampling on the back buffer and its depth buffer, the game does not know that and combines the
// depth buffer with textures of its own. No interface allows different sample counts in one pass, and some drivers crash, so
// the poorer targets get the richer one's count.
bool Executor::equal_samples(const Targets& t) {
    uint32_t most = 1;
    const auto each = [&](auto action) {
        for (TextureResource* r : t.color) if (r && !action(*r)) return false;
        return !t.depth || action(*t.depth);
    };
    each([&](TextureResource& r) { most = std::max(most, samples_of(r)); return true; });
    return each([&](TextureResource& r) {
        if (samples_of(r) == most) return true;
        gpu::TextureDesc d = r.desc;
        d.samples = most;
        gpu::Ref<gpu::Texture> rich = device_->create_texture(d);
        if (!rich || d.levels > 1 || layers_of(d) > 1) {
            log::error(Cat::Renderer, "texture {} cannot have {} samples; draws into it are left out", r.id, most);
            return false;
        }
        log::debug(Cat::Renderer, "texture {} gets {} samples, like the target it is used with", r.id, most);
        flush_clears(&r);
        r.resolved = std::exchange(r.gpu, std::move(rich));
        if (gpu::is_depth(d.format)) defer_clear({&r, 0, 0, false, true, gpu::has_stencil(d.format), {}, 1, 0});
        else draw_quad(r.resolved.get(), whole(r), r.gpu.get(), whole(r), gpu::Filter::Nearest);
        r.resolved_current = false;
        return true;
    });
}

// ---- collecting a pass ------------------------------------------------------------------------------------------
void Executor::open(const Targets& t) {
    targets_ = &t;
    for (TextureResource* c : t.color) if (c) of(*c).attached = pass_;
    if (t.depth) of(*t.depth).attached = pass_;
}

bool Executor::add_draw(Frame& frame, const Command& c, uint32_t number) {
    const Draw& d = frame.draws[c.index];
    if (d.count == 0 || d.instances == 0 || c.index >= options_.draw_limit) return true;
    const Targets& t = frame.targets[d.targets];
    if (targets_ != &t) {
        if (targets_ && !(*targets_ == t)) return false;
        for (const TextureResource* r : t.color) if (r && !r->gpu) return true;
        if ((t.depth && !t.depth->gpu) || !equal_samples(t)) return true;
        formats_ = formats_of(t);
    }
    Pipeline* p = cache_.get(*d.pipeline, d, formats_);
    if (!p) { ++stats_.skipped_draws; return true; }
    if (options_.hooks && options_.hooks->leave_out(d)) return true; // its pipeline exists now, for draw_again()

    Prepared out;
    out.draw = &d;
    out.pipeline = &p->desc;
    if (scene_depth_ && t.depth == scene_depth_ && !is_flat_draw(frame, d)) {
        out.shifted = true;
        if (p->desc.blend[0].enable)
            if (const gpu::PipelineDesc* other = options_.hooks->scene_pipeline(*p, d)) out.pipeline = other; // NOLINT(clang-analyzer-core.CallAndMessage): scene_depth_ is only set with hooks
    }
    const uint32_t samplers = p->textures & ((1u << d.texture_count) - 1);
    // First only look: when the pass has to end here, nothing may have changed.
    if (!ops_.empty())
        for (uint32_t n = 0; n < d.texture_count; ++n)
            if (const TextureResource* r = d.textures[n].texture; r && samplers >> n & 1 && is_target(r) && attached_to(t, r)) return false;

    for (uint32_t n = 0; n < d.texture_count; ++n) {
        TextureResource* r = d.textures[n].texture;
        if (!r || !(samplers >> n & 1) || !r->gpu) continue;
        TextureData& data = of(*r);
        if (!is_target(r)) out.textures[n] = r->gpu.get();
        else if (!attached_to(t, r) || samples_of(*r) > 1) out.textures[n] = readable(*r);
        else {                                     // reads what it writes: give it the content before this draw
            flush_clears(r);
            if (!data.snapshot) {
                gpu::TextureDesc desc = r->desc;
                desc.name = "snapshot";
                data.snapshot = device_->create_texture(desc);
            }
            if (data.snapshot)
                for (uint32_t layer = 0; layer < layers_of(r->desc); ++layer)
                    for (uint32_t level = 0; level < r->desc.levels; ++level)
                        device_->copy_texture(r->gpu.get(), whole(*r, level, layer), data.snapshot.get(), whole(*r, level, layer));
            out.textures[n] = data.snapshot.get();
            ++stats_.feedback_copies;
        }
        data.sampled = pass_;
        data.sampled_frame = frame_;
    }

    const auto reads = [&](BufferResource& b, uint64_t begin, uint64_t end) {
        BufferData& data = of(b);
        data.pass.add(pass_, begin, end);
        data.frame.add(frame_, begin, end);
    };
    for (uint32_t s = 0; s < std::min<uint32_t>(d.stream_count, uint32_t(d.streams.size())); ++s) {
        const d3d9::StreamBinding& b = d.streams[s];
        if (!b.buffer) { out.streams[s] = slice(b.offset, 0); continue; }
        out.streams[s] = {b.buffer->gpu.get(), b.offset, 0};
        const uint64_t stride = p->desc.strides[s];
        uint64_t begin = b.offset, end = b.buffer->size;
        if (stride == 0) end = begin + 64;
        else if (p->desc.instance_streams >> s & 1) end = begin + d.instances * stride;
        else if (!d.indexed) { begin += d.first * stride; end = begin + d.count * stride; }
        else if (d.vertex_count) { begin += (int64_t(d.base_vertex) + d.min_vertex) * int64_t(stride); end = begin + d.vertex_count * stride; }
        reads(*b.buffer, begin, end);
    }
    if (d.indexed) {
        const uint64_t bytes = d.index32 ? 4 : 2;
        if (d.indices.buffer) {
            out.indices = {d.indices.buffer->gpu.get(), d.indices.offset, 0};
            reads(*d.indices.buffer, d.indices.offset + d.first * bytes, d.indices.offset + (uint64_t(d.first) + d.count) * bytes);
        } else out.indices = slice(d.indices.offset, 0);
        if (!out.indices.buffer) { ++stats_.skipped_draws; return true; }
    }

    if (!targets_) open(t);
    if (options_.wireframe) {
        gpu::PipelineDesc desc = p->desc;
        desc.wireframe = true;
        out.pipeline = &altered_.emplace_back(desc);
    }
    prepared_.push_back(out);
    ops_.push_back({CommandType::Draw, uint32_t(prepared_.size() - 1)});
    if (c.index == options_.highlight) {
        gpu::PipelineDesc desc = p->desc;
        desc.wireframe = true;
        desc.depth_test = desc.depth_write = desc.stencil = false;
        for (gpu::BlendTarget& b : desc.blend) b.enable = false;
        out.pipeline = &altered_.emplace_back(desc);
        prepared_.push_back(out);
        ops_.push_back({CommandType::Draw, uint32_t(prepared_.size() - 1)});
    }
    if (options_.observer) pass_commands_.push_back(number);
    return true;
}

bool Executor::add_clear(Frame& frame, const Command& c, uint32_t number) {
    const Targets& t = frame.targets[c.index];
    const bool color = c.flags & ClearColor, depth = c.flags & ClearDepth && t.depth,
               stencil = c.flags & ClearStencil && t.depth && gpu::has_stencil(t.depth->desc.format);
    bool full = true, touched = false;
    if (color)
        for (size_t n = 0; n < t.color.size(); ++n)
            if (t.color[n]) { full &= covers(c.region, *t.color[n], t.color_level[n]); touched |= in_pass(t.color[n]); }
    if (depth || stencil) { full &= covers(c.region, *t.depth, t.depth_level); touched |= in_pass(t.depth); }

    const bool same = targets_ && (targets_ == &t || *targets_ == t);
    if (full && !touched) {
        if (color)
            for (size_t n = 0; n < t.color.size(); ++n)
                if (t.color[n]) defer_clear({t.color[n], t.color_level[n], t.color_layer[n], true, false, false, c.color, 1, 0});
        if (depth || stencil) defer_clear({t.depth, t.depth_level, t.depth_layer, false, depth, stencil, {}, c.depth, uint8_t(c.stencil)});
        if (options_.observer && same) pass_commands_.push_back(number);
        return true;
    }
    if (targets_ && !same) return false;
    if (!targets_) {
        for (const TextureResource* r : t.color) if (r && !r->gpu) return true;
        if ((t.depth && !t.depth->gpu) || !equal_samples(t)) return true;
        formats_ = formats_of(t);
        open(t);
    }
    ops_.push_back({CommandType::Clear, number});
    if (options_.observer) pass_commands_.push_back(number);
    return true;
}

bool Executor::update_buffer(const Frame& frame, const Command& c) {
    BufferResource& b = *c.buffer;
    if (!b.gpu || c.bytes == 0) return true;
    BufferData& d = of(b);
    const uint64_t begin = c.region.x, end = begin + c.bytes;
    if (options_.replay && !d.rerun) return true;
    if (end > b.size) { log::error(Cat::Renderer, "update of buffer {} is out of range", b.id); return true; }
    if (d.pass.overlap(pass_, begin, end)) {
        if (!(c.flags & 1)) return false;
        // The old content is not needed: give the resource new memory, the earlier draws keep the old one.
        gpu::Ref<gpu::Buffer> fresh;
        const auto spare = std::ranges::find_if(spare_, [&](const auto& s) { return s->desc().size == b.size && s->desc().index == b.index; });
        if (spare != spare_.end()) { fresh = std::move(*spare); *spare = std::move(spare_.back()); spare_.pop_back(); }
        else {
            const gpu::Ref<gpu::Buffer> old = b.gpu;
            create_buffer(b);
            fresh = std::exchange(b.gpu, old);
            if (!fresh) return false;
        }
        replaced_.push_back(std::exchange(b.gpu, std::move(fresh)));
        d.pass = {};
        ++stats_.renamed_buffers;
    }
    if (!options_.replay) {
        d.rerun = d.frame.number == frame_ && (d.rerun || d.frame.overlap(frame_, begin, end));
        if (d.content.empty()) d.content.resize(b.size);
        std::memcpy(d.content.data() + begin, frame.data.data() + c.data, c.bytes);
    }
    device_->update_buffer(b.gpu.get(), begin, {frame.data.data() + c.data, c.bytes});
    if (!ops_.empty()) ++stats_.hoisted_updates;
    return true;
}

bool Executor::update_texture(const Frame& frame, const Command& c) {
    TextureResource& t = *c.texture;
    if (!t.gpu) return true;
    if (!ops_.empty() && in_pass(&t)) return false;
    TextureData& d = of(t);
    if (options_.replay && !d.rerun) return true;
    if (!options_.replay) {
        d.rerun = d.sampled_frame == frame_;
        if (!is_target(&t)) {
            if (c.type == CommandType::GenerateMips) d.generated_mips = true;
            else keep(t, c.region, frame.data.data() + c.data, c.pitch);
        }
    }
    if (is_target(&t)) { flush_clears(&t); t.resolved_current = false; }
    if (c.type == CommandType::GenerateMips) device_->generate_mips(t.gpu.get());
    else device_->update_texture(t.gpu.get(), c.region, {frame.data.data() + c.data, c.bytes}, c.pitch);
    if (!ops_.empty()) ++stats_.hoisted_updates;
    return true;
}

uint32_t Executor::collect(Frame& frame, uint32_t from, uint32_t to) {
    ++pass_;
    targets_ = nullptr;
    ops_.clear();
    prepared_.clear();
    pass_commands_.clear();
    uint32_t n = from;
    for (; n < to; ++n) {
        const Command& c = frame.commands[n];
        switch (c.type) {
        case CommandType::CreateTexture:
            if (options_.replay) break;
            c.texture->render_data = new TextureData;
            of(*c.texture).slot = textures_.size();
            textures_.push_back(c.texture);
            create_texture(*c.texture);
            break;
        case CommandType::CreateBuffer:
            if (options_.replay) break;
            c.buffer->render_data = new BufferData;
            of(*c.buffer).slot = buffers_.size();
            buffers_.push_back(c.buffer);
            create_buffer(*c.buffer);
            break;
        case CommandType::DestroyTexture: case CommandType::DestroyBuffer: case CommandType::DestroyQuery:
            if (!options_.replay) destroy_later(c);
            break;
        case CommandType::UpdateBuffer:
            if (!update_buffer(frame, c)) return n;
            break;
        case CommandType::UpdateTexture: case CommandType::GenerateMips:
            if (!update_texture(frame, c)) return n;
            break;
        case CommandType::Clear:
            if (!add_clear(frame, c, n)) return n;
            break;
        case CommandType::Draw:
            if (!add_draw(frame, c, n)) return n;
            break;
        case CommandType::StretchRect:
            if (in_pass(c.source) || in_pass(c.texture)) return n;
            stretch(c);
            break;
        case CommandType::ColorFill:
            if (in_pass(c.texture)) return n;
            color_fill(c);
            break;
        case CommandType::ReadTexture:
            if (options_.replay) break;
            if (in_pass(c.texture)) return n;
            read_back(c);
            break;
        case CommandType::QueryBegin: case CommandType::QueryEnd:
            if (options_.replay) break;
            if (!ops_.empty()) ops_.push_back({c.type, n});
            else if (c.type == CommandType::QueryBegin) begin_query(*c.query);
            else end_query(*c.query);
            break;
        case CommandType::QueryDone:
            if (!options_.replay) c.query->ready.store(true, std::memory_order_release);
            break;
        case CommandType::Marker: break;
        }
    }
    return n;
}

void Executor::record(Frame& frame) {
    if (!targets_) return;
    XMN_ZONE("record pass");
    const Targets& t = *targets_;
    // A pending clear becomes the load operation only when the pass covers the whole texture.
    const auto fits = [&](const TextureResource& r, uint32_t level) {
        return level_size(r.desc.width, level) == t.width && level_size(r.desc.height, level) == t.height;
    };
    const auto take = [&](TextureResource* r, uint8_t level, uint8_t layer) -> std::optional<PendingClear> {
        for (size_t n = 0; n < clears_.size(); ++n)
            if (clears_[n].texture == r && clears_[n].level == level && clears_[n].layer == layer) {
                const PendingClear c = clears_[n];
                clears_.erase(clears_.begin() + long(n));
                if (fits(*r, level)) return c;
                clear_now(c);
                break;
            }
        return {};
    };
    gpu::PassDesc pass;
    pass.name = "game";
    uint32_t color_mask = 0;
    for (size_t n = 0; n < t.color.size(); ++n) {
        TextureResource* r = t.color[n];
        if (!r) continue;
        color_mask |= 1u << n;
        pass.color[n] = {.texture = r->gpu.get(), .level = t.color_level[n], .layer = t.color_layer[n]};
        if (const auto c = take(r, t.color_level[n], t.color_layer[n])) { pass.color[n].load = gpu::Load::Clear; pass.clear_color[n] = c->value; }
        r->resolved_current = false;
        unbind(r->gpu.get());
    }
    if (t.depth) {
        pass.depth = {.texture = t.depth->gpu.get(), .level = t.depth_level, .layer = t.depth_layer};
        if (const auto c = take(t.depth, t.depth_level, t.depth_layer)) {
            if (c->depth) pass.depth.load = gpu::Load::Clear;
            if (c->stencil) pass.stencil_load = gpu::Load::Clear;
            pass.clear_depth = c->z;
            pass.clear_stencil = c->s;
        }
        t.depth->resolved_current = false;
        unbind(t.depth->gpu.get());
    }

    if (options_.pass_timings) device_->begin_scope(std::format("pass {} {}x{}", stats_.passes, t.width, t.height).c_str());
    device_->begin_pass(pass);
    ++stats_.passes;
    recording_ = true;
    split_query();
    if (defaults_) device_->set_vertex_buffer(d3d9::kDefaultStream, defaults_.get(), 0);

    const gpu::PipelineDesc* pipeline = nullptr;
    std::array<gpu::Slice, 4> streams{};
    gpu::Slice indices;
    bool index32 = false, first = true, shifted = false;
    const Draw* last = nullptr;
    static constexpr gpu::SamplerDesc no_sampler;
    for (const Op& op : ops_) {
        if (op.type != CommandType::Draw) {
            const Command& c = frame.commands[op.index];
            if (op.type == CommandType::QueryBegin) begin_query(*c.query);
            else if (op.type == CommandType::QueryEnd) end_query(*c.query);
            else device_->clear_attachments(c.flags & ClearColor ? color_mask : 0, c.color, c.flags & ClearDepth && t.depth, c.depth,
                                            c.flags & ClearStencil && t.depth && gpu::has_stencil(t.depth->desc.format), uint8_t(c.stencil),
                                            {int(c.region.x), int(c.region.y), int(c.region.width), int(c.region.height)});
            continue;
        }
        const Prepared& p = prepared_[op.index];
        const Draw& d = *p.draw;
        if (p.pipeline != pipeline) device_->set_pipeline(*(pipeline = p.pipeline));
        if (first || p.shifted != shifted || std::memcmp(&d.viewport, &last->viewport, sizeof d.viewport) != 0) {
            gpu::Viewport v = d.viewport;
            if ((shifted = p.shifted)) { v.x += shift_[0]; v.y += shift_[1]; }
            device_->set_viewport(v);
        }
        if (first || std::memcmp(&d.scissor, &last->scissor, sizeof d.scissor) != 0) device_->set_scissor(d.scissor);
        if (first || d.stencil_reference != last->stencil_reference) device_->set_stencil_reference(d.stencil_reference);
        if (first || d.blend_constant != last->blend_constant) device_->set_blend_constant(d.blend_constant);
        if (first || d.depth_bias != last->depth_bias || d.slope_bias != last->slope_bias) device_->set_depth_bias(d.depth_bias, d.slope_bias);
        for (uint32_t s = 0; s < d.stream_count && s < streams.size(); ++s)
            if (p.streams[s].buffer && (p.streams[s].buffer != streams[s].buffer || p.streams[s].offset != streams[s].offset)) {
                streams[s] = p.streams[s];
                device_->set_vertex_buffer(s, streams[s].buffer, streams[s].offset);
            }
        const std::array<std::pair<uint32_t, uint32_t>, 6> blocks{{{d.vs_float, d.vs_float_bytes}, {d.vs_int, kIntBlock}, {d.ps_float, d.ps_float_bytes},
            {d.ps_int, kIntBlock}, {d.params, sizeof(shader::DrawParams)}, {d.fixed_vertex, sizeof(shader::FixedVertex)}}};
        for (uint32_t n = 0; n < blocks.size(); ++n)
            if (blocks[n].first != kNone) set_uniforms(n, slice(blocks[n].first, blocks[n].second));
        for (uint32_t n = 0; n < d.texture_count; ++n) {
            if (p.textures[n]) set_texture(n, p.textures[n], d.textures[n].sampler, d.textures[n].srgb);
            else if (bound_[n].texture) set_texture(n, nullptr, no_sampler, false); // an empty stage reads black
        }
        if (d.indexed) {
            if (p.indices.buffer != indices.buffer || p.indices.offset != indices.offset || d.index32 != index32) {
                indices = p.indices;
                index32 = d.index32;
                device_->set_index_buffer(indices.buffer, indices.offset, index32);
            }
            device_->draw_indexed(d.first, d.count, d.base_vertex, d.instances);
        } else device_->draw(d.first, d.count, d.instances);
        ++stats_.draws;
        first = false;
        last = &d;
    }
    close_part();
    recording_ = false;
    device_->end_pass();
    if (options_.pass_timings) device_->end_scope();

    // Work of the pass is recorded; what it used may go.
    for (const Command& c : graveyard_) destroy(c);
    graveyard_.clear();
    for (auto& b : replaced_) if (spare_.size() < kSpareBuffers) spare_.push_back(std::move(b));
    replaced_.clear();
    if (options_.observer) options_.observer->pass_done(frame, t, pass_commands_);
}

void Executor::execute(Frame& frame, const ExecuteOptions& options) {
    XMN_ZONE("execute frame");
    options_ = options;
    stats_ = {};
    ++frame_;
    data_ = options.data.empty() ? frame.data.data() : options.data.data();
    bound_ = {};
    uniforms_ = {};
    altered_.clear();
    if (!hold_destroys_) release_held();
    upload(frame);

    SceneLayout scene;
    ScenePoint point;
    scene_depth_ = nullptr;
    if (options_.hooks) {
        scene = analyse_scene(frame);
        point.frame = &frame;
        point.data = {data_, frame.data.size()};
        point.has_camera = frame.has_camera;
        point.view = options_.camera ? options_.camera->view : frame.view;
        point.projection = options_.camera ? options_.camera->projection : frame.projection;
        if (scene.targets != kNone) {
            point.targets = &frame.targets[scene.targets];
            point.viewport = frame.draws[frame.commands[scene.first].index].viewport;
        }
        options_.hooks->frame_begins(point);
        shift_ = options_.hooks->scene_shift();
        if (point.targets) scene_depth_ = point.targets->depth;
        bound_ = {}; uniforms_ = {};
    }
    const uint32_t end = uint32_t(frame.commands.size());
    for (uint32_t n = 0; n < end;) {
        if (options_.hooks && (n == scene.opaque_end || n == scene.scene_end || n == scene.hud)) {
            point.command = n;
            if (n == scene.opaque_end) options_.hooks->opaque_done(point);
            if (n == scene.scene_end) options_.hooks->scene_done(point);
            if (n == scene.hud) options_.hooks->before_hud(point);
            for (uint32_t s = 0; s < 16; ++s) device_->set_texture(s, nullptr, {}); // whatever the hooks left there
            bound_ = {}; uniforms_ = {};
        }
        uint32_t stop = end;
        for (const uint32_t border : {scene.opaque_end, scene.scene_end, scene.hud}) if (border > n) stop = std::min(stop, border);
        n = collect(frame, n, stop);
        record(frame);
    }
    flush_clears(nullptr);
    segments_.clear();
    options_ = {};
}

void Executor::execute_resources(Frame& frame) {
    options_ = {};
    options_.draw_limit = 0;
    ++frame_;
    data_ = frame.data.data();
    if (!hold_destroys_) release_held();
    bound_ = {};
    uniforms_ = {};
    for (uint32_t n = 0; n < frame.commands.size(); ++n) {
        switch (frame.commands[n].type) {
        case CommandType::Clear: case CommandType::Draw: case CommandType::StretchRect: case CommandType::ColorFill: break;
        default: collect(frame, n, n + 1);
        }
    }
    options_ = {};
}

// ---- what a frame shows --------------------------------------------------------------------------------------
bool is_flat_draw(const Frame& frame, const Draw& d) {
    if (!d.vs) {
        if (d.pipeline->fixed_vertex.pretransformed || d.fixed_vertex == kNone) return true;
        return frame.at<shader::FixedVertex>(d.fixed_vertex)->projection[11] == 0; // no perspective
    }
    // The last row of the object-to-clip matrix gives w. Most shaders of the game have it in c10 to c13, those of figures with sets of bones in c5 to c8.
    const int rows = d.vs->info.clip_rows;
    if (rows < 0 || d.vs_float == kNone || d.vs_float_bytes < uint32_t(rows + 4) * 16) return true;
    const float* w = frame.at<float>(d.vs_float) + (rows + 3) * 4;
    return w[0] == 0 && w[1] == 0 && w[2] == 0;
}

SceneLayout analyse_scene(const Frame& frame) {
    SceneLayout out;
    if (!frame.presents || !frame.back_buffer) return out;
    const uint64_t area = uint64_t(frame.back_buffer->desc.width) * frame.back_buffer->desc.height;
    // The main scene: the large targets with a depth buffer that receive the most 3D draws.
    std::vector<uint32_t> same(frame.targets.size()), count(frame.targets.size());
    for (uint32_t n = 0; n < frame.targets.size(); ++n) {
        same[n] = n;
        for (uint32_t m = 0; m < n; ++m) if (frame.targets[m] == frame.targets[n]) { same[n] = m; break; }
    }
    std::vector<uint8_t> solid(frame.draws.size());
    for (size_t n = 0; n < frame.draws.size(); ++n) {
        const Draw& d = frame.draws[n];
        const Targets& t = frame.targets[d.targets];
        solid[n] = !is_flat_draw(frame, d);
        if (solid[n] && t.depth && t.color[0] && uint64_t(t.width) * t.height * 2 >= area) ++count[same[d.targets]];
    }
    const auto best = std::ranges::max_element(count);
    if (best == count.end() || *best == 0) return out;
    out.targets = uint32_t(best - count.begin());

    // The game draws the solid world, its blended surfaces, the shadows as one layer over both, the characters, then everything
    // transparent. What is solid is therefore complete only after the last draw that writes depth without blending.
    for (uint32_t n = 0; n < frame.commands.size(); ++n) {
        const Command& c = frame.commands[n];
        if (c.type != CommandType::Draw || !solid[c.index] || same[frame.draws[c.index].targets] != out.targets) continue;
        const gpu::PipelineDesc& p = frame.draws[c.index].pipeline->desc;
        if (out.first == kNone) out.first = out.opaque_end = n;
        if (p.depth_write && !p.blend[0].enable) out.opaque_end = n + 1;
        out.scene_end = n + 1;
    }
    // The glow is laid over the scene as a 2D draw as well, but it reads a render target; the HUD reads ordinary textures.
    for (uint32_t n = out.scene_end; n < frame.commands.size(); ++n) {
        const Command& c = frame.commands[n];
        if (c.type != CommandType::Draw) continue;
        const Draw& d = frame.draws[c.index];
        const TextureResource* color = frame.targets[d.targets].color[0];
        if (color != frame.back_buffer && color != frame.targets[out.targets].color[0]) continue;
        if (std::ranges::any_of(std::span(d.textures).first(d.texture_count), [](const auto& t) { return t.texture && is_target(t.texture); })) continue;
        out.hud = n;
        break;
    }
    return out;
}
} // namespace xmn::render
