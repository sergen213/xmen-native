#include "render/enhance.h"
#include "core/log.h"
#include "render/clock.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace xmn::render {
using enhanced::Vec3;

void Enhancer::device_lost() {
    pipeline_.reset();
    atlas_ = materials_ = materials_resolved_ = {};
    rays_.clear();
    changed_ = true;
    soft_ = replace_shadows_ = false;
}

void Enhancer::prepare() {
    if (!pipeline_) pipeline_ = std::make_unique<enhanced::Pipeline>(executor_.device());
    if (!std::exchange(changed_, false)) return;
    pipeline_->configure(graphics_, headroom_);
    if (graphics_.shadows == Shadows::Original) atlas_ = {};
    if (!wants_materials()) materials_ = materials_resolved_ = {};
}

gpu::Texture* Enhancer::hdr_light(gpu::Texture* picture, float paper_white, const std::array<uint16_t, 768>* gamma) {
    prepare();
    return pipeline_->hdr_light(picture, paper_white, gamma);
}

void Enhancer::frame_begins(const ScenePoint& p) {
    prepare();
    pipeline_->begin_picture();
    soft_ = replace_shadows_ = replace_ice_ = false;
    tiles_.clear();
    material_ = nullptr;
    const bool scene = p.targets && p.has_camera;
    // Moved draws are only of use when scene_done() puts the pictures together again.
    shift_ = scene ? pipeline_->jitter() : std::array<float, 2>{};
    if (scene) {
        const SceneFacts& f = scene_.read(*p.frame, *p.targets, p.data, {p.view, p.projection});
        replace_shadows_ = graphics_.shadows != Shadows::Original && f.shadows_complete && f.shadows.size() <= enhanced::kMostShadows;
        const bool original = graphics_.shadows != Shadows::Original && !f.shadows.empty() && !replace_shadows_;
        if (original != kept_shadows_) log::debug(log::Cat::Renderer, "picture {}: {}, {} shadows, matched: {}", p.frame->number, original ? "the game's own shadows stay" : "shadows are replaced again", f.shadows.size(), f.shadows_complete);
        kept_shadows_ = original;
        replace_ice_ = graphics_.improved_ice && !f.ice.empty();
    }
    const int64_t now = now_ns();
    if (last_ns_) seconds_ = std::clamp(double(now - last_ns_) / 1e9, 1e-4, 0.25);
    last_ns_ = now;
    if (scene) follow_lights(scene_.facts().lights);
}

bool Enhancer::leave_out(const d3d9::Draw& d) {
    return (replace_shadows_ && (d.caller == caller::kShadowVolume || d.caller == caller::kShadowOverlay)) ||
           (replace_ice_ && std::ranges::contains(scene_.facts().ice, &d));
}

bool Enhancer::describe(const ScenePoint& p, enhanced::SceneInput& in) {
    if (!p.targets || !p.has_camera || !p.targets->color[0] || !p.targets->depth) return false;
    in.color = executor_.lend(*p.targets->color[0]);
    in.depth = executor_.lend(*p.targets->depth);
    in.camera = {p.view, p.projection};
    in.jittered = shift_ != std::array<float, 2>{};
    in.cut = cut_;
    in.seconds = seconds_;
    in.up = {0, -1, 0};                            // the y axis of the world points down
    const SceneFacts& f = scene_.facts();
    in.viewport = f.viewport.width > 0 ? f.viewport : p.viewport;
    in.lights = lights_;
    in.fog = f.fog;
    in.shadows = tiles_;
    in.material = material_;
    in.shadow_atlas = tiles_.empty() ? nullptr : atlas_.get();
    return in.color && in.depth;
}

// The characters once more, as seen from the lights that the game shadows them with. Its vertex shaders stay; only the four rows of
// the matrix from object to clip space are other ones.
void Enhancer::draw_shadow_maps(const ScenePoint& p, bool draw) {
    const SceneFacts& f = scene_.facts();
    const uint32_t size = enhanced::CharacterShadows::tile_size(graphics_.shadows), columns = f.shadows.size() > 4 ? 4 : f.shadows.size() > 1 ? 2 : 1;
    const uint32_t rows = (uint32_t(f.shadows.size()) + columns - 1) / columns, width = size * columns, height = size * rows;
    gpu::Device& device = executor_.device();
    if (!draw) {
        for (const SceneFacts::Shadow& s : f.shadows) tiles_.push_back(enhanced::make_shadow_tile(s.light, s.center, s.radius, {}));
        return;
    }
    if (!atlas_ || atlas_->desc().width < width || atlas_->desc().height < height)
        atlas_ = device.create_texture({.format = gpu::Format::D32F, .width = std::max(width, atlas_ ? atlas_->desc().width : 0), .height = std::max(height, atlas_ ? atlas_->desc().height : 0),
                                        .target = true, .name = "character shadows"});
    if (!atlas_) return;
    device.begin_scope("fx shadow maps");
    gpu::PassDesc pass;
    pass.name = "shadow maps";
    pass.depth = {.texture = atlas_.get(), .load = gpu::Load::Clear};
    // Constants first: uploads belong outside the pass.
    struct Cast { const d3d9::Draw* draw; const gpu::PipelineDesc* desc; gpu::Slice constants; size_t tile; };
    std::vector<Cast> casts;
    std::vector<std::byte> constants;
    for (size_t n = 0; n < f.shadows.size(); ++n) {
        const SceneFacts::Shadow& s = f.shadows[n];
        const std::array<float, 4> area{float(uint32_t(n) % columns * size), float(uint32_t(n) / columns * size), float(size), float(size)};
        tiles_.push_back(enhanced::make_shadow_tile(s.light, s.center, s.radius, area));
        const enhanced::Matrix& m = tiles_.back().clip_from_world;
        const bool volume = s.casters.empty();
        for (const uint32_t c : volume ? std::span<const uint32_t>(&s.volume, 1) : std::span<const uint32_t>(s.casters)) {
            const d3d9::Draw& d = p.frame->draws[c];
            auto* pipeline = static_cast<Pipeline*>(d.pipeline->render_data);
            const gpu::PipelineDesc* desc = pipeline && pipeline->program ? cache_.depth_only(*pipeline) : nullptr;
            if (!desc) continue;
            constants.assign(p.data.begin() + d.vs_float, p.data.begin() + d.vs_float + d.vs_float_bytes);
            const VertexFacts& facts = scene_.of(*d.vs);
            float* const values = reinterpret_cast<float*>(constants.data());
            if (volume) values[facts.volume_limit] = -1e30f; // not stretched it is the character itself
            float* rows4 = values + facts.clip * 4;
            for (int r = 0; r < 4; ++r)
                for (int k = 0; k < 4; ++k) {
                    double sum = k == 3 ? m[size_t(12 + r)] : 0;
                    for (int j = 0; j < 3; ++j) sum += double(m[size_t(j * 4 + r)]) * s.world[size_t(j * 4 + k)];
                    rows4[r * 4 + k] = float(sum);
                }
            casts.push_back({&d, desc, device.upload(constants), n});
        }
    }
    device.begin_pass(pass);
    size_t last = ~size_t(0);
    for (const Cast& c : casts) {
        if (c.tile != last) {
            const auto& a = tiles_[last = c.tile].area;
            device.set_viewport({a[0], a[1], a[2], a[3], 0, 1});
            device.set_scissor({int(a[0]), int(a[1]), int(a[2]), int(a[3])});
        }
        gpu::PipelineDesc desc = *c.desc;
        desc.blend = {};
        desc.cull = gpu::Cull::None;
        desc.stencil = desc.alpha_to_coverage = desc.wireframe = false;
        desc.depth_test = desc.depth_write = true;
        desc.depth_compare = gpu::Compare::LessEqual;
        desc.sample_mask = ~0u;
        executor_.draw_again(*c.draw, desc, c.constants);
    }
    device.end_pass();
    device.end_scope();
}

// Which surfaces shine, by the marks of the game's artists: they are drawn with a picture of the surroundings, and the alpha of their
// texture (or a constant) says how much of it shows.
gpu::Texture* Enhancer::draw_materials(const ScenePoint& p, const enhanced::SceneInput& in) {
    const SceneFacts& f = scene_.facts();
    const bool taa = graphics_.post_aa == PostAa::Taa;
    if (f.mirrors.empty() && !taa) return nullptr;
    gpu::Device& device = executor_.device();
    const gpu::TextureDesc& like = in.color->desc();
    const auto shape = [&](gpu::Ref<gpu::Texture>& t, uint32_t samples) {
        if (t && t->desc().width == like.width && t->desc().height == like.height && t->desc().samples == samples) return;
        t = device.create_texture({.format = gpu::Format::RGBA8, .width = like.width, .height = like.height, .samples = samples, .target = true, .name = "materials"});
    };
    shape(materials_, like.samples);
    if (like.samples > 1) shape(materials_resolved_, 1); else materials_resolved_ = {};
    if (!materials_ || (like.samples > 1 && !materials_resolved_)) return nullptr;
    device.begin_scope("fx materials");
    gpu::PassDesc pass;
    pass.name = "materials";
    pass.color[0] = {.texture = materials_.get(), .load = gpu::Load::Clear, .resolve = materials_resolved_.get()};
    pass.depth = {.texture = in.depth};
    device.begin_pass(pass);
    const auto draw = [&](uint32_t n, bool moves) {
        const d3d9::Draw& d = p.frame->draws[n];
        auto* pipeline = static_cast<Pipeline*>(d.pipeline->render_data);
        if (!pipeline || !pipeline->program || (!d.ps && !moves) || leave_out(d)) return;
        const bool constant = !moves && d.ps->info.float_constants > 1;  // the shader with the strength in c1.w
        const gpu::PipelineDesc* desc = moves ? cache_.variant(*pipeline, 7, "", "    oC0 = vec4(0.0, 1.0, 1.0, 1.0);\n")
                                       : constant ? cache_.variant(*pipeline, 4, "", "    oC0 = vec4(c1.w * 0.3, 0.3, 0.0, 1.0);\n") : cache_.variant(*pipeline, 3, "", "    oC0 = vec4(t0.w * 0.3, 0.3, 0.0, 1.0);\n");
        if (!desc) return;
        gpu::PipelineDesc again = *desc;
        again.blend = {};
        again.stencil = again.alpha_to_coverage = again.depth_write = false;
        again.depth_test = true;
        again.depth_compare = gpu::Compare::LessEqual;
        gpu::Viewport v = d.viewport;
        v.x += shift_[0];
        v.y += shift_[1];
        device.set_viewport(v);
        device.set_scissor(d.scissor);
        executor_.draw_again(d, again);
    };
    // Characters do not mirror: too small and too round for what is on the screen to be of use. But they move by themselves.
    if (graphics_.reflections != Reflections::Off) for (const uint32_t n : f.mirrors) if (!caller::character(p.frame->draws[n].caller)) draw(n, false);
    if (taa) for (const uint32_t n : f.solid) if (caller::character(p.frame->draws[n].caller)) draw(n, true);
    device.end_pass();
    device.end_scope();
    return materials_resolved_ ? materials_resolved_.get() : materials_.get();
}

void Enhancer::follow_lights(std::span<const enhanced::Light> found) {
    for (Lamp& l : lamps_) l.seen = false;
    for (const enhanced::Light& f : found) {
        const auto same = std::ranges::find_if(lamps_, [&](const Lamp& l) {
            float off = 0;
            for (int n = 0; n < 3; ++n) off += std::abs(l.light.position[n] - f.position[n]);
            return !l.seen && l.light.kind == f.kind && off < 0.6f;
        });
        Lamp& l = same != lamps_.end() ? *same : lamps_.emplace_back();
        l.light = f;
        l.seen = true;
    }
    const float up = cut_ ? 1.f : float(seconds_ / 0.25), down = cut_ ? 1.f : float(seconds_ / 1.0);
    for (Lamp& l : lamps_) l.level = std::clamp(l.seen ? l.level + up : l.level - down, 0.f, 1.f);
    std::erase_if(lamps_, [](const Lamp& l) { return l.level <= 0; });
    lights_.clear();
    for (const Lamp& l : lamps_) {
        lights_.push_back(l.light);
        for (float& c : lights_.back().color) c *= l.level;
    }
}

void Enhancer::draw_ice(const enhanced::SceneInput& in) {
    gpu::Device& device = executor_.device();
    gpu::Texture* behind = pipeline_->copy_scene(in.color);
    gpu::Texture* distance = pipeline_->scene_distance();
    device.begin_scope("fx ice");
    if (behind && distance) {
        const enhanced::IceBlock block = pipeline_->ice();
        device.set_uniforms(enhanced::kIceUniforms, device.upload(std::as_bytes(std::span(&block, 1))));
        pipeline_->bind_lights(enhanced::kIceLights);
        device.set_texture(enhanced::kIceScene, behind, {});
        device.set_texture(enhanced::kIceDistance, distance, enhanced::kPoint);
    }
    gpu::PassDesc pass;
    pass.name = "ice";
    pass.color[0] = {.texture = in.color};
    pass.depth = {.texture = in.depth};
    device.begin_pass(pass);
    for (const d3d9::Draw* d : scene_.facts().ice) {
        auto* pipeline = static_cast<Pipeline*>(d->pipeline->render_data);
        if (!pipeline || !pipeline->program) continue;
        const gpu::PipelineDesc* desc = behind && distance ? cache_.variant(*pipeline, 6, enhanced::ice_declarations(), enhanced::ice_code()) : nullptr;
        gpu::Viewport v = d->viewport;
        v.x += shift_[0];
        v.y += shift_[1];
        device.set_viewport(v);
        device.set_scissor(d->scissor);
        device.set_stencil_reference(d->stencil_reference);
        executor_.draw_again(*d, desc ? *desc : pipeline->desc); // it was left out, so it has to appear in any case
    }
    device.end_pass();
    device.set_texture(enhanced::kIceScene, nullptr, {});
    device.set_texture(enhanced::kIceDistance, nullptr, {});
    device.end_scope();
    pipeline_->depth_changed(in);
}

void Enhancer::opaque_done(const ScenePoint& p) {
    const bool traces = graphics_.shadows == Shadows::RayTraced || graphics_.ambient_occlusion == AmbientOcclusion::RayTraced ||
                        graphics_.reflections == Reflections::RayTraced || graphics_.global_illumination == GlobalIllumination::RayTraced;
    enhanced::RayWorld rays;
    if (traces && p.targets && p.has_camera) {
        executor_.device().begin_scope("fx ray scene");
        rays = rays_.build(executor_.device(), *p.frame, p.data, scene_, {p.view, p.projection});
        executor_.device().end_scope();
    }
    if (replace_shadows_) draw_shadow_maps(p, !(rays.scene && graphics_.shadows == Shadows::RayTraced));
    enhanced::SceneInput in;
    if (!describe(p, in)) return;
    in.rays = rays;
    if (wants_materials()) in.material = material_ = draw_materials(p, in);
    pipeline_->opaque_done(in);
    if (replace_ice_) draw_ice(in);
    gpu::Texture* distance = graphics_.soft_particles ? pipeline_->scene_distance() : nullptr;
    if (!distance) return;
    // Slots that the game's draws leave alone, so they stay bound for all of them.
    gpu::Device& device = executor_.device();
    const enhanced::SoftBlock block = pipeline_->soft();
    device.set_uniforms(enhanced::kSoftUniforms, device.upload(std::as_bytes(std::span(&block, 1))));
    device.set_texture(enhanced::kSoftTexture, distance, {.min = gpu::Filter::Nearest, .mag = gpu::Filter::Nearest});
    soft_ = true;
}

const gpu::PipelineDesc* Enhancer::scene_pipeline(Pipeline& p, const d3d9::Draw& d) {
    // Decals lie on a surface and trails of weapons touch their owner: only what the particle systems draw may fade.
    if (!soft_ || !caller::particles(d.caller) || p.desc.depth_write) return nullptr;
    const auto how = enhanced::soft_blend(p.desc.blend[0]);
    return how ? cache_.variant(p, size_t(*how), enhanced::soft_declarations(), enhanced::soft_code(*how)) : nullptr;
}

void Enhancer::scene_done(const ScenePoint& p) {
    enhanced::SceneInput in;
    if (describe(p, in)) pipeline_->scene_done(in);
    cut_ = soft_ = false;
}
} // namespace xmn::render
