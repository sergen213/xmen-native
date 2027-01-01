#include "zge/xbox_material.h"
#include "zge/device.h"
#include "zge/memory.h"
#include "zge/xbox_material_kinds.h"
#include "zge/textures.h"
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace piece = original::piece;
namespace {
enum PictureFlag : uint32_t { MirroredPicture = 0x400, FogPicture = 0x10000, StencilInUse = 0x40000 };
bool picture_is(PictureFlag f) { return ref<uint32_t>(original::kPictureFlags) & f; }
constexpr uint32_t kMirroredObject = 0x2000000;          // in ShaderKey::kind
constexpr float kByte = 0.00392156886f;
bool always_set() { return ref<uint8_t>(original::kAlwaysSet); }

// ---- states that nearly all kinds set ----
void set_colours(const Material* m) {
    ShaderState* const s = shader_state();
    if (!(m->shine > 0)) {
        s->set_diffuse(m->diffuse);
        device::set_state(device::SpecularEnable, 0);
    } else if (!(m->look & Material::HasNormals)) {
        s->set_shiny_diffuse(m->diffuse, m->shine);
        s->set_specular(m->specular, m->shine_power);
        device::set_state(device::SpecularEnable, 1);
    }
}
} // namespace
void set_depth(const Material* m) {
    const bool test = m->look & Material::TestDepth, write = m->look & Material::WriteDepth;
    device::set_state(device::ZFunction, test ? device::Less : device::Always);
    device::set_state(device::ZWrite, write && !(m->flags & Material::Adds));
    device::set_state(device::ZEnable, test || write);
}
namespace {
void set_fog(const Material* m) { device::set_state(device::FogEnable, picture_is(FogPicture) && m->look & Material::InFog); }
// How the material mixes with the picture. There is a factor for all pixels, too.
enum BlendOf : uint8_t { Mixes = 0, AddsPart = 1, BlendAdds = 2, BlendSubtracts = 3, MixesByFactor = 4 };
void set_blend_states(uint32_t operation, uint32_t source, uint32_t target) {
    device::set_state(device::BlendOperation, operation);
    device::set_state(device::SourceBlend, source);
    device::set_state(device::TargetBlend, target);
}
void set_blend_factor(uint32_t factor) {
    device::set_state(device::BlendFactor, factor);
    device::set_state(device::SourceBlend, device::Factor);
    device::set_state(device::TargetBlend, device::InverseFactor);
}
constexpr uint32_t kAdd = 1, kReverseSubtract = 3;       // D3DBLENDOP
void mix_by_factor(const Material* m) {
    if (m->alpha == 0xff) set_blend_states(kAdd, device::SourceAlpha, device::InverseSourceAlpha);
    else set_blend_factor(m->alpha * 0x01010101u);
}
void set_blend(const Material* m) {
    switch (m->flags & Material::Adds && !m->blend ? uint8_t(MixesByFactor) : m->blend) {
    case Mixes: set_blend_states(kAdd, device::SourceAlpha, device::InverseSourceAlpha); break;
    case AddsPart:
        device::set_state(device::BlendOperation, kAdd);
        set_blend_factor(0x70070707);
        break;
    case BlendAdds: set_blend_states(kAdd, device::SourceAlpha, device::One); break;
    case BlendSubtracts: set_blend_states(kReverseSubtract, device::SourceAlpha, device::One); break;
    case MixesByFactor: mix_by_factor(m); break;
    default: break;
    }
}
} // namespace
void set_alpha_test(const Material* m) {
    if (m->look & Material::Cutout) {
        device::set_state(device::AlphaTest, 1);
        device::set_state(device::AlphaFunction, device::Less);
        device::set_state(device::AlphaReference, 0x70);
        device::set_state(device::ZWrite, 1);
    } else {
        device::set_state(device::AlphaFunction, device::Greater);
        device::set_state(device::AlphaReference, 1);
    }
}
namespace {
void set_cull(const Material* m, uint32_t kind) {
    enum : uint32_t { None = 1, Clockwise = 2, CounterClockwise = 3 };
    uint32_t mode = None;
    if (!(m->flags & Material::BothSides)) {
        const bool mirrored = picture_is(MirroredPicture) || kind & kMirroredObject;
        switch (m->flags >> Material::CullShift & 3) {
        case 0: mode = mirrored ? CounterClockwise : Clockwise; break;
        case 2: mode = mirrored ? Clockwise : CounterClockwise; break;
        case 3: mode = mirrored ? CounterClockwise : Clockwise; break;
        default: break;
        }
    }
    device::set_state(device::CullMode, mode);
}
void allow_all_stencils() { if (!picture_is(StencilInUse)) device::set_state(device::StencilEnable, 0); }

// ---- textures ----
constexpr uint32_t kTextures = 4, kModulate = 4, kDisable = 1, kFromTexture = 2, kCurrent = 1, kClamp = 3;
enum class AlphaBy { Product, Texture };                 // of all layers: multiplied, or as the pixel shader leaves it
void combine(uint32_t n, AlphaBy alpha) {                // the layer and what the ones before gave; for the first one the colour of the vertex
    const uint32_t other = n ? kCurrent : 0;
    device::set_stage(n, device::ColourOperation, kModulate);
    device::set_stage(n, device::ColourArgument1, kFromTexture);
    device::set_stage(n, device::ColourArgument2, other);
    if (alpha == AlphaBy::Texture) { device::set_stage(n, device::AlphaOperation, kDisable); return; }
    device::set_stage(n, device::AlphaOperation, kModulate);
    device::set_stage(n, device::AlphaArgument1, kFromTexture);
    device::set_stage(n, device::AlphaArgument2, other);
}
void set_wrap(uint32_t n, uint32_t direction, int32_t wrap) {
    static constexpr uint32_t kAddress[] = {1, kClamp, 2}; // repeat, clamp, mirror
    if (uint32_t(wrap) < std::size(kAddress)) device::set_sampler(n, direction, kAddress[wrap]);
}
// Something that was drawn before, or 0.
addr target_of(const MaterialLayer& layer) {
    const int32_t source = layer.source();
    if (source >= MaterialLayer::Picture1 && source <= MaterialLayer::Picture3) {
        constexpr uint32_t kPictures = 0x6f8;            // of the scene
        return ref<addr>(ref<addr>(ref<addr>(original::kDrawnCamera) + kPictures + uint32_t(source - MaterialLayer::Picture1) * 4) + 0x18);
    }
    return source == MaterialLayer::AnyTarget ? ref<addr>(original::kTargets + layer.target() * 8) : 0;
}
void set_textures(const MaterialKind* k, AlphaBy alpha) {
    const Material* const m = k->material.get();
    if (k->pass == MaterialKind::OneTexture) {           // the last one counts, the shader reads no other
        for (uint32_t n = 0; n < 3; ++n) bind_texture(nullptr, n, m);
        bind_texture(m->layers[k->first].texture.get(), 3, m);
        combine(3, AlphaBy::Product);
        device::set_sampler(3, device::AddressU, kClamp);
        device::set_sampler(3, device::AddressV, kClamp);
        return;
    }
    if (!m->textures) {
        bind_texture(nullptr, 0, m);
        combine(0, alpha);
    } else for (uint32_t n = 0; n < k->layers; ++n) {
        const MaterialLayer& layer = m->layers[uint8_t(k->first + n)];
        const addr target = layer.source() >= MaterialLayer::FirstOther ? target_of(layer) : 0;
        if (target) bind_target(n, target);
        else bind_texture(layer.source() < MaterialLayer::FirstOther ? layer.texture.get() : layer.source() == MaterialLayer::Made ? texture_of_programs() : nullptr, n, m);
        combine(n, target ? AlphaBy::Texture : alpha);
        if (layer.texture && layer.texture->keeps_edges) {
            for (const uint32_t direction : {device::AddressU, device::AddressV, device::AddressW}) device::set_sampler(n, direction, kClamp);
        } else {
            set_wrap(n, device::AddressU, layer.wrap_u());
            set_wrap(n, device::AddressV, layer.wrap_v());
        }
    }
    for (uint32_t n = k->layers; n < kTextures; ++n) {
        bind_texture(nullptr, n, m);
        device::set_stage(n, device::ColourOperation, kDisable);
        device::set_stage(n, device::AlphaOperation, kDisable);
    }
}
void set_pixel_alpha(float alpha) {
    const Vector v{0, 0, 0, alpha};
    device::set_pixel_constants(1, &v, 1);
}
void use_pixels(addr piece) { shader_state()->use_pixel_shader(ptr<ShaderPiece>(ref<addr>(piece))); }
void use_pixels(int32_t mix, addr add, addr subtract, addr merge) {
    if (mix == MaterialLayer::Add) use_pixels(add);
    else if (mix == MaterialLayer::Subtract) use_pixels(subtract);
    else if (mix == MaterialLayer::Merge) use_pixels(merge);
}
void no_pixel_shader() {
    if (shader_state()->pixel_shader == ~0u) return;
    device::set_pixel_shader(0);
    shader_state()->pixel_shader = ~0u;
}
} // namespace

const WaveSettings* wave_settings(const Material* m) {
    const MaterialChange* const c = m->changes ? m->changes->items[4].get() : nullptr;
    return c && c->kind == MaterialChange::Waves ? reinterpret_cast<const WaveSettings*>(&c->pictures) : nullptr;
}

// ---- textures ------------------------------------------------------------------------------------------------------------
void bind_texture(Texture* t, uint32_t n, const Material* m) {
    const auto set = [n](addr picture) { return device::texture(n) == picture && !always_set() ? true : device::set_texture(n, picture); };
    if (t && t->wanted) ref<uint32_t>(original::kWantedTextures) |= t->wanted;
    set(t ? t->picture : 0);
    auto& bound = ref<Ptr<Texture>>(original::kBoundTextures + n * 4);
    if (bound.get() == t) return;
    bound = {guest::to_guest(t)};
    if (!t) {
        if (set(0)) shader_state()->use_texture_scale(uint8_t(n), 0);
        return;
    }
    shader_state()->use_texture_scale(uint8_t(n), t->scale_is_one);
    const bool sharp = m && !(m->flags & Material::SeeThrough) && !(m->look & Material::SoftEdges);
    const uint32_t filter = ref<uint32_t>(original::kStandardFilter);
    device::set_sampler(n, device::MinifyFilter, filter);
    device::set_sampler(n, device::MagnifyFilter, filter);
    device::set_sampler(n, device::MipFilter, ref<uint32_t>(original::kStandardMipFilter));
    device::set_sampler(n, device::MipBias, std::bit_cast<uint32_t>(sharp ? -0.75f : -2.0f));
}
void bind_target(uint32_t n, addr picture) {
    auto& bound = ref<addr>(original::kBoundTextures + n * 4);
    if (bound == picture) return;
    bound = picture;
    shader_state()->use_texture_scale(uint8_t(n), 0);
    if ((device::texture(n) != picture || always_set()) && !device::set_texture(n, picture)) return;
    if (!picture) return;
    const uint32_t filter = ref<uint32_t>(original::kStandardFilter);
    device::set_sampler(n, device::MinifyFilter, filter);
    device::set_sampler(n, device::MagnifyFilter, filter);
}

// ---- drawing with a material ------------------------------------------------------------------------------------------------
int set_up(MaterialKinds* kinds, uint32_t part, Material* m, uint32_t kind, uint32_t vertices) {
    MaterialKind* const k = kinds->parts[part].get();
    if (!k) return 0;
    const uint8_t first = kinds->first[part];
    k->layers = k->layer_count();
    k->pass = (vertices & ShaderKey::Pass) >> 15;
    k->material = {guest::to_guest(m)};
    k->first = first;
    k->set(m, kind, vertices, first);
    k->material = {};
    k->pass = 1;
    return 1;
}
int use_material(uint32_t part, Material* m, uint32_t kind, uint32_t vertices, uint32_t alpha) {
    ShaderState* const s = shader_state();
    s->set_ambient(nullptr, nullptr, float(uint8_t(alpha)) * kByte);
    if (m->look & Material::ChooseKind) choose_kind(m);
    MaterialKinds* const kinds = m->kinds.get();
    MaterialKind* const k = kinds->parts[part].get();
    if (k->type() == kind::Distorts) ref<uint8_t>(original::kDistorts) = 1;
    auto& last = ref<Ptr<MaterialKind>>(original::kLastKind);
    auto& last_material = ref<addr>(original::kLastMaterial);
    auto& last_mirrored = ref<uint32_t>(original::kLastMirrored);
    const uint32_t mirrored = kind >> 25 & 1;
    if (last.get() != k) {
        if (last.value != ~0u && last) last->end();
        k->begin();
        set_up(kinds, part, m, kind, vertices);
    } else if (always_set() || last_material != guest::to_guest(m)) {
        set_up(kinds, part, m, kind, vertices);
    } else if (last_mirrored != mirrored) {
        k->material = {guest::to_guest(m)};
        set_cull(m, kind);
    }
    const uint32_t blends = ref<uint32_t>(original::kBlendForced) ? ref<uint32_t>(original::kForcedBlend) : m->flags & 8 || uint8_t(alpha) != 0xff;
    device::set_state(device::AlphaBlend, blends);
    device::set_state(device::AlphaTest, blends);
    last = {guest::to_guest(k)};
    last_material = guest::to_guest(m);
    ref<uint32_t>(original::kLastOrder) = m->order >> 12 & 0xfff;
    last_mirrored = mirrored;
    if (m->matrices[0]) s->set_matrix(m->matrices[0].get(), ShaderState::Texture0);
    if (m->matrices[1]) s->set_matrix(m->matrices[1].get(), ShaderState::Texture1);
    return 1;
}
void draw_with(const Material* m, uint32_t part, uint32_t kind, uint32_t vertices, uint32_t plain) {
    constexpr uint32_t kMovesFirst = 1u << 26, kMovesSecond = 1u << 30, kShines = 1u << 31, kType = 0x1ff;
    if (!m || !m->kinds || plain) {
        ref<Ptr<MaterialKinds>>(original::kStandardKinds)->parts[0]->draw(m, kind, vertices & ~kType);
        return;
    }
    MaterialKind* const k = m->kinds->parts[part].get();
    if (!k) return;
    kind = (kind & ~kMovesFirst) | (m->matrices[0] ? kMovesFirst : 0);
    vertices = (vertices & ~(kMovesSecond | kShines | kType)) | (m->matrices[1] ? kMovesSecond : 0) | (m->shine > 0 ? kShines : 0);
    k->draw(m, kind, vertices | (k->type() & kType));
}
int use_and_draw(Material* m, uint32_t part, uint32_t kind, uint32_t vertices, uint8_t a, uint8_t b, uint8_t c, uint8_t d, uint32_t plain) {
    static const float kPart = 2.36504427e-10f, kWhole = 255;       // nearly 1 / 255^4
    if (!m) return 1;                                               // nothing to draw with: the original reads through address 0
    float alpha = float(unsigned_number(uint32_t(a * b) * uint32_t(c) * d) * kPart);
    alpha *= float(m->alpha) * kByte;
    use_material(part, m, kind, vertices, uint32_t(int32_t(float(x87(alpha) * kWhole))));
    draw_with(m, part, kind, vertices, plain);
    return 1;
}
void forget_material() {
    auto& last = ref<Ptr<MaterialKind>>(original::kLastKind);
    if (last.value != ~0u && last) last->end();
    last = {~0u};
    ref<uint32_t>(original::kLastMirrored) = ~0u;
    for (uint32_t n = 0; n < kTextures; ++n) ref<uint32_t>(original::kBoundTextures + n * 4) = ~0u;
    ref<uint32_t>(original::kLastOrder) = 0;
    ref<addr>(original::kLastMaterial) = 0;
    ref<uint32_t>(original::kBlendForced) = 0;
    shader_state()->use_texture_scale(0xff, 0);
}
uint32_t parts_of(const Material* m) { return m && m->kinds ? m->kinds->count : 1; }
uint32_t type_of(const Material* m) { return m->kinds && m->kinds->parts[0] ? m->kinds->parts[0]->type() : 0; }

int copy_matrices(const Material* from, Material* to) {
    for (uint32_t i = 0; i < 2; ++i) {
        if (!from->matrices[i]) continue;
        auto* const m = static_cast<Matrix*>(engine_heap().allocate(16, sizeof(Matrix)));
        *m = *from->matrices[i];
        to->matrices[i] = {guest::to_guest(m)};
    }
    to->look |= Material::ChooseKind;
    auto& next = ref<uint32_t>(original::kNextOrder);
    if (next > 0xffe) next = 0;
    to->order = (to->order & 0xff000000) | (next & 0xfff);
    ++next;
    return 1;
}
void reset(Material* m) {
    constexpr uint32_t kKeptLayerBits = 0xfe000000;
    m->flags &= uint16_t(~0x18);
    m->scale_u[0] = m->scale_u[1] = m->scale_v[0] = m->scale_v[1] = 1;
    m->glow = m->blend = 0;
    m->matrices[0] = m->matrices[1] = {};
    m->alpha = 0xff;
    m->shine = 0;
    m->look = (m->look & 0xffff18ff) | 0x77;
    for (MaterialLayer& layer : m->layers) {
        layer.texture = {};
        layer.flags = (layer.flags & kKeptLayerBits) | 0xff;
    }
}
void set_texture_use(Material* m, const TextureUse* use) {
    enum : uint8_t { SideOfPicture = 0, OtherSide = 1, BothSides = 2 };
    m->look |= Material::ChooseKind | Material::TestDepth | Material::WriteDepth | Material::InFog;
    m->flags &= uint16_t(~0x18);
    if (use->blend == SideOfPicture) m->flags &= 0xff9f;
    else if (use->blend == OtherSide) m->flags |= 0x60;
    else if (use->blend == BothSides) m->flags = uint16_t((m->flags & 0xffbf) | 0x30);
    const uint32_t u = use->wrap & 7, v = use->wrap >> 4 & 7;
    m->layers[0].texture = use->texture;
    m->layers[0].flags = (m->layers[0].flags & 0xfe07ffff) | u << MaterialLayer::WrapU | v << MaterialLayer::WrapV;
    m->order &= 0xffffff;
}

void choose_kind(Material* m) {
    namespace of = original::kinds;
    const bool bright = m->flags & Material::Bright, normals = m->look & Material::HasNormals;
    const auto choose = [m](addr kinds) { m->kinds = {ref<addr>(kinds)}; };
    const auto see_through = [&] { choose(m->flags & 8 ? of::Alpha : of::Standard); };
    switch (m->order >> 24) {                            // as the file says
    case 0: see_through(); break;
    case 1: case 35: choose(bright ? of::AlphaBright : normals ? of::NormalMap : of::Alpha); break;
    case 3: case 4: bright ? choose(of::AlphaBright) : see_through(); break;
    case 5: choose(of::Grass); break;
    case 10: choose(of::StencilMask); break;
    case 11: choose(m->look & Material::IsParticle ? of::Particle : of::Alpha); break;
    case 12: case 21: choose(normals ? of::NormalMapChrome : bright ? of::ChromeBright : m->layers[1].texture ? of::Chrome : of::Alpha); break;
    case 13: choose(of::IceMan); break;
    case 15: choose(of::Chrome2); break;
    case 16: case 18: case 28: choose(bright ? of::DecalBright : of::Decal); break;
    case 17: choose(of::Mirror); break;
    case 19: choose(of::MeshDistortion); break;
    case 20: choose(of::RippleMeshDistortion); break;
    case 22: choose(of::AlphaAtten); break;
    case 23: choose(of::ParticleMeshDistortion); break;
    case 24: choose(of::MaterialAlpha); break;
    case 25: choose(normals ? of::NormalMapIced : of::Iced); break;
    case 26: case 27: choose(of::Wave); break;
    case 30: case 34: choose(of::AlphaCull); break;
    case 32: choose(of::Water); break;
    case 33: choose(of::Overlay); break;
    default: break;
    }
    m->look &= ~uint32_t(Material::ChooseKind);
}

// ==== the kinds ================================================================================================================
namespace kind {
// ---- before the first material of this kind ----
void begin(MaterialKind*) {
    device::set_state(device::ColourWrite, 15);
    device::set_state(device::AlphaFunction, device::Greater);
    device::set_state(device::AlphaReference, 8);
    device::set_state(device::SourceBlend, device::SourceAlpha);
    device::set_state(device::TargetBlend, device::InverseSourceAlpha);
    device::set_state(device::BlendOperation, kAdd);
    device::set_state(device::BlendFactor, 0);
}
void begin_two_layers(MaterialKind* k) {
    begin(k);
    device::set_state(device::ColourWrite, 15);
    for (uint32_t n = 0; n < 2; ++n) {
        device::set_sampler(n, device::MinifyFilter, 2);
        device::set_sampler(n, device::MagnifyFilter, 2);
        device::set_sampler(n, device::MipFilter, 1);
    }
    allow_all_stencils();
}
namespace {
void begin_cut_out(uint32_t function) {
    device::set_state(device::ColourWrite, 15);
    device::set_state(device::AlphaTest, 1);
    device::set_state(device::AlphaReference, 8);
    device::set_state(device::AlphaFunction, function);
}
} // namespace
void begin_particles(MaterialKind*) {
    begin_cut_out(device::GreaterOrEqual);
    if (picture_is(FogPicture)) device::set_state(device::FogEnable, 0);
}
void begin_distortion(MaterialKind*) { begin_cut_out(device::Greater); }

// ---- behind the last one ----
void end(MaterialKind*) { device::set_state(device::AlphaTest, 0); }
void end_particles(MaterialKind*) {
    device::set_state(device::AlphaTest, 0);
    bind_texture(nullptr, 0, nullptr);
    if (picture_is(FogPicture)) device::set_state(device::FogEnable, 1);
}
void end_two_layers(MaterialKind*) {
    bind_texture(nullptr, 1, nullptr);
    device::set_state(device::ZEnable, 1);
    device::set_state(device::ZWrite, 1);
    no_pixel_shader();
}
void end_distortion(MaterialKind*) {
    device::set_state(device::AlphaTest, 0);
    if (device::texture(0) || always_set()) device::set_texture(0, 0);
}

// ---- states and textures of one material ----
void set_alpha(MaterialKind* k, Material*, uint32_t kind, uint32_t, uint32_t) {
    const Material* const m = k->material.get();
    set_colours(m);
    set_depth(m);
    set_fog(m);
    device::set_state(device::BlendFactor, 0);
    set_blend(m);
    set_alpha_test(m);
    set_cull(m, kind);
    allow_all_stencils();
    set_textures(k, AlphaBy::Product);
}
void set_alpha_cull(MaterialKind* k, Material* m, uint32_t kind, uint32_t vertices, uint32_t first) { set_alpha(k, m, kind, vertices, first); }
void set_alpha_atten(MaterialKind* k, Material* m, uint32_t kind, uint32_t vertices, uint32_t first) {
    set_alpha(k, m, kind, vertices, first);
    shader_state()->set_soft_range(m->near, m->far);
}
void set_material_alpha(MaterialKind* k, Material* m, uint32_t kind, uint32_t vertices, uint32_t first) {
    set_alpha(k, m, kind, vertices, first);
    shader_state()->set_constant(0, {1, 1, 0, 1});
}
void set_iced(MaterialKind* k, Material* m, uint32_t kind, uint32_t vertices, uint32_t first) { set_material_alpha(k, m, kind, vertices, first); }
void set_standard(MaterialKind* k, Material*, uint32_t kind, uint32_t, uint32_t) {
    const Material* const m = k->material.get();
    set_colours(m);
    set_depth(m);
    device::set_state(device::DepthBias, 0);
    set_fog(m);
    mix_by_factor(m);
    set_alpha_test(m);
    set_cull(m, kind);
    allow_all_stencils();
    set_textures(k, AlphaBy::Texture);
}
void set_particle(MaterialKind* k, Material* given, uint32_t kind, uint32_t, uint32_t) {
    device::set_state(device::ZFunction, device::Less);
    device::set_state(device::ZWrite, 0);
    device::set_state(device::ZEnable, bool(given->look & Material::TestDepth));
    const Material* const m = k->material.get();
    set_colours(m);
    set_fog(m);
    device::set_state(device::BlendFactor, 0);
    set_blend(m);
    set_alpha_test(m);
    set_cull(m, kind);
    allow_all_stencils();
    bind_texture(m->layers[k->first].texture.get(), 0, m);
    for (uint32_t n = 1; n < kTextures; ++n) bind_texture(nullptr, n, m);
    combine(0, AlphaBy::Product);
    for (const uint32_t direction : {device::AddressU, device::AddressV, device::AddressW}) device::set_sampler(0, direction, kClamp);
    for (uint32_t n = 1; n < kTextures; ++n) {
        device::set_stage(n, device::ColourOperation, kDisable);
        device::set_stage(n, device::AlphaOperation, kDisable);
    }
}
void set_wave(MaterialKind* k, Material* m, uint32_t kind, uint32_t vertices, uint32_t first) {
    set_material_alpha(k, m, kind, vertices, first);
    ShaderState* const s = shader_state();
    const WaveSettings& w = *wave_settings(m);
    static const float kFullTurn = 6.28318548f, kMillisecond = 0.001f;
    for (uint32_t i = 0; i < w.count; ++i) {
        const float phase = float(x87(w.speed[i]) / w.length[i] * kFullTurn * (unsigned_number(ref<uint32_t>(original::kTime)) * kMillisecond));
        s->set_wave_of(i, phase, w.length[i], w.height[i], w.steepness / float(w.count), w.x[i], w.y[i]);
    }
    s->set_constant(48, {0, 0, 1.0f / m->far, m->far});
}
void set_ripple(MaterialKind* k, Material*, uint32_t kind, uint32_t, uint32_t) {
    const Material* const m = k->material.get();
    ref<uint8_t>(original::kDistorts) = 1;
    set_colours(m);
    set_depth(m);
    set_fog(m);
    set_cull(m, kind);
    allow_all_stencils();
    set_textures(k, AlphaBy::Product);

    ShaderState* const s = shader_state();
    s->set_diffuse(m->second_colour);
    s->set_screen_size(0.1f, 0.1f);
    const WaveSettings& w = *wave_settings(m);
    const float strength = w.time == 0 ? 0.8f : w.part, missing = 1.0f - strength;
    const float height = missing < 0.2f ? 1.0f - (0.2f - missing) * 5.0f : 1.0f;
    s->set_wave(height * strength, 3.14159274f / w.length[0], w.height[0], w.at * 6.28318548f, w.steepness == 0 ? 0.0f : 1.0f / w.steepness, 0, 1);
    device::set_state(device::AlphaReference, m->flags & 4 || m->look & Material::SoftEdges ? 0xf0 : 0x70);
    set_blend_states(kAdd, device::SourceAlpha, device::InverseSourceAlpha);
    for (const uint32_t direction : {device::AddressU, device::AddressV, device::AddressW}) device::set_sampler(0, direction, 2);
}

// ---- HDR: what shines, drawn over what is there ----
void begin_high_range(MaterialKind*) {
    device::set_state(device::ColourWrite, 0xf);
    device::set_state(device::AlphaTest, 1);
    device::set_state(device::ZEnable, 1);
    device::set_state(device::ZFunction, device::LessOrEqual);
    device::set_state(device::DepthBias, 8);             // the bits of a float, hardly anything
    device::set_state(device::ZWrite, 0);
}
void set_high_range(MaterialKind* k, Material* m, uint32_t kind, uint32_t vertices, uint32_t first) {
    shader_state()->set_ambient(nullptr, nullptr, float(m->glow));
    set_alpha(k, m, kind, vertices, first);
}
void end_high_range(MaterialKind*) { device::set_state(device::DepthBias, 0); }

// ---- IceMan ----
namespace {
enum : uint32_t { kPointFilter = 1, kLinearFilter = 2 }; // D3DTEXTUREFILTERTYPE
}
void begin_ice_man(MaterialKind*) {
    device::set_state(device::ColourWrite, 0xf);
    for (const uint32_t n : {0u, 1u}) {
        device::set_sampler(n, device::MinifyFilter, kLinearFilter);
        device::set_sampler(n, device::MagnifyFilter, kLinearFilter);
        device::set_sampler(n, device::MipFilter, kPointFilter);
    }
    device::set_sampler(1, device::AddressU, kClamp);
    device::set_sampler(1, device::AddressV, kClamp);
    use_pixels(piece::IceManPixels);
    allow_all_stencils();
}
void set_ice_man(MaterialKind*, Material* m, uint32_t kind, uint32_t vertices, uint32_t) {
    // For the vertex shader: alpha is (cosine to the eye - edge) * the fourth number, at least the second and at most 1.
    const float edge = m->edge_cosine * 0.0111111114f;   // the file's number was divided by 90 when it was read, and is so again
    shader_state()->set_constant(0, {m->unknown_7c & 1 ? 1.0f : 0.0f, m->edge_alpha, edge, 1.0f / (1.0f - edge)});
    const bool test = m->look & Material::TestDepth;
    device::set_state(device::ZEnable, test);
    if (test) device::set_state(device::ZFunction, device::LessOrEqual);
    device::set_state(device::ZWrite, m->look & Material::WriteDepth && !(m->flags & Material::Adds));
    set_fog(m);
    constexpr uint16_t kPartlySeeThrough = 8;            // of SeeThrough
    if (m->blend == Mixes) {
        m->flags &= uint16_t(~kPartlySeeThrough);
        set_blend_states(kAdd, device::SourceAlpha, device::InverseSourceAlpha);
    } else {
        m->flags |= kPartlySeeThrough;
        switch (m->blend) {
        case AddsPart:
            device::set_state(device::BlendOperation, kAdd);
            set_blend_factor(0x70707070);
            break;
        case BlendAdds: set_blend_states(kAdd, device::SourceAlpha, device::One); break;
        case BlendSubtracts: set_blend_states(kReverseSubtract, device::One, device::One); break;
        default: mix_by_factor(m); break;
        }
    }
    set_cull(m, kind);
    if ((vertices & ShaderKey::Pass) >> 15 == MaterialKind::OneTexture) return;
    const MaterialLayer& layer = m->layers[0];
    bind_texture(layer.texture.get(), 0, m);
    combine(0, AlphaBy::Product);
    if (layer.texture) {
        if (layer.texture->keeps_edges) {
            for (const uint32_t direction : {device::AddressU, device::AddressV, device::AddressW}) device::set_sampler(0, direction, kClamp);
        } else {
            set_wrap(0, device::AddressU, layer.wrap_u());
            set_wrap(0, device::AddressV, layer.wrap_v());
        }
    }
    bind_texture(m->layers[1].texture.get(), 1, m);
}

// ---- which vertex shader ----
uint32_t type_10(MaterialKind*) { return 10; }
uint8_t two_layers(MaterialKind*) { return 2; }
uint8_t three_layers(MaterialKind*) { return 3; }
uint32_t wave_features(MaterialKind* k, const Material* m) {
    uint32_t features = 0;
    if (m) {
        const WaveSettings& w = *wave_settings(m);
        features = uint32_t(m->shine > 0) | (uint32_t(w.round == 1) | (w.count & 3u) << 1) << 1;
    }
    return features << 16 | uint16_t(k->type());
}
void draw(MaterialKind* k, const Material* m, uint32_t kind, uint32_t vertices) {
    ShaderState* const s = shader_state();
    kind = (kind & 0xff000000) | (k->features(m) & 0xffffff);
    if (!s->use_shader(kind, vertices, 1)) {
        uint32_t writer = MaterialKind::WriteShader;
        switch ((vertices & ShaderKey::Pass) >> 15) {
        case 0: writer = MaterialKind::WriteDepthShader; break;
        case 4: writer = MaterialKind::WriteUnknownShader; break;
        case 5: writer = MaterialKind::WriteScreenShader; break;
        default: break;
        }
        port::virtual_call<int>(k, writer, m, kind, vertices);
        s->use_shader(kind, vertices, 1);
    }
    k->choose_pixels(m, kind, vertices);
}
void draw_material_alpha(MaterialKind* k, const Material* m, uint32_t kind, uint32_t vertices) {
    draw(k, m, kind, vertices);
    k->choose_pixels(m, kind, vertices);
}
void draw_ice_man(MaterialKind* k, const Material* m, uint32_t kind, uint32_t vertices) {
    ShaderState* const s = shader_state();
    kind = (kind & 0xff000000) | (k->features(m) & 0xffffff);
    if (!s->use_shader(kind, vertices, 1)) {
        const uint32_t pass = (vertices & ShaderKey::Pass) >> 15;
        if (pass != MaterialKind::DepthPass && pass != MaterialKind::OneTexture) port::virtual_call<int>(k, MaterialKind::WriteShader, m, kind, vertices);
        s->use_shader(kind, vertices, 1);
    }
    use_pixels(piece::IceManPixels);
}
namespace {
struct Text : ShaderWriter {
    port::Temporary<ShaderKey> of;
    Text(const Material* m, ShaderKey k) {
        *of = k;
        start(m, &*of);
    }
};
} // namespace
void draw_particle(MaterialKind* k, const Material* m, uint32_t kind, uint32_t vertices) {
    ShaderState* const s = shader_state();
    const uint32_t format = (vertices & ShaderKey::Format) >> 9;
    uint32_t features = 0x17, traits = 8, matrices = 1u << ShaderState::WorldToScreen;
    addr place = piece::vertex_0, last = piece::mtl_3DTxrIndirect;
    constexpr uint32_t kBillboard = 1u << ShaderState::Projection | 1u << ShaderState::WorldToScreen | 1u << ShaderState::WorldView;
    const auto with = [&](uint32_t f) { return (kind & 0xff000000) | f; };
    if (format >= 12 && format <= 15) {                  // the graphics card turns the particles to the camera
        kind = with(12);
        if (!s->use_shader(kind, vertices, 1)) {
            Text w(m, {kind, vertices});
            w.matrices = kBillboard;
            w.add(piece::pre_0);
            w.add(piece::Particle);
            w.add(format == 12 ? piece::Particle_Billboard : piece::Particle_Billboard_Rot_Main);
            if (format == 13) w.add(piece::Particle_Billboard_Rot_X);
            if (format == 14) w.add(piece::Particle_Billboard_Rot_Y);
            if (format == 15) w.add(piece::Particle_Billboard_Rot_Z);
            for (const addr p : {piece::Particle_Proj, piece::postlight_particle, piece::mtl_3DTxr, piece::post_0}) w.add(p);
            w.store();
            s->use_shader(kind, vertices, 1);
        }
        choose_no_pixels(k, m, kind, vertices);
        return;
    }
    if (format == 5 || format == 7) {
        features = format == 5 ? 11 : 12;
        traits = 0;
        last = piece::mtl_3DTxr;
        if (format == 7) {
            place = piece::vertex_billboard;
            matrices = kBillboard;
        }
    }
    kind = with(features);
    if (!s->use_shader(kind, vertices, 1)) {
        Text w(m, {kind, vertices});
        w.matrices = matrices;
        w.traits = traits;
        w.add(piece::pre_0);
        w.add(place);
        const auto& tables = ref<original::PieceTables>(original::kPieceTables);
        append(ptr<ShaderPiece>(tables.light1[vertices >> 22 & 3]));
        append(ptr<ShaderPiece>(tables.prelight[0]));
        w.add(last);
        w.add(piece::post_0);
        w.store();
        s->use_shader(kind, vertices, 1);
    }
    no_pixel_shader();
}

// ---- the text of the vertex shader ----
namespace {
// What all of them begin with.
void begin_text(ShaderWriter& w) {
    w.add(piece::pre_0);
    w.add_place();
    w.add_normal();
    w.add_lights(4, 0xff);
    w.add_colour();
}
} // namespace
int write_shader(MaterialKind*, const Material* m, ShaderKey key) {
    Text w(m, key);
    w.need_place();
    begin_text(w);
    w.add_texture();
    w.add(piece::post_0);
    return w.store();
}
int write_alpha_atten(MaterialKind*, const Material* m, ShaderKey key) {
    Text w(m, key);
    w.need_place();
    begin_text(w);
    w.add_texture();
    w.end_with_distance();
    return w.store();
}
int write_material_alpha(MaterialKind*, const Material* m, ShaderKey key) {
    Text w(m, key);
    w.need_place();
    begin_text(w);
    w.add_two_textures();
    w.add(piece::post_0);
    return w.store();
}
int write_chrome(MaterialKind*, const Material* m, ShaderKey key) {
    Text w(m, key);
    w.lit = true;                                        // the reflection needs the normal
    w.need_place();
    begin_text(w);
    w.add_reflection();
    w.add(piece::post_0);
    return w.store();
}
int write_wave(MaterialKind*, const Material* m, ShaderKey key) {
    Text w(m, key);
    w.lit = true;
    w.need_place();
    w.matrices |= 1u << ShaderState::ViewToScreen;
    w.add(piece::pre_0);
    w.add_waves();
    w.add_lights(3, 0xf7);
    w.add_colour();
    w.add_two_textures();
    w.add(piece::post_0);
    return w.store();
}
int write_ripple(MaterialKind*, const Material* m, ShaderKey key) {
    Text w(m, key);
    w.need_place();
    w.matrices |= 1u << ShaderState::Projection | 1u << ShaderState::WorldView;
    w.add(piece::pre_0);
    w.add_ripple_place();
    w.add_ripple_normal();
    w.add(piece::color_modulateMatColor);
    w.add(piece::post_rippleMeshD);
    return w.store();
}
int write_depth_shader(MaterialKind*, const Material* m, ShaderKey key) {
    Text w(m, key);
    w.matrices = 1u << ShaderState::WorldToScreen;
    for (const addr p : {piece::pre_0, piece::pre_1, piece::vertex_3}) w.add(p);
    if (w.has_texture()) w.add(piece::mtl_0);
    return w.store();
}
int write_screen_shader(MaterialKind*, const Material* m, ShaderKey key) {
    Text w(m, key);
    w.matrices = 1u << ShaderState::World | 1u << ShaderState::Projection;
    for (const addr p : {piece::pre_0, piece::pre_1_globalAlpha, piece::Vertex_ScreenSpace_XF}) w.add(p);
    if (w.has_texture()) w.add(piece::mtl_0);
    return w.store();
}

int write_ice_man(MaterialKind*, const Material* m, ShaderKey key) {
    enum : uint32_t { StiffPass = 2, SkinnedPass = 3 };
    Text w(m, key);
    const uint32_t pass = w.pass();
    w.add(piece::pre_0);
    w.add(pass == StiffPass ? piece::vertex_1 : pass == SkinnedPass ? piece::vertex_2 : piece::vertex_0);
    if (pass == StiffPass) w.traits |= 2;
    w.add(pass == StiffPass ? piece::normal_1 : piece::normal_0);
    if (key.kind & kMirroredObject) w.add(piece::normalflip);
    w.add(piece::Iceman_prelight);
    // Unlike add_lights(), a light without a type still gets its piece when the one before has a type.
    const auto& tables = ref<original::PieceTables>(original::kPieceTables);
    const auto light = [&](uint32_t n) { return key.vertices >> (22 + n * 2) & 3; };
    append(ptr<ShaderPiece>(tables.light1[light(0)]));
    if (light(0)) {
        w.traits |= 4;
        append(ptr<ShaderPiece>(tables.light2[light(1)]));
        if (light(1)) {
            append(ptr<ShaderPiece>(tables.light3[light(2)]));
            if (light(2)) append(ptr<ShaderPiece>(tables.light4[light(3)]));
        }
    }
    constexpr uint32_t kSecondPrelight = 0x1000000;      // in ShaderKey::kind
    if (key.kind & kSecondPrelight) w.traits |= 4;
    append(ptr<ShaderPiece>(tables.prelight[key.kind & kSecondPrelight ? 1 : 0]));
    for (const addr p : {piece::mtl_0, piece::mtl_ReflectVector, piece::mtl_ReflectVector_SphereT1, piece::post_0}) w.add(p);
    w.matrices = 1u << ShaderState::World | 1u << ShaderState::Camera | 1u << ShaderState::WorldToScreen;
    w.traits |= 0x18;
    w.store();
    return 0;
}

// ---- the pixel shader ----
void choose_no_pixels(MaterialKind*, const Material*, uint32_t, uint32_t) { no_pixel_shader(); }
void choose_alpha_cull(MaterialKind*, const Material* m, uint32_t, uint32_t) {
    use_pixels(piece::AlphaCull);
    set_pixel_alpha(float(m->layers[0].alpha()) * kByte);
}
void choose_decal(MaterialKind*, const Material* m, uint32_t, uint32_t) {
    const MaterialLayer& second = m->layers[1];
    if (!second.texture) { use_pixels(piece::DecalSingleLayer); return; }
    if (m->look & Material::PlainChrome) use_pixels(second.mix(), piece::ChromeAdd, piece::ChromeSub, piece::Chrome);
    else use_pixels(second.mix(), piece::DecalAdd, piece::DecalSub, piece::DecalMerge);
    set_pixel_alpha(float(second.alpha()) * kByte);
}
void choose_iced(MaterialKind*, const Material* m, uint32_t, uint32_t) {
    const MaterialLayer& second = m->layers[1];
    use_pixels(second.mix(), piece::ChromeAddWithRefl, piece::ChromeSubWithRefl, piece::ChromeWithRefl);
    set_pixel_alpha(float(second.alpha()) * kByte);
}
void choose_chrome(MaterialKind* k, const Material* m, uint32_t kind, uint32_t vertices) {
    if (!(m->look & Material::PlainChrome)) { choose_iced(k, m, kind, vertices); return; }
    use_pixels(m->layers[1].mix(), m->look & Material::InvertedChrome ? piece::ChromeAddInv : piece::ChromeAdd, piece::ChromeSub, piece::Chrome);
    set_pixel_alpha(float(uint8_t(int32_t(ref<float>(original::kFullAlpha) * 255.0f))) * kByte);
}
} // namespace kind
} // namespace xmn::zge
