#include "render/pipelines.h"
#include "core/atomic_file.h"
#include "core/log.h"
#include "render/clock.h"
#include "render/keys.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <sys/resource.h>

namespace xmn::render {
using log::Cat;
namespace {
constexpr char kMagic[4] = {'X', 'P', 'L', '1'};
constexpr uint32_t kMaxKnown = 20000, kMaxStages = 20000, kMaxCode = 1 << 16;
constexpr uint32_t kZeroBytes = 16384;             // more than the largest uniform block, and three vertices of any stride

uint64_t hash(std::string_view text) { // FNV-1a
    uint64_t h = 0xcbf29ce484222325;
    for (const char c : text) h = (h ^ uint8_t(c)) * 0x100000001b3;
    return h;
}
} // namespace

TargetFormats formats_of(const d3d9::Targets& t) {
    TargetFormats f;
    for (size_t n = 0; n < t.color.size(); ++n)
        if (t.color[n]) { f.color[n] = t.color[n]->desc.format; f.samples = uint8_t(samples_of(*t.color[n])); }
    if (t.depth) { f.depth = t.depth->desc.format; f.samples = uint8_t(samples_of(*t.depth)); }
    return f;
}

PipelineCache::PipelineCache(const std::filesystem::path& cache_dir, unsigned workers) {
    if (!cache_dir.empty()) {
        file_ = cache_dir / "pipelines.bin";
        load();
    }
    for (unsigned n = 0; n < std::max(1u, workers); ++n) workers_.emplace_back([this] { work(); });
}

PipelineCache::~PipelineCache() {
    {
        const std::lock_guard lock(mutex_);
        stop_ = true;
        jobs_.clear();
    }
    wake_.notify_all();
    workers_.clear();
    if (known_.size() != saved_count_) save();
}

void PipelineCache::set_device(gpu::Device* device) {
    for (auto& [key, entry] : programs_) { entry->program = {}; entry->failed = false; }
    for (auto& p : pipelines_) { p->desc.program = nullptr; p->used_with.clear(); p->variants = {}; }
    warm_targets_.clear();
    zeros_ = {};
    const std::unique_lock lock(device_mutex_);
    device_ = device;
}

void PipelineCache::work() {
    setpriority(PRIO_PROCESS, 0, 5);               // Linux: of this thread only
    std::unique_lock lock(mutex_);
    for (;;) {
        wake_.wait(lock, [&] { return stop_ || !jobs_.empty() || !write_.empty(); });
        if (!write_.empty()) {
            const std::string content = std::exchange(write_, {});
            lock.unlock();
            if (!write_file_atomic(file_, content)) log::warn(Cat::Renderer, "cannot write {}", file_.string());
            lock.lock();
            continue;
        }
        if (stop_) return;
        const auto [vertex, fragment] = jobs_.front();
        jobs_.pop_front();
        lock.unlock();
        std::call_once(vertex->once, translate, std::ref(*vertex));
        std::call_once(fragment->once, translate, std::ref(*fragment));
        if (vertex->result.ok && fragment->result.ok) {
            const std::shared_lock device_lock(device_mutex_);
            if (device_) device_->prepare_program({vertex->result.text, fragment->result.text, ""});
        }
        lock.lock();
    }
}

void PipelineCache::translate(StageText& s) {
    Reader r{std::string_view(s.key).substr(1)};
    uint64_t code_hash = 0;
    switch (s.key[0]) {
    case 'V': { shader::VertexKey k; r(code_hash); visit(r, k); s.result = shader::translate_vertex(s.code, k); break; }
    case 'P': { shader::PixelKey k; r(code_hash); visit(r, k); s.result = shader::translate_pixel(s.code, k); break; }
    case 'v': { shader::FixedVertexKey k; visit(r, k); s.result = shader::fixed_vertex(k); break; }
    case 'p': { shader::FixedPixelKey k; visit(r, k); s.result = shader::fixed_pixel(k); break; }
    default: break;                                // the result stays "not ok", reported below
    }
    if (!s.result.ok) log::error(Cat::Renderer, "{} shader {:016x} cannot be translated: {}", s.vertex ? "vertex" : "pixel", code_hash, s.result.error);
}

StageText* PipelineCache::stage(std::string key, bool vertex, const std::vector<uint32_t>* code) {
    auto& slot = stages_[key];
    if (!slot) {
        slot = std::make_unique<StageText>();
        slot->key = std::move(key);
        slot->vertex = vertex;
        if (code) slot->code = *code;
    }
    return slot.get();
}

std::pair<StageText*, StageText*> PipelineCache::stages_of(const d3d9::PipelineState& p, const d3d9::ShaderResource* vs, const d3d9::ShaderResource* ps) {
    Writer v, f;
    if (vs) { v('V'); v(vs->hash); visit(v, p.vertex_key); }
    else { v('v'); visit(v, p.fixed_vertex); }
    if (ps) { f('P'); f(ps->hash); visit(f, p.pixel_key); }
    else { f('p'); visit(f, p.fixed_pixel); }
    return {stage(std::move(v.bytes), true, vs ? &vs->code : nullptr), stage(std::move(f.bytes), false, ps ? &ps->code : nullptr)};
}

void PipelineCache::announce(const d3d9::Frame& frame) {
    bool added = false;
    std::unique_lock lock(mutex_);
    for (const d3d9::Draw& d : frame.draws) {
        const uint32_t id = d.pipeline->id;
        if (id < seen_.size() && seen_[id]) continue;
        if (id >= seen_.size()) seen_.resize(id + 256);
        seen_[id] = true;
        jobs_.push_back(stages_of(*d.pipeline, d.vs, d.ps));
        added = true;
    }
    lock.unlock();
    if (added) wake_.notify_all();
}

ProgramEntry* PipelineCache::program(StageText* vertex, StageText* fragment) {
    auto& entry = programs_[{vertex, fragment}];
    if (!entry) {
        entry = std::make_unique<ProgramEntry>();
        entry->vertex = vertex;
        entry->fragment = fragment;
        entry->name = std::format("{:c}{:016x} {:c}{:016x}", vertex->key[0], hash(vertex->key), fragment->key[0], hash(fragment->key));
    }
    return entry.get();
}

bool PipelineCache::compile(ProgramEntry& e) {
    if (e.program) return true;
    if (e.failed) return false;
    std::call_once(e.vertex->once, translate, std::ref(*e.vertex));
    std::call_once(e.fragment->once, translate, std::ref(*e.fragment));
    if (e.vertex->result.ok && e.fragment->result.ok) {
        e.program = device_->create_program({e.vertex->result.text, e.fragment->result.text, e.name.c_str()});
        if (e.program) return true;
        if (device_->lost()) return false;
        log::error(Cat::Renderer, "program {} was refused: {}", e.name, device_->last_error());
    }
    e.failed = true;
    return false;
}

Pipeline* PipelineCache::get(d3d9::PipelineState& state, const d3d9::Draw& draw, const TargetFormats& formats) {
    auto* p = static_cast<Pipeline*>(state.render_data);
    if (!p) {
        StageText *vertex, *fragment;
        {
            const std::lock_guard lock(mutex_);
            std::tie(vertex, fragment) = stages_of(state, draw.vs, draw.ps);
        }
        pipelines_.push_back(std::make_unique<Pipeline>());
        p = pipelines_.back().get();
        p->desc = state.desc;
        p->desc.program = nullptr;
        p->program = program(vertex, fragment);
        if (draw.ps) p->textures = draw.ps->info.samplers;
        else
            for (size_t n = 0; n < state.fixed_pixel.stages.size(); ++n)
                if (state.fixed_pixel.stages[n].texture_bound) p->textures |= uint16_t(1u << n);
        for (size_t n = 0; n < p->desc.blend.size(); ++n)
            if (p->desc.blend[n].write_mask) p->color_writes |= 1u << n;
        state.render_data = p;
    }
    if (!p->desc.program) {
        if (!compile(*p->program)) return nullptr;
        p->desc.program = p->program->program.get();
    }
    if (std::ranges::find(p->used_with, formats) == p->used_with.end()) {
        p->used_with.push_back(formats);
        remember(*p, formats);
        ++created_;
    }
    return p;
}

const gpu::PipelineDesc* PipelineCache::variant(Pipeline& p, size_t number, std::string_view declarations, std::string_view code) {
    Pipeline::Variant& v = p.variants[number];
    if (v.program) return &v.desc;
    if (v.failed) return nullptr;
    return make_variant(p, v, number, shader::inject_epilogue(p.program->fragment->result.text, declarations, code));
}
const gpu::PipelineDesc* PipelineCache::depth_only(Pipeline& p) {
    constexpr size_t number = 5;
    Pipeline::Variant& v = p.variants[number];
    if (v.program) return &v.desc;
    if (v.failed) return nullptr;
    std::string text = p.program->fragment->result.text;
    for (size_t at; (at = text.find(") out vec4 oC")) != text.npos;) {
        const size_t begin = text.rfind("layout(", at);
        text.erase(begin, at + 6 - begin);         // leaves ` vec4 oC0;`, an ordinary variable
    }
    return make_variant(p, v, number, text);
}
const gpu::PipelineDesc* PipelineCache::make_variant(Pipeline& p, Pipeline::Variant& v, size_t number, const std::string& text) {
    const std::string name = std::format("{} +{}", p.program->name, number);
    v.program = device_->create_program({p.program->vertex->result.text, text, name.c_str()});
    if (!v.program) {
        v.failed = true;
        log::warn(Cat::Renderer, "program {} was refused: {}", name, device_->last_error());
        return nullptr;
    }
    v.desc = p.desc;
    v.desc.program = v.program.get();
    return &v.desc;
}

void PipelineCache::remember(const Pipeline& p, const TargetFormats& formats) {
    if (file_.empty() || known_.size() >= kMaxKnown) return;
    Writer w;
    w(uint64_t(reinterpret_cast<uintptr_t>(p.program->vertex)));
    w(uint64_t(reinterpret_cast<uintptr_t>(p.program->fragment)));
    visit(w, p.desc);
    for (const gpu::Format f : formats.color) w(f);
    w(formats.depth); w(formats.samples);
    if (!known_keys_.insert(std::move(w.bytes)).second) return;
    known_.push_back({p.program->vertex, p.program->fragment, p.desc, formats});
    known_.back().desc.program = nullptr;
}

// ---- pipelines of earlier runs --------------------------------------------------------------------------
gpu::Texture* PipelineCache::warm_target(gpu::Format format, uint32_t samples) {
    const std::pair key{format, samples};
    for (auto& [k, t] : warm_targets_) if (k == key) return t.get();
    gpu::TextureDesc d;
    d.format = format;
    d.width = d.height = 4;
    d.samples = samples;
    d.sampled = false;
    d.target = true;
    d.name = "warm-up";
    warm_targets_.emplace_back(key, device_->create_texture(d));
    return warm_targets_.back().second.get();
}

bool PipelineCache::warm_one() {
    if (next_warm_ >= warm_.size()) return false;
    Known& k = warm_[next_warm_++];
    ProgramEntry* entry = program(k.vertex, k.fragment);
    if (compile(*entry) && k.formats.samples <= device_->info().max_samples) {
        k.desc.program = entry->program.get();
        gpu::PassDesc pass;
        pass.name = "warm-up";
        bool ok = true, any = false;
        for (size_t n = 0; n < pass.color.size(); ++n)
            if (k.formats.color[n] != gpu::Format::None) {
                pass.color[n].texture = warm_target(k.formats.color[n], k.formats.samples);
                pass.color[n].load = gpu::Load::Clear;
                ok &= pass.color[n].texture != nullptr;
                any = true;
            }
        if (k.formats.depth != gpu::Format::None) {
            pass.depth.texture = warm_target(k.formats.depth, k.formats.samples);
            pass.depth.load = pass.stencil_load = gpu::Load::Clear;
            ok &= pass.depth.texture != nullptr;
            any = true;
        }
        if (!zeros_) {
            zeros_ = device_->create_buffer({.size = kZeroBytes, .vertex = true, .uniform = true, .name = "zeros"});
            if (zeros_) device_->update_buffer(zeros_.get(), 0, std::vector<std::byte>(kZeroBytes));
        }
        if (ok && any && zeros_) {
            // Drivers build the machine code at the first draw, so draw a triangle without area.
            device_->begin_pass(pass);
            device_->set_pipeline(k.desc);
            for (uint32_t n = 0; n < k.desc.attribute_count; ++n) device_->set_vertex_buffer(k.desc.attributes[n].stream, zeros_.get(), 0);
            for (uint32_t n = 0; n < 6; ++n) device_->set_uniforms(n, {zeros_.get(), 0, 4096});
            device_->set_scissor({0, 0, 1, 1});
            device_->draw(0, 3);
            device_->end_pass();
        }
    }
    if (next_warm_ < warm_.size()) return true;
    log::info(Cat::Renderer, "{} pipelines of earlier runs are ready", warm_.size());
    warm_.clear();
    next_warm_ = 0;
    warm_targets_.clear();
    return false;
}

std::string PipelineCache::serialize() const {
    Writer w;
    std::unordered_map<const StageText*, uint32_t> index;
    std::vector<const StageText*> order;
    for (const Known& k : known_)
        for (const StageText* s : {k.vertex, k.fragment})
            if (index.emplace(s, uint32_t(order.size())).second) order.push_back(s);
    w(uint32_t(order.size()));
    for (const StageText* s : order) {
        w(s->vertex);
        w(uint32_t(s->key.size()));
        w.bytes += s->key;
        w(uint32_t(s->code.size()));
        w.bytes.append(reinterpret_cast<const char*>(s->code.data()), s->code.size() * 4);
    }
    w(uint32_t(known_.size()));
    for (const Known& k : known_) {
        w(index[k.vertex]); w(index[k.fragment]);
        visit(w, k.desc);
        for (const gpu::Format f : k.formats.color) w(f);
        w(k.formats.depth); w(k.formats.samples);
    }
    Writer file;
    file.bytes.append(kMagic, sizeof kMagic);
    file(kKeyVersion);
    file(hash(w.bytes));
    return file.bytes + w.bytes;
}

void PipelineCache::load() {
    std::ifstream in(file_, std::ios::binary);
    if (!in) return;
    const std::string content((std::istreambuf_iterator<char>(in)), {});
    Reader r{content};
    uint32_t version = 0, count = 0;
    uint64_t check = 0;
    const std::string_view magic = r.take(sizeof kMagic);
    r(version); r(check);
    if (!r.ok || magic != std::string_view(kMagic, sizeof kMagic) || version != kKeyVersion || check != hash(r.bytes)) {
        log::info(Cat::Renderer, "the list of pipelines is from another version or damaged; starting a new one");
        return;
    }
    std::vector<StageText*> order;
    r(count);
    for (uint32_t n = 0; r.ok && n < std::min(count, kMaxStages); ++n) {
        bool vertex = false;
        uint32_t size = 0;
        r(vertex); r(size);
        const std::string key(r.take(size));
        r(size);
        const std::string_view code = r.take(size_t(std::min(size, kMaxCode)) * 4);
        if (!r.ok || key.empty()) return;
        std::vector<uint32_t> words(code.size() / 4);
        if (!words.empty()) std::memcpy(words.data(), code.data(), code.size());
        order.push_back(stage(key, vertex, &words));
    }
    r(count);
    for (uint32_t n = 0; r.ok && n < std::min(count, kMaxKnown); ++n) {
        uint32_t vertex = 0, fragment = 0;
        Known k{};
        r(vertex); r(fragment);
        visit(r, k.desc);
        for (gpu::Format& f : k.formats.color) r(f);
        r(k.formats.depth); r(k.formats.samples);
        if (!r.ok || vertex >= order.size() || fragment >= order.size()) break;
        k.vertex = order[vertex];
        k.fragment = order[fragment];
        Pipeline p;
        ProgramEntry e;
        e.vertex = k.vertex; e.fragment = k.fragment;
        p.program = &e;
        p.desc = k.desc;
        remember(p, k.formats);
        jobs_.emplace_back(k.vertex, k.fragment);
        warm_.push_back(k);
    }
    saved_count_ = known_.size();
}

void PipelineCache::save_if_changed() {
    if (known_.size() == saved_count_ || now_ns() - last_save_ns_ < 5'000'000'000) return;
    last_save_ns_ = now_ns();
    saved_count_ = known_.size();
    std::string content = serialize();
    {
        const std::lock_guard lock(mutex_);
        write_ = std::move(content);
    }
    wake_.notify_one();
}

void PipelineCache::save() {
    if (file_.empty()) return;
    saved_count_ = known_.size();
    if (!write_file_atomic(file_, serialize())) log::warn(Cat::Renderer, "cannot write {}", file_.string());
}
} // namespace xmn::render
