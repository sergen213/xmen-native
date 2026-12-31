// Materials as the file describes them: a type, then a record whose first part is the same for nearly all types.
#include "zge/material_file.h"
#include "zge/level_grid.h"
#include "zge/math.h"
#include "zge/xbox_material.h"
#include <cstring>

namespace xmn::zge {
using guest::ref;
namespace {
int32_t mix_of(uint8_t in_file) { return in_file == 2 ? MaterialLayer::Subtract : in_file == 3 ? MaterialLayer::Merge : MaterialLayer::Add; }
void set_blend(Material* m, uint8_t in_file) {
    if (in_file > 3) return;
    m->blend = uint8_t(in_file + 1);
    m->flags |= 8;
}
template <class T> void set_bits(T& to, uint32_t bits, bool on) { to = T(on ? to | bits : to & ~bits); }
void set_source(MaterialLayer& l, uint32_t source) { l.flags = (l.flags & ~(0x3fu << MaterialLayer::Source)) | source << MaterialLayer::Source; }
void set_mix(MaterialLayer& l, int32_t mix) { l.flags = (l.flags & ~(0x1fu << MaterialLayer::Mix)) | uint32_t(mix) << MaterialLayer::Mix; }
void set_alpha(MaterialLayer& l, uint8_t alpha) { l.flags = (l.flags & ~0xffu) | alpha; }
MaterialLayer& add_layer(Material* m, Texture* t, uint32_t source) {
    MaterialLayer& l = m->layers[m->textures++];
    set_source(l, source);
    l.texture = {guest::to_guest(t)};
    if (t) ++t->users;
    return l;
}
Texture* named(uint32_t name) { return name ? texture_of_level(name) : nullptr; }
// A material that is not solid counts for its own layer, too.
void add_first_layer(Material* m, uint32_t texture, uint8_t mix, uint8_t alpha) {
    MaterialLayer& l = add_layer(m, named(texture), 1);
    set_mix(l, mix_of(mix));
    if (alpha != 0xff && mix_of(mix) != MaterialLayer::Merge) alpha = uint8_t(int32_t(float(x87(alpha) * ref<float>(original::kFullAlpha))));
    set_alpha(l, alpha);
}
void add_moving(Material* m, uint32_t place, uint8_t mode, const MovingRecord& r) {
    const port::Temporary<MovingSettings> s;
    *s = {mode, r.end, r.axis_u, r.axis_v, r.speed_u, r.speed_v, r.pause, r.most_u, r.most_v, r.tree_name, r.object_name, port::undefined_number()};
    add_moving(m, place, &*s);
}
} // namespace

Texture* texture_of_level(uint32_t name) {
    PointerArray* const all = level_grid()->textures.get();
    for (uint32_t i = 0; i < all->count; ++i) {
        auto* const t = static_cast<Texture*>(all->items.get()[i].get());
        if (!t || t->name == name) return t;
    }
    return nullptr;
}

int read_common(const MaterialRecord* r, Material* m) {
    enum : uint8_t { OtherBit0 = 1, NotInMask = 2, Bright = 8, PlainChrome = 0x10, OtherBit5 = 0x20 };
    set_blend(m, r->blend);
    set_bits(m->look, Material::TestDepth, r->test_depth);
    set_bits(m->look, Material::WriteDepth, r->write_depth);
    m->alpha = r->alpha;
    set_bits(m->look, Material::InFog, r->in_fog & 1);
    set_bits(m->flags, Material::Bright, r->flags & Bright);
    m->glow = r->glow;
    set_bits(m->look, Material::PlainChrome, r->flags & PlainChrome);
    set_bits(m->look, 0x8000, r->flags & OtherBit5);
    if (m->flags & Material::Bright && !m->glow) m->glow = 0x40;
    set_bits(m->look, 0x20, r->flags & OtherBit0);
    set_bits(m->look, Material::InMask, !(r->flags & NotInMask));
    m->far = r->far;
    if (r->shines == 1 || r->shines == 2) {
        m->shine = r->shine;
        m->shine_power = r->shine_power;
    } else m->shine = 0;
    if (Texture* const normals = named(r->normals)) {
        add_layer(m, normals, 3);
        m->look |= Material::HasNormals;
        if (m->shine != 0) {                             // a picture made for this power
            constexpr uint32_t kKept = 0x7c0ff;
            MaterialLayer& l = m->layers[3];
            l.flags = (l.flags & kKept) | original::picture_of_power(m->shine_power) << MaterialLayer::Target | 1 << MaterialLayer::WrapV | 1 << MaterialLayer::WrapU | MaterialLayer::AnyTarget << MaterialLayer::Source;
        }
    }
    return 1;
}
int read_moving(const MaterialRecord* r, uint8_t type, Material* m) {
    constexpr uint8_t kMirror = 16;
    const auto& p = r->rest<MovingPart>();
    if (p.mode != MovingRecord::None && type != kMirror) add_moving(m, 0, p.mode, p.moving);
    return 1;
}
int read_second_layer(const MaterialRecord* r, Material* m) {
    const auto& p = r->rest<SecondLayerPart>();
    set_mix(add_layer(m, named(p.texture), 0), mix_of(p.mix));
    m->scale_u[0] = p.first.scale_u;
    m->scale_v[0] = p.first.scale_v;
    if (p.mode == MovingRecord::None) return 1;
    m->scale_u[1] = p.scale_u;
    m->scale_v[1] = p.scale_v;
    add_moving(m, 1, p.mode, p.moving);
    return 1;
}
int read_pictures(const MaterialRecord* r, Material* m) {
    const auto& p = r->rest<PicturePart>();
    const port::Temporary<PictureSettings> s;
    s->kind = p.kind;
    s->count = p.count;
    s->mode = p.mode;
    s->each = p.each;
    s->pause = p.pause;
    for (uint32_t i = 0; i < std::size(s->names); ++i) s->names[i] = p.names[i];
    add_pictures(0, m, &*s);
    return 1;
}
int read_particle(const MaterialRecord* r, Material* m) {
    constexpr uint8_t kParticle = 0x40;
    const auto& p = r->rest<ParticlePart>();
    m->picture_change = p.unknown_00;
    m->picture_rate = p.unknown_04;
    m->columns = p.columns;
    m->pictures = uint8_t(p.columns * p.rows);
    if (!m->pictures) m->pictures = 1;
    set_bits(m->look, Material::IsParticle, r->flags & kParticle);
    m->unknown_6c = (1.0f - p.unknown_18) * 2.0f - 1.0f;
    m->unknown_70 = p.unknown_1c * 2.0f - 1.0f;
    if (p.blinks == 1) {
        const port::Temporary<std::array<float, 3>> times;
        *times = {p.on, p.first, p.off};
        add_blinking(m, 4, times->data());
    }
    return 1;
}
int read_chrome(const MaterialRecord* r, Material* m) {
    constexpr uint8_t kInverted = 0x40;
    const auto& p = r->rest<OneLayerPart>();
    m->alpha = 0xff;
    add_first_layer(m, p.texture, p.mix, r->alpha);
    set_bits(m->look, Material::InvertedChrome, r->flags & kInverted);
    return 1;
}
int read_iced(const MaterialRecord* r, Material* m) {
    const auto& p = r->rest<IcedPart>();
    m->alpha = r->alpha;
    set_alpha(m->layers[0], p.first_alpha);
    add_first_layer(m, p.texture, p.mix, r->alpha);
    m->flags |= 8;
    return 1;
}
int read_waves(const MaterialRecord* r, Material* m) {
    const auto& p = r->rest<WavePart>();
    static constexpr Matrix kUnit{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    set_texture_matrix(&kUnit, 0, m);
    const port::Temporary<WaveDescription> s;
    s->count = p.count;
    s->steepness = p.steepness;
    s->round = p.round;
    for (uint32_t i = 0; i < 3; ++i) {
        const WavePart::Wave& w = p.waves[i];
        s->height[i] = w.height;
        s->length[i] = w.length;
        s->speed[i] = w.speed;
        s->degrees[i] = w.degrees;
        s->x[i] = w.x;
        s->y[i] = w.y;
    }
    add_waves(m, &*s);
    return 1;
}
int read_merged(const MaterialRecord* r, Material* m) {
    const auto& p = r->rest<MergedPart>();
    m->alpha = 0xff;
    add_first_layer(m, p.first, p.mix, r->alpha);
    add_layer(m, named(p.second), 2);
    m->scale_u[0] = p.moving.scale_u;
    m->scale_v[0] = p.moving.scale_v;
    return 1;
}
int read_ripple(const MaterialRecord* r, Material* m) {
    const auto& p = r->rest<RipplePart>();
    m->ripple_kind = p.unknown_04 == 1;
    const port::Temporary<WaveDescription> s;
    s->time = p.time;
    s->count = 1;
    s->height[0] = p.height;
    s->length[0] = p.length;
    s->speed[0] = p.speed;
    s->steepness = p.steepness;
    s->round = 1;
    add_waves(m, &*s);
    std::memcpy(m->second_colour, p.colour, sizeof p.colour);
    set_source(m->layers[0], MaterialLayer::Picture1);
    m->look &= ~uint32_t(Material::TestDepth | Material::WriteDepth | Material::InFog);
    m->flags |= Material::BothSides;
    return 1;
}
int read_two_layers(const MaterialRecord* r, Material* m) {
    const auto& p = r->rest<TwoLayerPart>();
    set_mix(add_layer(m, named(p.first), 1), mix_of(p.mix));
    add_layer(m, named(p.second), 1);
    return 1;
}
int read_decal(const DecalRecord* r, Material* m) {
    set_blend(m, r->blend);
    set_mix(add_layer(m, named(r->texture), 1), mix_of(r->mix));
    m->look |= Material::TestDepth | Material::WriteDepth;
    m->alpha = r->alpha;
    set_bits(m->unknown_7c, 1, r->flags & 1);
    m->unknown_80 = r->unknown_04;
    m->unknown_84 = r->unknown_08 * 0.0111111114f;
    return 1;
}
// ---- the steps that no file of the game has ---------------------------------------------------------------------------------------------
int read_look_bits(const MaterialRecord* r, Material* m) {
    constexpr uint32_t kByFlag = 0x200, kLower = 0x400, kUpper = 0x800;
    set_bits(m->look, kByFlag, r->flags & 0x40);
    switch (r->rest<uint8_t>()) {
    case 0: m->look &= ~(kLower | kUpper); break;
    case 1: m->look = (m->look & ~kLower) | kUpper; break;
    case 2: m->look |= kLower | kUpper; break;
    default: break;
    }
    return 1;
}
int read_added_picture(const MaterialRecord* r, Material* m) {
    const auto& p = r->rest<AddedPicturePart>();
    set_mix(add_layer(m, named(p.texture), 0), mix_of(p.mix));
    m->scale_u[0] = p.scale_u;
    m->scale_v[0] = p.scale_v;
    return 1;
}
int read_still_picture(const MaterialRecord* r, Material* m) {
    const auto& p = r->rest<CutPicturePart>();
    const int32_t mix = p.mix == 1 ? MaterialLayer::Add : p.mix == 2 ? MaterialLayer::Subtract : MaterialLayer::Merge; // unlike mix_of
    MaterialLayer& l = add_layer(m, named(p.texture), 0);
    set_mix(l, mix);
    set_alpha(l, p.alpha);
    const port::Temporary<MovingSettings> s;
    *s = {MovingRecord::None, 1, 0, 0, 0, 0, 0, 1, 1, 0, 0, port::undefined_number()};
    add_moving(m, 0, &*s);
    m->flags = uint16_t((m->flags & ~0x40u) | 0x20);
    return 1;
}
int read_moving_palette(const MaterialRecord* r, Material* m) {
    constexpr uint32_t kColoured = 0, kSecond = 1;       // places of the changes
    const auto& p = r->rest<PalettePart>();
    const port::Temporary<PaletteSettings> s;
    if (p.first.mode != MovingRecord::None) {
        const MovingRecord& v = p.first.moving;
        float strength;
        std::memcpy(&strength, p.first.unknown_28, 4);
        s->moving = {p.first.mode, v.end, v.axis_u, v.axis_v, v.speed_u, v.speed_v, v.pause, v.most_u, v.most_v, v.tree_name, v.object_name, strength};
        m->scale_u[0] = p.first.scale_u;
        m->scale_v[0] = p.first.scale_v;
    }
    s->flags = (p.first.unknown_00[0] >> 1) & 1;          // the original keeps what was on its stack in the other bits, which are not used
    s->unknown_2c = p.unknown_68;
    s->duration = p.duration;
    for (uint32_t k = 0; k < 3; ++k) s->channels[k] = {uint32_t(p.channels[k].on & 1), p.channels[k].a, p.channels[k].b};
    add_palette(m, kColoured, &*s);
    // Only the first byte of `on` is set by the original; the others are what was on its stack.
    for (const ColourChannel& c : m->changes->items[kColoured]->moving.channels) port::garbage(reinterpret_cast<const uint8_t*>(&c) + 1, 3);
    if (p.mode == MovingRecord::None) return 1;
    MaterialLayer& l = add_layer(m, named(p.texture), 0);
    set_mix(l, mix_of(p.mix));
    m->scale_u[1] = p.scale_u;
    m->scale_v[1] = p.scale_v;
    const port::Temporary<MovingSettings> second;
    *second = {p.mode, p.end, 0, 0, p.speed_u, p.speed_v, p.pause, p.most_u, p.most_v, 0, 0, port::undefined_number()};
    add_moving(m, kSecond, &*second);
    return 1;
}
int read_one_wave(const MaterialRecord* r, Material* m) {
    static constexpr Matrix kUnit{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    const auto& p = r->rest<OneWavePart>();
    set_texture_matrix(&kUnit, 0, m);
    const port::Temporary<WaveDescription> s;
    s->count = 1;
    s->height[0] = p.height;
    s->length[0] = p.length;
    s->speed[0] = p.speed;
    s->steepness = p.steepness;
    s->round = p.round;
    s->degrees[0] = p.degrees;
    s->x[0] = s->y[0] = port::undefined_number();        // of a round wave: the original never sets the place it starts from
    add_waves(m, &*s);
    return 1;
}
int read_coloured_wave(const MaterialRecord* r, Material* m) {
    const auto& p = r->rest<ColouredWavePart>();
    const port::Temporary<WaveDescription> s;
    s->count = 1;
    s->height[0] = p.height;
    add_waves(m, &*s);
    m->ripple_kind = 2;
    m->unknown_74[0] = p.unknown_08;
    m->unknown_74[1] = 0;
    std::memcpy(m->second_colour, p.colour, sizeof p.colour);
    set_source(m->layers[0], MaterialLayer::Picture1);
    m->look &= ~uint32_t(Material::TestDepth | Material::WriteDepth | Material::InFog);
    return 1;
}
int read_plain_wave(const PlainWaveRecord* r, Material* m) {
    m->unknown_88[0] = std::bit_cast<uint32_t>(r->unknown_00);
    m->unknown_88[1] = std::bit_cast<uint32_t>(r->unknown_04);
    std::memcpy(m->second_colour, &r->colour, sizeof r->colour);
    set_source(m->layers[0], MaterialLayer::Picture1);
    m->look &= ~uint32_t(Material::TestDepth | Material::WriteDepth | Material::InFog);
    return 1;
}
void read_material(Material* m, const uint8_t* file) {
    uint8_t type = *file;
    const auto* const r = reinterpret_cast<const MaterialRecord*>(file + 2);
    using Steps = int32_t[6];                            // for each type, up to a negative one
    for (const int32_t* step = ref<Steps>(original::kMaterialSteps + type * sizeof(Steps)); *step >= 0; ++step) {
        switch (*step) {
        case 0: case 17: case 32: break;
        case 1: read_common(r, m); break;
        case 3: read_moving(r, type, m); break;
        case 4: read_pictures(r, m); break;
        case 5: {
            const auto& p = *reinterpret_cast<const FadingRecord*>(r);
            m->far = p.far;
            m->picture_rate = p.unknown_08;
            m->picture_change = p.unknown_00;
            break;
        }
        case 11: read_particle(r, m); break;
        case 12: read_chrome(r, m); break;
        case 13: read_decal(reinterpret_cast<const DecalRecord*>(r), m); break;
        case 15: read_two_layers(r, m); break;
        case 20: read_ripple(r, m); break;
        case 21: read_merged(r, m); break;
        case 22:
            m->far = r->rest<MovingPart>().scale_v;
            m->near = r->rest<MovingPart>().scale_u;
            break;
        case 25: read_iced(r, m); break;
        case 27: read_waves(r, m); break;
        case 28: read_second_layer(r, m); break;
        case 10: read_look_bits(r, m); break;
        case 16: read_moving_palette(r, m); break;
        case 18: read_added_picture(r, m); break;
        case 19: read_plain_wave(reinterpret_cast<const PlainWaveRecord*>(r), m); break;
        case 23: read_coloured_wave(r, m); break;
        case 24: read_still_picture(r, m); break;
        case 26: read_one_wave(r, m); break;
        case 30: set_alpha(m->layers[0], r->rest<IcedPart>().first_alpha); break;
        case 33: m->picture_change = r->rest<ParticlePart>().unknown_00; break;
        case 34: set_alpha(m->layers[0], uint8_t(std::bit_cast<uint32_t>(r->rest<MovingPart>().scale_u))); break;
        default: type = 0;                                // unknown
        }
    }
    m->order = uint32_t(type) << 24 | (m->order & 0xfff);
    choose_kind(m);
}
} // namespace xmn::zge
