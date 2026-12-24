#include "render/enhanced/pipeline.h"
#include <algorithm>

namespace xmn::render::enhanced {
Pipeline::Pipeline(gpu::Device& device) : tools_(device) {}

void Pipeline::configure(const Graphics& wanted, float headroom) {
    Graphics g = wanted;
    notes_.clear();
    const auto instead = [&](auto& option, auto from, auto to, const char* text) {
        if (option != from) return;
        option = to;
        notes_ += notes_.empty() ? text : std::string("; ") + text;
    };
    if (!tools_.device.ray_tracing()) {
        instead(g.ambient_occlusion, AmbientOcclusion::RayTraced, AmbientOcclusion::Gtao, "ambient occlusion: GTAO instead of rays");
        instead(g.reflections, Reflections::RayTraced, Reflections::ScreenSpace, "reflections: screen space instead of rays");
        instead(g.global_illumination, GlobalIllumination::RayTraced, GlobalIllumination::ScreenSpace, "global illumination: screen space instead of rays");
        instead(g.shadows, Shadows::RayTraced, Shadows::Ultra, "shadows: shadow maps instead of rays");
    }
    headroom_ = std::max(headroom, 1.f);
    if (g == options_) return;
    // Targets of passes that are now off go; the others keep their history unless their input changed.
    if (g.ambient_occlusion == AmbientOcclusion::Off) occlusion_ = {};
    if (!g.contact_shadows) contact_ = {};
    if (g.shadows == Shadows::Original) shadows_ = {};
    if (g.global_illumination == GlobalIllumination::Off) bounce_ = {};
    if (g.reflections == Reflections::Off) reflections_ = {};
    if (g.global_illumination == GlobalIllumination::Off && g.reflections == Reflections::Off) radiance_ = {};
    if (g.volumetrics == Volumetrics::Off) air_ = {};
    if (g.bloom <= 0) bloom_ = {};
    if (!g.auto_exposure || g.tone_map == ToneMap::Off) meter_ = {};
    if (g.post_aa != PostAa::Taa) taa_ = {};
    if (g.post_aa != PostAa::Fxaa) fxaa_ = {};
    if (g.post_aa != PostAa::Smaa) smaa_ = {};
    if (g.sharpening <= 0) sharpening_ = {};
    if (g.tone_map != options_.tone_map) reset_ = true; // light is measured in other units
    options_ = g;
    if (!active()) { surfaces_ = {}; grading_ = {}; shown_ = {}; scene_copy_ = depth_copy_ = {}; }
}

bool Pipeline::opaque_active() const {
    return options_.ambient_occlusion != AmbientOcclusion::Off || options_.contact_shadows || options_.global_illumination != GlobalIllumination::Off ||
           options_.reflections != Reflections::Off || options_.soft_particles || options_.improved_ice || options_.shadows != Shadows::Original;
}
bool Pipeline::finish_active() const {
    return options_.volumetrics != Volumetrics::Off || options_.bloom > 0 || options_.tone_map != ToneMap::Off || options_.post_aa != PostAa::Off || options_.sharpening > 0;
}

void Pipeline::reset_history() { reset_ = true; }

void Pipeline::begin_picture() {
    if (!scene_seen_) reset_ = true;               // a menu or a film was shown
    if (prepared_) before_ = now_;
    scene_seen_ = prepared_ = distance_valid_ = normals_valid_ = false;
    shown_ = {};
    ++picture_;
    jitter_ = options_.post_aa == PostAa::Taa ? TemporalAa::jitter(picture_) : std::array<float, 2>{};
}

bool Pipeline::prepare(const SceneInput& in, bool depth) {
    if (!in.color || in.color->desc().width < 64 || in.color->desc().height < 64) return false;
    if (!prepared_) {
        now_ = make_view(in);
        const bool restart = reset_ || in.cut, cut = is_cut(now_, before_, in.metre);
        if (restart || (cut && now_.valid)) meter_.reset();
        if (restart || cut) {
            before_ = {};
            bounce_.reset();
            reflections_.reset();
            taa_.reset();
        }
        reset_ = false;
        prepared_ = scene_seen_ = true;
    }
    FrameBlock f;
    if (now_.valid) f = make_frame(in, now_, before_, in.jittered ? jitter_ : std::array<float, 2>{});
    else {
        const float width = float(in.color->desc().width), height = float(in.color->desc().height);
        f = {.size = {width, height, 1 / width, 1 / height}, .depth = {-1, 2, in.metre, float(in.seconds)}};
    }
    std::vector<GpuLight> lights;
    if (now_.valid) lights = sort_lights(in, now_);
    lights_ = uint32_t(lights.size());
    f.counts[0] = uint32_t(picture_);
    f.counts[1] = lights_;
    f.counts[2] = options_.tone_map == ToneMap::Aces ? 1 : options_.tone_map == ToneMap::Agx ? 2 : 0;
    tools_.frame(f);
    lights_slice_ = enhanced::bind_lights(tools_, lights);
    if (depth && !distance_valid_ && now_.valid && in.depth && in.depth->desc().width == in.color->desc().width && in.depth->desc().height == in.color->desc().height) {
        gpu::Texture* source = in.depth->desc().sampled ? in.depth : tools_.single(in.depth, depth_copy_, true);
        if (source) surfaces_.find_distance(tools_, source);
        distance_valid_ = source && surfaces_.distance;
    }
    return true;
}

void Pipeline::opaque_done(const SceneInput& in) {
    if (!opaque_active() || !prepare(in, true) || !distance_valid_) return;
    const bool contact = options_.contact_shadows && lights_ > 0;
    const bool bounce = options_.global_illumination != GlobalIllumination::Off, mirror = options_.reflections != Reflections::Off && in.material;
    const bool occlusion = options_.ambient_occlusion != AmbientOcclusion::Off, rays = in.rays.scene != nullptr;
    // Without rays in this picture the best of the others stands in.
    const auto usable = [&](auto wanted, auto other) { return !rays && wanted == decltype(wanted)::RayTraced ? other : wanted; };
    const Shadows shadow_kind = usable(options_.shadows, Shadows::Ultra);
    const bool shadows = options_.shadows != Shadows::Original && !in.shadows.empty() && (in.shadow_atlas || shadow_kind == Shadows::RayTraced);
    if (rays) bind_rays(tools_, in.rays);
    if (!contact && !bounce && !mirror && !occlusion && !shadows) return; // soft particles need the distance only
    surfaces_.find_normals(tools_);
    normals_valid_ = bool(surfaces_.normals);
    gpu::Texture* scene = tools_.single(in.color, scene_copy_, true);
    if (!scene || !normals_valid_) return;

    Lighting l;
    if (occlusion) l.occlusion = occlusion_.run(tools_, surfaces_, usable(options_.ambient_occlusion, AmbientOcclusion::Gtao), in.metre);
    if (contact) l.contact = contact_.run(tools_, surfaces_, lights_, in.metre);
    if (shadows) l.shadows = shadows_.run(tools_, surfaces_, in, now_, shadow_kind);
    if (bounce || mirror) radiance_.run(tools_, scene);
    if (bounce) l.bounce = bounce_.run(tools_, surfaces_, radiance_, in.motion, in.metre, rays && options_.global_illumination == GlobalIllumination::RayTraced);
    if (mirror) l.reflections = reflections_.run(tools_, surfaces_, radiance_, in.material, in.motion, in.metre, rays && options_.reflections == Reflections::RayTraced);
    apply_lighting(tools_, surfaces_, l, scene, in.material, in.color);
}

void Pipeline::depth_changed(const SceneInput& in) {
    if (!distance_valid_) return;
    distance_valid_ = false;
    prepare(in, true);
}

void Pipeline::scene_done(const SceneInput& in) {
    const bool taa = options_.post_aa == PostAa::Taa, air = options_.volumetrics != Volumetrics::Off;
    if (!finish_active() || !prepare(in, taa || air)) return;
    gpu::Texture* scene = in.color->desc().sampled ? tools_.single(in.color, scene_copy_, false) : tools_.single(in.color, scene_copy_, true);
    if (!scene) return;
    gpu::Texture* picture = scene;

    if (taa && distance_valid_) picture = taa_.run(tools_, picture, surfaces_, in.motion, in.material);
    GradeInput grade;
    if (air && distance_valid_ && lights_) grade.fog = air_.run(tools_, surfaces_, scene, options_.volumetrics, lights_);
    if (options_.bloom > 0 && picture) {
        grade.bloom = bloom_.run(tools_, picture);
        grade.bloom_strength = float(options_.bloom) / 100;
    }
    const bool curve = options_.tone_map != ToneMap::Off;
    if (curve) {
        grade.stops = float(options_.exposure);
        if (options_.auto_exposure && picture) { meter_.run(tools_, picture); grade.meter = &meter_; }
        grade.headroom = headroom_;
    }
    if (picture && (grade.fog || grade.bloom || grade.stops != 0 || grade.meter || grade.headroom > 1)) {
        grade.scene = picture;
        picture = grading_.run(tools_, surfaces_, grade);
    }
    if (picture && options_.post_aa == PostAa::Smaa) picture = smaa_.run(tools_, picture);
    if (picture && options_.post_aa == PostAa::Fxaa) picture = fxaa_.run(tools_, picture);
    if (picture && options_.sharpening > 0) picture = sharpening_.run(tools_, picture, options_.sharpening);
    if (!picture || picture == scene) return;
    store_picture(tools_, picture, in.color);
    if (headroom_ > 1) shown_ = picture;
}

gpu::Texture* Pipeline::hdr_signal(gpu::Texture* picture, float paper_white, const std::array<uint16_t, 768>* gamma) {
    if (!picture) return nullptr;
    const Toolbox::Scope scope(tools_, "fx HDR signal");
    gpu::Texture* source = tools_.single(picture, picture_copy_, !picture->desc().sampled);
    if (!source) return nullptr;
    const uint32_t width = picture->desc().width, height = picture->desc().height;
    tools_.shape(hdr_, "HDR signal", gpu::Format::RGB10A2, width, height, Toolbox::Use::Target);
    if (gamma) {
        if (!gamma_) gamma_ = tools_.device.create_texture({.format = gpu::Format::RGBA16, .width = 256, .height = 1, .name = "gamma ramp"});
        std::array<uint16_t, 256 * 4> ramp;
        for (size_t n = 0; n < 256; ++n) ramp[n * 4] = (*gamma)[n], ramp[n * 4 + 1] = (*gamma)[256 + n], ramp[n * 4 + 2] = (*gamma)[512 + n], ramp[n * 4 + 3] = 65535;
        if (gamma_) tools_.device.update_texture(gamma_.get(), {.width = 256, .height = 1}, std::as_bytes(std::span(ramp)), 256 * 8);
    }
    gpu::Texture* gain = grading_.gain();
    const bool same_size = shown_ && gain && shown_->desc().width == width && shown_->desc().height == height;
    const struct alignas(16) { float paper_white; int has_scene, has_gamma; } p{paper_white, same_size, gamma && gamma_};
    tools_.parameters(p);
    tools_.read(0, source);
    tools_.read(1, same_size ? shown_.get() : nullptr);
    tools_.read(2, same_size ? gain : nullptr);
    tools_.read(3, gamma_.get());
    tools_.draw(tools_.graphics("screen.vert", "hdr.frag"), hdr_.get());
    return hdr_.get();
}

std::vector<gpu::Timing> Pipeline::timings() const {
    std::vector<gpu::Timing> out;
    for (const gpu::Timing& t : tools_.device.timings())
        if (t.name.starts_with("fx ")) out.push_back({t.name.substr(3), t.milliseconds});
    return out;
}
} // namespace xmn::render::enhanced
