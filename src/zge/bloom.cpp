// Bloom and saturation, see bloom.h.
#include "zge/bloom.h"
#include "zge/camera.h"
#include "zge/device.h"
#include "zge/material.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/renderer.h"
#include "zge/scene.h"
#include "zge/scene_effects.h"
#include "zge/shader_store.h"
#include "zge/text.h"
#include "zge/xbox_material.h"
#include <array>
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr addr kSaved = 0x4a91230, kPresent = 0x4a91260, kBloomEffect = 0x4aaf534; // kSaved: one for each section
constexpr addr kEventTable = 0x7fb2ec, kEventBaseTable = 0x7ab2c8, kFadeTable = 0x7fb2fc, kEventPool = 0x4ab0ac0, kFadePool = 0x4ab085c,
               kPlainEventPool = 0x4ab08ec, kPlainProcedureTable = 0x7cdd98;
constexpr addr kSaturationColour = 0x85d25c, kSaturationAlpha = 0x85d260, kSaturationAdded = 0x85d264;
constexpr addr kBloomStrength = 0x85d268, kBloomExtreme = 0x85d26c, kBloomLight = 0x85d270;
constexpr float kSigned = 127, kByte = 255, kOfSigned = 0.00787401572f, kOfByte = 0.00392156886f, kMilliseconds = 1000;
BloomSettings& present() { return ref<BloomSettings>(kPresent); }
Camera* camera_behind(const Link* l) { return const_cast<Camera*>(reinterpret_cast<const Camera*>(static_cast<const PoolLink*>(l) + 1)); }
uint8_t scaled(float v, float by) { return uint8_t(int32_t(float(x87(v) * by))); }
void set_values(BloomSettings* s, float light, float extreme, float strength, uint32_t levels) {
    std::memset(s->light, scaled(light, kSigned), sizeof s->light);
    s->extreme = scaled(extreme, kSigned);
    s->strength = scaled(strength, kByte);
    s->blur_levels = uint8_t(levels);
}
} // namespace

// ---- events ------------------------------------------------------------------------------------------------------------------------------
BloomEvent* BloomEvent::construct(uint32_t of_event, ScriptObject* of, float at, float lasts, uint32_t shown, float luminance, uint32_t levels, float above, float amount,
                                  uint32_t pass, uint32_t clear, uint32_t save, uint32_t use_saved) {
    table = kEventTable;
    time = at;
    event = of_event;
    shows = shown;
    light = luminance;
    blur_levels = levels;
    extreme = above;
    strength = amount;
    duration = lasts;
    section = pass;
    clears_depth = clear;
    saves = save;
    uses_saved = use_saved;
    camera = ptr_to(of);
    node.key = event ? event : std::bit_cast<uint32_t>(time);
    if (!ref<uint32_t>(kBloomEffect)) {
        std::memset(static_cast<void*>(&present()), 0, sizeof(BloomSettings));
        present().unknown_00 = 16;
    }
    return this;
}
BloomEvent* BloomEvent::destroy(uint32_t with_memory) {
    table = kEventBaseTable;
    if (with_memory & 1) {
        AnyPtr& unused = ref<ClassPool>(kEventPool).unused;
        *reinterpret_cast<AnyPtr*>(this) = unused;
        unused = {guest::to_guest(this)};
    }
    return this;
}
// What the tables of the plain event and the plain procedure do at their end: a slot of their pool is free again.
void* destroy_plain(void* item, uint32_t with_memory, addr table, addr pool) {
    ref<addr>(guest::to_guest(item)) = table;
    if (with_memory & 1) {
        AnyPtr& unused = ref<ClassPool>(pool).unused;
        *static_cast<AnyPtr*>(item) = unused;
        unused = {guest::to_guest(item)};
    }
    return item;
}
void* destroy_plain_event(void* e, uint32_t with_memory) { return destroy_plain(e, with_memory, kEventBaseTable, kPlainEventPool); }
void* destroy_plain_procedure(void* p, uint32_t with_memory) { return destroy_plain(p, with_memory, kPlainProcedureTable, kFadePool); }

BloomEvent* read_bloom_event(ScriptObject* camera, XmlDocument* x) {
    const port::Temporary<BloomEvent> v;                 // the C library of the original fills it
    read_name(x, "event", 0, &v->event, nullptr);
    read_range(x, "frame", 0, &v->time, nullptr);
    read_flag(x, "state", 0, reinterpret_cast<int32_t*>(&v->shows));
    read_range(x, "luminance", 0, &v->light, nullptr);
    read_range(x, "extremeIntensity", 0, &v->extreme, nullptr);
    read_range(x, "intensity", 0, &v->strength, nullptr);
    read_number(x, "blurLevel", 0, reinterpret_cast<int32_t*>(&v->blur_levels));
    read_range(x, "duration", 0, &v->duration, nullptr);
    read_number(x, "pass", 0, reinterpret_cast<int32_t*>(&v->section));
    read_flag(x, "clearZ", 0, reinterpret_cast<int32_t*>(&v->clears_depth));
    read_flag(x, "save", 0, reinterpret_cast<int32_t*>(&v->saves));
    read_flag(x, "use_save", 0, reinterpret_cast<int32_t*>(&v->uses_saved));
    auto* const made = static_cast<BloomEvent*>(ref<ClassPool>(kEventPool).take());
    return made->construct(v->event, camera, v->time, v->duration, v->shows, v->light, v->blur_levels, v->extreme, v->strength, v->section, v->clears_depth, v->saves, v->uses_saved);
}
void BloomEvent::run(Director* d) {
    if (!d->objects) return;
    SceneObject* const o = d->objects.get()[camera->index].get();
    if (!o) return;
    auto* const c = static_cast<Camera*>(o->target.get());
    float to_light = light, to_extreme = extreme, to_strength = strength;
    uint32_t to_shows = shows, to_levels = blur_levels;
    BloomSettings& saved = ref<BloomSettings>(kSaved + section * uint32_t(sizeof(BloomSettings)));
    if (uses_saved) {
        to_light = float(saved.light[0]) * kOfSigned;
        to_extreme = float(saved.extreme) * kOfSigned;
        to_strength = float(saved.strength) * kOfByte;
        to_shows = saved.shows;
        to_levels = saved.blur_levels;
    }
    BloomSettings& now = present();
    if (duration != 0) {
        auto* const f = static_cast<BloomFade*>(ref<ClassPool>(kFadePool).take());
        f->table = kFadeTable;
        f->unknown_10 = 0;
        f->start = time * kMilliseconds;
        f->end = duration * kMilliseconds + f->start;
        f->shows_from = now.shows;
        f->shows_to = to_shows;
        f->light_from = float(now.light[0]) * kOfSigned;
        f->light_to = to_light;
        f->extreme_from = float(now.extreme) * kOfSigned;
        f->extreme_to = to_extreme;
        f->strength_from = float(now.strength) * kOfByte;
        f->strength_to = to_strength;
        f->levels_from = now.blur_levels;
        f->levels_to = float(to_levels);
        f->section = section;
        f->clears_depth = clears_depth;
        now.camera = ptr_to(c);
        push_back(&d->running, &f->link);
        if (const float end = time + duration; end > d->script->duration) d->script->duration = end;
    } else {
        now.camera = ptr_to(c);
        now.shows = uint8_t(to_shows);
        set_values(&now, to_light, to_extreme, to_strength, to_levels);
        set_section(c, section);
        c->clears_depth[c->section] = clears_depth;
        uint32_t& effect = ref<uint32_t>(kBloomEffect);
        if (!effect) effect = create_effect(name_hash(0, "Bloom"), kPresent);
        else change_effect(effect, kPresent);
        set_section(c, 0);
        c->clears_depth[c->section] = 0;
    }
    if (saves) {
        saved.shows = uint8_t(shows);
        set_values(&saved, light, extreme, strength, blur_levels);
    }
}

int BloomFade::step(Director*, float time) {
    float t = time * kMilliseconds;
    BloomSettings& now = present();
    if (!(t < end)) {
        now.shows = uint8_t(shows_to);
        t = 1;
    } else {
        now.shows = uint8_t(shows_from);
        t = (t - start) / (end - start);
        if (!(t > 0)) t = 0;
    }
    const auto between = [t](float from, float to) { return (x87(to) - x87(from)) * x87(t) + x87(from); };
    std::memset(now.light, scaled((light_to - light_from) * t + light_from, kSigned), sizeof now.light);
    now.extreme = uint8_t(int32_t(between(extreme_from, extreme_to) * x87(kSigned)));
    now.strength = uint8_t(int32_t(between(strength_from, strength_to) * x87(kByte)));
    now.blur_levels = uint8_t(int32_t(between(levels_from, levels_to)));
    Camera* const c = now.camera.get();
    set_section(c, section);
    c->clears_depth[c->section] = clears_depth;
    uint32_t& effect = ref<uint32_t>(kBloomEffect);
    if (!effect) effect = create_effect(name_hash(0, "Bloom"), kPresent);
    else change_effect(effect, kPresent);
    set_section(now.camera.get(), 0);
    now.camera->clears_depth[now.camera->section] = 0;
    return 1 > t;
}

// ---- the effect --------------------------------------------------------------------------------------------------------------------------
Camera* camera_with_pictures() {
    Camera* c = find_camera(Camera::World);
    while (c && !(c->flags & Camera::WithPictures)) {
        const Link* l = reinterpret_cast<const PoolLink*>(c) - 1;
        do l = l->next.get(); while (l && camera_behind(l)->kind != c->kind);
        c = l ? camera_behind(l) : nullptr;
    }
    return c;
}
void stop_bloom(RunningEffect* e) { static_cast<SectionBloom*>(e->camera->section_bloom.get())->shows = 0; }
int create_bloom(RunningEffect* e, const BloomSettings* s) {
    Camera* const c = s->camera ? s->camera.get() : camera_with_pictures();
    e->camera = ptr_to(c);
    auto& bloom = *static_cast<SectionBloom*>(c->section_bloom.get());
    bloom.shows = s->shows;
    bloom.settings = *s;
    return 1;
}
void remove_bloom() {
    uint32_t& effect = ref<uint32_t>(kBloomEffect);
    if (!effect) return;
    remove_effect(effect);
    effect = 0;
}
void set_saturation_colour(float v) { ref<float>(kSaturationColour) = v; }
void set_saturation_alpha(float v) { ref<float>(kSaturationAlpha) = v; }
void set_saturation_added(float v) { ref<float>(kSaturationAdded) = v; }
void set_bloom_strength(float v) { ref<float>(kBloomStrength) = v; }
void set_bloom_extreme(float v) { ref<float>(kBloomExtreme) = v; }
void set_bloom_light(float v) { ref<float>(kBloomLight) = v; }

// ---- saturation --------------------------------------------------------------------------------------------------------------------------
void reset_saturation(Camera* c) {
    constexpr addr kFirst = 0x85d290, kSecond = 0x85d28c;
    constexpr uint32_t kHalfWhite = 0x80ffffff;
    set_saturation(c, 0, 0, 1, 1, 0, ref<uint32_t>(kFirst), ref<uint32_t>(kSecond), kHalfWhite, 1);
}
int set_saturation(Camera* c, uint32_t shows, uint32_t mode, uint32_t adds, uint32_t unknown, uint32_t only_blurred, uint32_t first, uint32_t second, uint32_t colour, uint8_t passes) {
    auto& s = *static_cast<Saturation*>(c->section_saturation.get());
    s.shows = shows;
    s.adds = adds;
    s.unknown_08 = unknown;
    s.only_blurred = only_blurred;
    std::memcpy(s.first, &first, 4);
    std::memcpy(s.second, &second, 4);
    std::memcpy(s.colour, &colour, 4);
    s.mode = mode;
    s.passes = passes;
    return 1;
}
void draw_saturation_once(Camera* c) {
    namespace piece = original::piece;
    enum : uint32_t { ColourWrite = 168, BlendOperation = 171, DepthBias = 195 };
    constexpr uint32_t kKind = 29, kVertices = 18 << 9, kClamp = 3, kPoint = 1, kLinear = 2, kDisable = 1, kTexture = 2, kDiffuse = 0, kModulate = 4;
    constexpr addr kMix = 0x8b8c78, kAdd = 0x8b8d0c, kMode1 = 0x8b8da0, kMode2 = 0x8b8e24, kColourMatrix = 0x8acf1c; // of ShaderPiece
    const auto& s = *static_cast<const Saturation*>(c->section_saturation.get());
    if (!s.shows) return;
    const auto use_picture = [](uint32_t n, addr picture) {
        if (device::texture(n) != picture || ref<uint8_t>(original::kAlwaysSet)) device::set_texture(n, picture);
    };
    ShaderState* const state = shader_state();
    device::set_state(ColourWrite, 15);
    device::set_state(device::ZEnable, 0);
    device::set_state(device::ZWrite, 0);
    device::set_state(device::AlphaBlend, 1);
    device::set_state(device::AlphaReference, 8);
    device::set_state(device::AlphaFunction, device::GreaterOrEqual);
    device::set_state(BlendOperation, 1);
    device::set_state(device::SourceBlend, device::SourceAlpha);
    device::set_state(device::TargetBlend, s.adds ? device::One : device::InverseSourceAlpha);
    device::set_state(device::CullMode, 1);
    for (uint32_t n = 1; n < 4; ++n) use_picture(n, 0);
    for (uint8_t n = 0; n < 2; ++n) state->use_texture_scale(n, 0);
    for (uint32_t n = 0; n < 2; ++n) for (const uint32_t direction : {device::AddressU, device::AddressV}) device::set_sampler(n, direction, kClamp);
    device::set_stage(0, device::ColourOperation, kModulate);
    device::set_stage(0, device::ColourArgument1, kTexture);
    device::set_stage(0, device::ColourArgument2, kDiffuse);
    device::set_stage(0, device::AlphaOperation, kModulate);
    device::set_stage(0, device::AlphaArgument1, kTexture);
    device::set_stage(0, device::AlphaArgument2, kDiffuse);
    for (uint32_t n = 0; n < 2; ++n) {
        device::set_sampler(n, device::MinifyFilter, kLinear);
        device::set_sampler(n, device::MagnifyFilter, kLinear);
        device::set_sampler(n, device::MipFilter, kPoint);
    }
    for (uint32_t n = 1; n < 4; ++n) {
        device::set_stage(n, device::ColourOperation, kDisable);
        device::set_stage(n, device::AlphaOperation, kDisable);
    }
    device::set_state(DepthBias, 0);
    ref<Ptr<MaterialKind>>(ref<addr>(original::kinds::Alpha))->draw(nullptr, kKind, kVertices);

    const auto picture = [c](uint32_t i) { return c->pictures[i]->picture; };
    const bool blurred = s.mode != 1 && s.only_blurred;
    for (uint32_t n = 0; n < 3; ++n) use_picture(n, picture(blurred ? 2 : 2 - n));
    if (!state->use_shader(kKind, kVertices, 1)) {
        start_shader({kKind, kVertices});
        for (const addr p : {piece::pre_0, piece::pre_1, piece::vertex_3, kColourMatrix}) append(ptr<ShaderPiece>(ref<addr>(p)));
        store_shader(state, 0, 0);
        state->use_shader(kKind, kVertices, 1);
    }
    state->use_pixel_shader(ptr<ShaderPiece>(ref<addr>(s.mode == 1 ? kMode1 : s.mode == 2 ? kMode2 : s.adds ? kAdd : kMix)));

    const auto parts = [](const uint8_t* v) { return Vector{float(v[0]) * kOfByte, float(v[1]) * kOfByte, float(v[2]) * kOfByte, float(v[3]) * kOfByte}; };
    const float by = ref<float>(kSaturationColour);
    const Vector first = parts(s.first), second = parts(s.second);
    Vector colour = parts(s.colour);
    colour = {colour.x * by, colour.y * by, colour.z * by, colour.w * ref<float>(s.adds ? kSaturationAdded : kSaturationAlpha)};
    device::set_pixel_constants(1, &first, 1);
    device::set_pixel_constants(2, &second, 1);
    device::set_pixel_constants(3, &colour, 1);
    struct Corner { float x, y, z, w; uint32_t colour; float u, v, u2, v2; };
    const float left = c->area.x - 0.5f, top = c->area.y - 0.5f, bottom = c->area.height + c->area.y - 0.5f, right = c->area.width + c->area.x - 0.5f;
    const uint32_t packed = uint32_t(s.colour[3]) << 24 | uint32_t(s.colour[0]) << 16 | uint32_t(s.colour[1]) << 8 | s.colour[2];
    const port::Temporary<std::array<Corner, 4>> corners;
    *corners = {{{left, bottom, 0.1f, 1, packed, 0, 1, 0, 1}, {left, top, 0.1f, 1, packed, 0, 0, 0, 0},
                              {right, bottom, 0.1f, 1, packed, 1, 1, 1, 1}, {right, top, 0.1f, 1, packed, 1, 0, 1, 0}}};
    device::draw(device::Strip, 2, corners->data(), sizeof(Corner));
    use_picture(0, 0);
    device::set_state(device::ZEnable, 1);
    device::set_state(device::ZWrite, 1);
}
void draw_saturation(Camera* c) {
    uint32_t drawn = 0;
    do draw_saturation_once(c); while (++drawn < static_cast<const Saturation*>(c->section_saturation.get())->passes);
}

// ---- bloom -------------------------------------------------------------------------------------------------------------------------------
namespace {
constexpr uint32_t kFlat = 29;                           // kind of a shader: corners in points of the picture
enum BlendOperation : uint32_t { AddBoth = 1, TargetMinusSource = 3 };
constexpr uint32_t kBlendOperation = 171;
void draw_flat() { ref<Ptr<MaterialKind>>(ref<addr>(original::kinds::Alpha))->draw(nullptr, kFlat, 0); }
void blend(uint32_t operation) {
    device::set_state(device::SourceBlend, device::One);
    device::set_state(device::TargetBlend, device::One);
    device::set_state(kBlendOperation, operation);
}
addr blur_shader() {
    constexpr addr kBlurShader = 0x4aaf6dc;
    return ref<addr>(kBlurShader);
}
} // namespace
void create_blur_vertex_shader(uint32_t kind, uint32_t vertices) {
    constexpr addr kPlacesPiece = 0x8b2754;
    start_shader({kind, vertices});
    for (const addr p : {original::piece::pre_0, kPlacesPiece}) append(ptr<ShaderPiece>(ref<addr>(p)));
    store_shader(shader_state(), 0, 0);
}

int blur(addr target, bool by_alpha, addr from, uint32_t count, const BlurPoint* points, float part_x, float part_y, const device::Rectangle* to, const device::Rectangle* area, uint8_t first_replaces) {
    constexpr uint32_t kAtOnce = 4, kKind = 24, kVertices = 11 << 9, kSelect = 1, kClamp = 3, kPoint = 1, kLinear = 2, kTransform = 24, kPlaces = 11;
    constexpr uint32_t kSolid = 3, kFog = 28, kLighting = 137, kStencilEnable = 52;
    const auto use_picture = [](uint32_t n, addr picture) { if (device::texture(n) != picture || ref<uint8_t>(original::kAlwaysSet)) device::set_texture(n, picture); };
    device::forget_states();
    const addr old_target = device::target(), old_depth = device::depth_target();
    const addr surface = device::surface_of(target);
    device::set_target(surface);
    device::set_depth_target(0);
    device::release(surface);
    const device::Size size = device::size_of(from), whole = device::size_of(target);
    const device::Rectangle all{0, 0, int32_t(size.width), int32_t(size.height)};
    if (!area) area = &all;
    device::Rectangle into{0, 0, int32_t(whole.width), int32_t(whole.height)};
    if (to) into = *to;
    else {
        into.right = int32_t(float(area->right - area->left) / part_x);
        into.bottom = int32_t(float(area->bottom - area->top) / part_y);
    }
    device::set_state(kLighting, 0);
    device::set_state(device::FillMode, kSolid);
    device::set_state(device::AlphaTest, 0);
    device::set_state(device::ZEnable, 0);
    device::set_state(kStencilEnable, 0);
    device::set_state(kFog, 0);
    device::set_state(device::AlphaBlend, !first_replaces);
    device::set_state(kBlendOperation, AddBoth);
    device::set_state(device::SourceBlend, by_alpha ? device::SourceAlpha : device::One);
    device::set_state(device::TargetBlend, device::One);
    for (uint32_t n = 0; n < kAtOnce; ++n) {
        use_picture(n, from);
        device::set_stage(n, device::ColourOperation, kSelect);
        device::set_stage(n, device::AlphaOperation, kSelect);
        device::set_stage(n, kTransform, 0);
        device::set_stage(n, kPlaces, n);
        device::set_sampler(n, device::AddressU, kClamp);
        device::set_sampler(n, device::AddressV, kClamp);
        device::set_sampler(n, device::MipFilter, kPoint);
        device::set_sampler(n, device::MinifyFilter, kLinear);
        device::set_sampler(n, device::MagnifyFilter, kLinear);
    }
    device::set_pixel_shader(blur_shader());
    ShaderState* const state = shader_state();
    if (!state->use_shader(kKind, kVertices, 1)) {
        create_blur_vertex_shader(kKind, kVertices);
        state->use_shader(kKind, kVertices, 1);
    }

    struct Corner { float x, y, z, w, always_0; struct { float u, v; } at[kAtOnce]; };
    static_assert(sizeof(Corner) == 0x34);
    const port::Temporary<std::array<Corner, 4>> corners;
    const float left = float(into.left) - 0.5f, top = float(into.top) - 0.5f, right = float(into.right) - 0.5f, bottom = float(into.bottom) - 0.5f;
    *corners = {{{left, top, 1, 1, 0, {}}, {right, top, 1, 1, 0, {}}, {left, bottom, 1, 1, 0, {}}, {right, bottom, 1, 1, 0, {}}}};
    device::set_scissor(into);
    const x87 point_u = x87(1.0f) / size.width, point_v = x87(1.0f) / size.height;
    const float step_u = float(point_u * part_x), step_v = float(part_y * point_v);
    const float u0 = float(area->left * point_u), v0 = float(area->top * point_v), u1 = float(area->right * point_u), v1 = float(area->bottom * point_v);
    for (uint32_t i = 0, n = 0; i < count; ++i) {
        const BlurPoint& p = points[i];
        const float by_u = p.x * step_u, by_v = p.y * step_v;
        auto& c = *corners;
        c[0].at[n] = {by_u + u0, by_v + v0};
        c[1].at[n] = {by_u + u1, by_v + v0};
        c[2].at[n] = {by_u + u0, by_v + v1};
        c[3].at[n] = {by_u + u1, by_v + v1};
        if (++n < kAtOnce && i != count - 1) continue;
        for (; n < kAtOnce; ++n) use_picture(n, 0);
        const float weight = 0 > p.weight ? 0 - p.weight : p.weight; // that of the last point counts for all four
        const Vector weights{weight, weight, weight, weight};
        device::set_pixel_constants(0, &weights, 1);
        device::set_pixel_constants(1, &weights, 1);
        device::draw(device::Strip, 2, corners->data(), sizeof(Corner));
        device::set_state(device::AlphaBlend, 1);
        n = 0;
    }
    for (uint32_t n = 0; n < kAtOnce; ++n) {
        use_picture(n, 0);
        device::set_stage(n, device::ColourOperation, kSelect);
        device::set_stage(n, device::AlphaOperation, kSelect);
        device::set_sampler(n, device::MipBias, 0);
    }
    device::set_target(old_target);
    if (old_target) device::release(old_target);
    if (old_depth) {
        device::set_depth_target(old_depth);
        device::release(old_depth);
    }
    device::forget_states();
    device::set_pixel_shader(0);
    return 0;
}
void draw_bloom(Camera* c) {
    constexpr uint32_t kMostLevels = 4;
    constexpr addr kBloomPixels = 0x8b8bec;              // of a ShaderPiece
    const auto& bloom = *static_cast<const SectionBloom*>(c->section_bloom.get());
    if (!bloom.shows) return;
    const BloomSettings& s = bloom.settings;
    const float weight = float(s.extreme) * ref<float>(kBloomExtreme) * kOfByte;
    const port::Temporary<std::array<BlurPoint, 4>> cross, square;
    *cross = {{{weight, 3, 0}, {weight, -3, 0}, {weight, 0, 3}, {weight, 0, -3}}};
    *square = {{{weight, 1.5f, -1.5f}, {weight, -1.5f, -1.5f}, {weight, -1.5f, 1.5f}, {weight, 1.5f, 1.5f}}};
    draw_flat();

    // The picture without what is too dark to shine.
    const auto dark = [](uint8_t v) { return uint32_t(uint8_t(int32_t(float(x87(v) * ref<float>(kBloomLight))))); };
    const uint32_t colour = dark(s.light[0]) << 16 | dark(s.light[1]) << 8 | dark(s.light[2]);
    Area& screen = ptr<Camera>(ref<addr>(original::kDrawnCamera))->area;
    constexpr addr kWidth = 0x838578, kHeight = 0x83857c;
    screen.width = float(ref<int32_t>(kWidth));
    screen.height = float(ref<int32_t>(kHeight));
    struct Corner { float x, y, z, w; uint32_t colour; float u, v; };
    const port::Temporary<std::array<Corner, 4>> corners;
    const float left = screen.x - 0.5f, top = screen.y - 0.5f, right = screen.x + screen.width - 0.5f, bottom = screen.y + screen.height - 0.5f;
    *corners = {{{left, bottom, 0.1f, 1, colour, 0, 1}, {left, top, 0.1f, 1, colour, 0, 0}, {right, bottom, 0.1f, 1, colour, 1, 1}, {right, top, 0.1f, 1, colour, 1, 0}}};
    const auto draw = [&] { device::draw(device::Strip, 2, corners->data(), sizeof(Corner)); };
    ShaderState* const state = shader_state();
    state->use_pixel_shader(nullptr);
    const addr old_target = device::target(), old_depth = device::depth_target();
    set_flat_states();
    blend(TargetMinusSource);
    const addr picture = c->pictures[1]->picture, surface = device::surface_of(picture);
    device::set_target(surface);
    device::set_depth_target(0);
    draw();
    device::release(surface);
    // The smaller pictures the same way, and each goes into the large one, blurred.
    for (uint32_t i = 1, levels = s.blur_levels + 1u > kMostLevels ? kMostLevels - 1 : s.blur_levels; i < levels; ++i) {
        set_flat_states();
        blend(TargetMinusSource);
        draw_flat();
        const addr smaller = c->pictures[1 + i]->picture, part = device::surface_of(smaller);
        device::set_target(part);
        device::set_depth_target(0);
        draw();
        const float size = 1.0f / float(1 << i);
        blur(picture, false, smaller, 4, (i == 2 ? square : cross)->data(), size, size, nullptr, nullptr, 0);
        device::release(part);
    }
    device::set_target(old_target);
    device::set_depth_target(old_depth);
    device::release(old_depth);
    device::release(old_target);

    // And now over the picture.
    set_flat_states();
    draw_flat();
    blend(AddBoth);
    state->use_pixel_shader(ptr<ShaderPiece>(ref<addr>(kBloomPixels)));
    const Vector strength{1, 1, 1, float(s.strength) * ref<float>(kBloomStrength) * kOfByte};
    device::set_pixel_constants(0, &strength, 1);
    device::put_texture(0, c->pictures[1]->picture);
    device::set_state(device::StencilEnable, 1);
    draw();
    state->use_pixel_shader(nullptr);
}
} // namespace xmn::zge
