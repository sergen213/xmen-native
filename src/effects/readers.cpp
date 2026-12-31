// Readers of whole definitions of effects: elements ("DefineVFX_...") and functions of time ("FuncDef_...").
#include "effects/containers.h"
#include "effects/definitions.h"
#include "effects/original.h"
#include "world/sound_play.h"
#include "zge/string.h"
#include "zge/xml.h"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace xmn::effects {
namespace old = original;
namespace {
using zge::XmlDocument;
constexpr const char kFloat[] = "ZFloat", kByte[] = "Uint8";
constexpr addr kMustExist = ~0u;

// Reads the attributes of one definition into it. When something that must exist does not, the rest is left out.
class Fields {
    XmlDocument* xml_;
    zge::List* moved_;                                     // nullptr: its numbers cannot be moved
    bool failed_ = false;
    // Whether a function moves the attribute. Then it is noted, and the definition keeps 0.
    bool is_moved(const char* key, const char* type) {
        const FunctionDefinition* const f = find_function(xml_, type, key);
        if (f) zge::push_front(moved_, MovedNumber::make(f, key, type));
        return f;
    }
public:
    Fields(XmlDocument* xml, zge::List* moved) : xml_(xml), moved_(moved) {}
    bool failed() const { return failed_; }
    void plain_number(const char* key, float usual, float& to) { zge::read_range(xml_, key, usual, &to, nullptr); }
    void number(const char* key, float usual, float& to) {
        if (failed_) return;
        if (is_moved(key, kFloat)) to = 0;
        else plain_number(key, usual, to);
    }
    void byte(const char* key, uint8_t usual, uint8_t& to) {
        if (failed_) return;
        if (is_moved(key, kByte)) to = 0;
        else zge::read_byte(xml_, key, usual, &to);
    }
    void whole(const char* key, int32_t usual, uint32_t& to) { if (!failed_) zge::read_number(xml_, key, usual, reinterpret_cast<int32_t*>(&to)); }
    void name(const char* key, uint32_t& to, uint32_t usual = 0) { if (!failed_) zge::read_name(xml_, key, usual, &to, nullptr); }
    // The original asks for functions that move these too; there are none for such types (find_function).
    void flag(const char* key, uint32_t& to) { if (!failed_) zge::read_flag(xml_, key, 0, reinterpret_cast<int32_t*>(&to)); }
    // The original looks at the lower 16 bits only, except in lights and places.
    template <class T> void bit(const char* key, T& flags, uint32_t which, int32_t usual = 0, uint32_t looks_at = 0xffff) {
        if (failed_) return;
        const port::Temporary<int32_t> value;
        zge::read_number(xml_, key, usual, &*value);
        flags = T(uint32_t(*value) & looks_at ? flags | which : flags & ~which);
    }
    template <class T> void object(uint32_t (*read)(XmlDocument*, const char*, addr, addr*), const char* key, addr usual, T& to) {
        static_assert(sizeof(T) == sizeof(addr));
        if (failed_) return;
        const port::Temporary<addr> found;
        if (read(xml_, key, usual, &*found) == kNotFound) failed_ = true;
        else to = std::bit_cast<T>(*found);
    }
};
struct Name {
    uint32_t hash;
    char text[128] = {};
    explicit Name(XmlDocument* xml) { zge::read_name(xml, "name", 0, &hash, text); }
};
constexpr const char* kOffsets[] = {"OffX", "OffY", "OffZ"}, *kScales[] = {"ScaleX", "ScaleY", "ScaleZ"}, *kAngles[] = {"RotX", "RotY", "RotZ"};
constexpr struct { const char* key; uint16_t bit; int32_t usual; } kRelations[] = {{"AbsoluteRelative", TransformDefinition::HasOwnPlace, 0},
    {"RotationRelative", TransformDefinition::TurnsRelative, 0}, {"PositionRelative", TransformDefinition::PlacedRelative, 1}, {"StartRelative", TransformDefinition::StartsRelative, 0}};
}

// ---- place of an element -------------------------------------------------------------------------------------------------------------
uint32_t read_placement(Placement* p, XmlDocument* xml) {
    // No reader here can fail: the original has a way out for that, which would read address 0.
    const auto numbers = [&](const char* const (&keys)[3], float usual, float (&to)[3]) {
        for (uint32_t i = 0; i < 3; ++i) {
            if (const FunctionDefinition* const f = find_function(xml, kFloat, keys[i])) {
                MovedNumber* const m = MovedNumber::make(f, keys[i], kFloat);
                if (p->moved_count < Placement::kMostMoved) p->moved[p->moved_count++] = heroes::keep(m);
                to[i] = 0;
                p->is_given = 1;
            } else if (zge::read_range(xml, keys[i], usual, &to[i], nullptr)) p->is_given = 1;
        }
    };
    numbers(kOffsets, 0, p->offset);
    numbers(kScales, 1, p->scales);
    numbers(kAngles, 0, p->angles);
    if (zge::read_name(xml, "RelObj", 0, &p->object, nullptr)) p->is_given = 1;
    if (zge::read_name(xml, "RelPart", 0, &p->bone, nullptr)) p->is_given = 1;
    for (const auto& r : kRelations) {
        const port::Temporary<int32_t> value;
        const uint32_t found = read_choice(xml, r.key, r.usual, &*value);
        p->relations = uint16_t(*value ? p->relations | r.bit : p->relations & ~r.bit);
        if (found == kRead) p->is_given = 1;
    }
    return p->is_given;
}
TransformDefinition* TransformDefinition::place_for(const Placement& p, uint32_t name) {
    auto* const d = static_cast<TransformDefinition*>(xmn::effects::allocate_definition_memory(sizeof(TransformDefinition), old::kElementLine, old::kTransformText));
    if (!d) return nullptr;
    construct(d, name)->hold();
    std::ranges::copy(p.offset, d->offset);
    std::ranges::copy(p.scales, d->scales);
    std::ranges::copy(p.angles, d->angles);
    d->object = p.object;
    d->bone = p.bone;
    d->relations = p.relations;
    for (uint32_t i = 0; i < p.moved_count; ++i) zge::push_front(&d->moved, p.moved[i].get());
    return d;
}

// ---- elements ------------------------------------------------------------------------------------------------------------------------
namespace {
// The transform takes the name of the element, which gets another one.
void hang_on(TransformDefinition* on, Definition* d, char* name) {
    on->child = heroes::keep(d);
    on->reach = d->reach;
    on->flags &= uint16_t(~Definition::Endless);
    on->lifetime = d->lifetime;
    zge::remove(&*old::definitions, &d->entry);
    const uint32_t key = zge::name_hash(0, zge::append_text(name, "_Child"));
    zge::create(&d->entry);
    d->entry.key = key;
    zge::insert(&*old::definitions, &d->entry);
}
template <class D, class Read> uint32_t define(XmlDocument* xml, addr text, Read read, float usual_reach = 1) {
    Name name(xml);
    void* const memory = xmn::effects::allocate_definition_memory(sizeof(D), old::kElementLine, text);
    if (!memory) return 0;
    D* const d = D::construct(static_cast<D*>(memory), name.hash);
    d->hold();
    TransformDefinition* transform = nullptr;
    {
        const port::Temporary<Placement> place;
        std::ranges::fill(place->scales, 1.0f);
        if (read_placement(&*place, xml)) transform = TransformDefinition::place_for(*place, name.hash);
    }
    Fields fields(xml, &d->moved);
    fields.number("CullRadius", usual_reach, d->reach);
    fields.number("Delay", 0, d->delay);
    fields.number("Lifetime", 0, d->lifetime);
    read(fields, *d);
    if (fields.failed()) {
        d->let_go();
        if (transform) transform->let_go();
        return 0;
    }
    if (transform) hang_on(transform, d, name.text);
    port::virtual_call<void>(d, 9);
    return 0;
}
constexpr const char* kColors[] = {"Red", "Green", "Blue", "Alpha"};
}
uint32_t define_transform(addr, XmlDocument* xml) {
    const Name name(xml);
    void* const memory = xmn::effects::allocate_definition_memory(sizeof(TransformDefinition), old::kElementLine, old::kTransformText);
    if (!memory) return 0;
    auto* const d = TransformDefinition::construct(static_cast<TransformDefinition*>(memory), name.hash);
    d->hold();
    Fields fields(xml, &d->moved);
    fields.number("CullRadius", 1, d->reach);
    fields.number("Delay", 0, d->delay);
    fields.number("Lifetime", 0, d->lifetime);
    fields.object(&read_definition, "VFXDef", kMustExist, d->child);
    for (const auto& r : kRelations) fields.bit(r.key, d->relations, r.bit, r.usual, ~0u);
    for (uint32_t i = 0; i < 3; ++i) fields.number(kOffsets[i], 0, d->offset[i]);
    for (uint32_t i = 0; i < 3; ++i) fields.number(kAngles[i], 0, d->angles[i]);
    for (uint32_t i = 0; i < 3; ++i) fields.number(kScales[i], 1, d->scales[i]);
    fields.name("RelObj", d->object);
    fields.name("RelPart", d->bone);
    if (fields.failed()) d->let_go();
    else port::virtual_call<void>(d, 9);
    return 0;
}
uint32_t define_action(addr, XmlDocument* xml) {
    return define<ActionDefinition>(xml, old::kActionText, [](Fields& f, ActionDefinition& d) {
        f.name("Action", d.action);
        f.number("RadiusOfInfluence", 1, d.reach_of_action);
        f.object(&read_material_list, "MaterialList", 0, d.materials);
        f.object(&read_definition, "VFXDef", 0, d.effect);
        f.number("ActionInterval", 1, d.pause);
        f.number("RandomIntervalFactor", 1, d.varies);
        f.number("Probability", 1, d.chance);
        f.name("Entity", d.who, zge::name_hash(0, "AIEntity"));
    });
}
uint32_t define_director(addr, XmlDocument* xml) {
    return define<DirectorDefinition>(xml, old::kDirectorText, [](Fields& f, DirectorDefinition& d) { f.name("Director", d.scene); });
}
uint32_t define_light(addr, XmlDocument* xml) {
    constexpr float kRange = 6;
    return define<LightDefinition>(xml, old::kLightText, [](Fields& f, LightDefinition& d) {
        for (uint32_t i = 0; i < 16; ++i) {
            char key[16];
            std::snprintf(key, sizeof key, "Group%u", i);
            f.bit(key, d.groups, 1u << i, i == 0, ~0u);
        }
        for (uint32_t i = 0; i < 3; ++i) f.number(kColors[i], 1, d.color[i]);
        f.number("DirectionX", 0, d.direction[0]);
        f.number("DirectionY", -1, d.direction[1]);
        f.number("DirectionZ", 0, d.direction[2]);
        f.number("Radius", kRange, d.range);
        f.number("Angle", 360, d.angle);
        f.number("HotSpot", 360, d.hot_spot);
        f.number("AttenFactor", 0.5f, d.attenuation);
        f.number("Intensity", 1, d.intensity);
    }, kRange);
}
uint32_t define_model(addr, XmlDocument* xml) {
    return define<ModelDefinition>(xml, old::kModelText, [](Fields& f, ModelDefinition& d) {
        f.object(&read_geometry, "Geom", kMustExist, d.geometry);
        f.name("BillboardMode", d.turns);
        f.number("Alpha", 1, d.opacity);
        f.byte("LightGroup", 0, d.light_group);
        f.name("RenderLayer", d.layer);
        f.bit("EnableShadow", d.model_flags, ModelDefinition::Shadow);
        f.bit("EnableDynamics", d.model_flags, ModelDefinition::Dynamics);
    });
}
uint32_t define_lightning(addr, XmlDocument* xml) {
    return define<LightningDefinition>(xml, old::kLightningText, [](Fields& f, LightningDefinition& d) {
        using D = LightningDefinition;
        f.bit("EmitFromSkeleton", d.bolt_flags, D::Skeleton);
        f.bit("EmitFromSkeletonRandom", d.bolt_flags, D::SkeletonRandom);
        f.bit("AnimateBolts", d.bolt_flags, D::Animated);
        f.bit("ScaleExtents", d.bolt_flags, D::ScaledExtents);
        f.bit("RestrictToRadius", d.bolt_flags, D::InRadius);
        f.bit("RestrictToPlane", d.bolt_flags, D::InPlane);
        f.bit("AlwaysPositive", d.bolt_flags, D::Positive);
        f.bit("AlwaysNegative", d.bolt_flags, D::Negative);
        f.number("RandomLifetimeFactor", 0.25f, d.varies);
        f.name("TargetName", d.target);
        f.object(&read_material, "Texture", kMustExist, d.texture);
        f.whole("TextureCountU", 1, d.pictures_u);
        f.whole("TextureCountV", 1, d.pictures_v);
        f.whole("TextureSegmentCount", 1, d.texture_segments);
        f.number("BoltWidth", 0.100000001f, d.width);
        f.number("RandomWidthFactor", 0, d.varies_width);
        for (uint32_t i = 0; i < 4; ++i) f.number(kColors[i], 255, d.color[i]);
        f.number("AlphaNoise_Frequency", 0.100000001f, d.noise_frequency);
        f.number("AlphaNoise_Amplitude", 0.100000001f, d.noise_strength);
        f.whole("BoltSegmentCount", 4, d.segments);
        f.number("BoltExtentX", 0.400000006f, d.extent[0]);
        f.number("BoltExtentY", 0.400000006f, d.extent[1]);
        f.number("BoltLifetime", 1, d.bolt_lifetime);
        f.number("StrikeFrequency", 0.5f, d.strike_frequency);
        f.number("JaggedIndex", 0.200000003f, d.jagged);
        f.number("TargetRadius", 0, d.target_radius);
        f.number("OriginRadius", 0, d.origin_radius);
        f.whole("AlphaFadeSpan", 0, d.fade_span);
        f.whole("BoltsPerStrike", 1, d.bolts);
        f.whole("RandomBoltFactor", 0, d.random_bolts);
        f.whole("Hotness", 1, d.hotness);
        f.whole("HotBoltPercentage", 100, d.hot_percentage);
        f.number("NearCulling", -1, d.near_limit);
        f.object(&read_definition, "ImpactEffect", 0, d.impact);
        f.whole("MaxNumInstances", 1, d.most_instances);
    });
}
uint32_t define_emitter(addr, XmlDocument* xml) {
    return define<EmitterDefinition>(xml, old::kEmitterText, [](Fields& f, EmitterDefinition& d) {
        constexpr float kUnset = EmitterDefinition::kUnset;
        f.object(&read_particles, "EmitterDef", kMustExist, d.particles);
        f.whole("NumBurstParticles", 10, d.burst);
        f.name("SkelEmitFilter", d.bones);
        f.number("SkelEmitStart", 0, d.bones_from);
        f.number("SkelEmitEnd", 1, d.bones_to);
        f.number("EmitRate", kUnset, d.rate);
        f.number("EmitRateVar", kUnset, d.varies_rate);
        f.number("InitialSpeed", kUnset, d.speed);
        f.number("InitialSpeedVar", kUnset, d.varies_speed);
        f.number("InitialSize", kUnset, d.first_size);
        f.number("EndSize", kUnset, d.last_size);
        f.number("ParticleLife", kUnset, d.particle_life);
        f.number("ParticleLifeVar", kUnset, d.varies_particle_life);
        f.number("SpinTime", kUnset, d.spin_time);
        f.number("SpinTimeVar", kUnset, d.varies_spin_time);
        f.number("BoundingVolumeRadius", kUnset, d.radius);
        f.number("BoundingVolumeX", kUnset, d.box[0]);
        f.number("BoundingVolumeY", kUnset, d.box[1]);
        f.number("BoundingVolumeZ", kUnset, d.box[2]);
        f.number("FadeIn", kUnset, d.fades_in);
        f.number("FadeOut", kUnset, d.fades_out);
        f.number("InheritedVelocity", 0, d.inherited_speed);
        f.number("MaxAccel", 300, d.most_change);
    });
}
uint32_t define_group(addr, XmlDocument* xml) {
    return define<GroupDefinition>(xml, old::kGroupText, [](Fields& f, GroupDefinition& d) {
        f.number("PropagatedDelay", 0, d.pause);
        f.object(&read_group, "Group", 0, d.parts);
    });
}
uint32_t define_beam(addr, XmlDocument* xml) {
    return define<BeamDefinition>(xml, old::kBeamText, [](Fields& f, BeamDefinition& d) {
        f.name("TargetName", d.target);
        f.number("BeamRadius", 0.100000001f, d.radius);
        f.number("TargetRadius", -1, d.target_radius);
        f.number("BeamLength", -1, d.length);
        for (uint32_t i = 0; i < 4; ++i) f.number(kColors[i], 128, d.color[i]);
        f.whole("AlphaNoise_Type", 1, d.noise_kind);
        f.number("AlphaNoise_Frequency", 0.100000001f, d.noise_frequency);
        f.number("AlphaNoise_Amplitude", 0, d.noise_strength);
        f.object(&read_material, "Texture", kMustExist, d.texture);
        f.whole("TextureRepeateCount", 1, d.repeats);
        f.number("USize", 1, d.size_u);
        f.number("VSize", 1, d.size_v);
        f.number("URate", 0, d.rate_u);
        f.number("VRate", 0, d.rate_v);
        f.whole("CrossSections", 1, d.cross_sections);
        f.whole("Hotness", 1, d.hotness);
        f.whole("OriginFadePercent", 0, d.origin_fade);
        f.whole("TargetFadePercent", 0, d.target_fade);
        f.bit("AllignImpactToBeam", d.beam_flags, BeamDefinition::AlignsImpact);
        f.bit("TessellateBeam", d.beam_flags, BeamDefinition::Tessellated);
        f.object(&read_definition, "ImpactEffect", 0, d.impact);
        f.name("TracerName", d.tracer);
        f.bit("ForceAlignmentVertical", d.beam_flags, BeamDefinition::StaysUpright);
    });
}
uint32_t define_target(addr, XmlDocument* xml) {
    return define<TargetDefinition>(xml, old::kTargetText, [](Fields& f, TargetDefinition& d) { f.name("TargetName", d.target); });
}
uint32_t define_sound(addr, XmlDocument* xml) {
    return define<SoundDefinition>(xml, old::kSoundText, [xml](Fields&, SoundDefinition& d) {
        constexpr const char* kKeys[SoundDefinition::kSounds] = {"Ambience", "Ambience2", "Activate", "Deactivate", "Deactivate2"};
        struct Sounds { world::NamedSound all[SoundDefinition::kSounds]; };
        const port::Temporary<Sounds> read;
        for (uint32_t i = 0; i < SoundDefinition::kSounds; ++i) {
            world::NamedSound* const s = &read->all[i];
            world::NamedSound::construct(s, 0);
            world::read_sound_plainly(xml, kKeys[i], nullptr, s);
            world::NamedSound::assign(&d.sounds[i], s);
        }
        for (uint32_t i = SoundDefinition::kSounds; i--;) world::NamedSound::destruct(&read->all[i]);
    });
}
uint32_t define_scorch_mark(addr, XmlDocument* xml) {
    return define<ScorchMarkDefinition>(xml, old::kScorchMarkText, [](Fields& f, ScorchMarkDefinition& d) {
        f.object(&read_material, "Texture", kMustExist, d.texture);
        f.number("TimeToLive", 10, d.seconds);
        f.number("FadeInTime", 1, d.fades_in);
        f.number("FadeOutTime", 1, d.fades_out);
        f.number("Size", 2, d.size);
        f.number("MinTimeInterval", 1, d.least_pause);
        f.number("MinDistanceInterval", 1, d.least_way);
        for (uint32_t i = 0; i < 4; ++i) f.byte(kColors[i], 127, d.color[i]);
        f.number("FuzzyDistance", 0, d.scatter);
    });
}

uint32_t define_template(addr, XmlDocument* xml) {
    return define<TemplateDefinition>(xml, old::kTemplateText, [](Fields&, TemplateDefinition&) {});
}
uint32_t define_message(addr, XmlDocument* xml) {
    return define<MessageDefinition>(xml, old::kMessageText, [xml](Fields& f, MessageDefinition& d) {
        if (f.failed()) return;
        const zge::TemporaryString text("");
        {
            const zge::TemporaryString found;
            text->assign(*xml->attribute(&*found, "Message"));
        }
        // As the original copies it: the rest is filled with 0, and a text of 256 letters or more has none at its end.
        if (text->length < 1) { d.text[0] = 0; return; }
        const size_t letters = strnlen(text->text.get(), MessageDefinition::kLetters);
        std::memcpy(d.text, text->text.get(), letters);
        std::memset(d.text + letters, 0, MessageDefinition::kLetters - letters);
    });
}
uint32_t define_bloom(addr, XmlDocument* xml) {
    return define<BloomDefinition>(xml, old::kBloomText, [](Fields& f, BloomDefinition& d) {
        for (uint32_t i = 0; i < 3; ++i) f.byte(kColors[i], 16, d.light[i]);
        f.byte(kColors[3], 127, d.light[3]);
        f.byte("BlurLevel", 3, d.blur_levels);
        f.byte("JitterAddAlpha", 100, d.extreme);
        f.byte("FinalAddAlpha", 100, d.strength);
    });
}
uint32_t define_saturation(addr, XmlDocument* xml) {
    return define<SaturationDefinition>(xml, old::kSaturationText, [](Fields& f, SaturationDefinition& d) {
        f.name("BlendMode", d.blend);
        f.name("VtxBlendMode", d.vertex_blend);
        f.name("Type", d.kind);
        const auto color = [&f](const char* of, uint8_t (&to)[4]) {
            for (uint32_t i = 0; i < 4; ++i) {
                char key[24];
                std::snprintf(key, sizeof key, "%s_%s", of, kColors[i]);
                f.byte(key, 127, to[i]);
            }
        };
        color("BlendColor", d.blend_color);
        color("MinColor", d.min_color);
        color("MaxColor", d.max_color);
        f.number("BlurLevel", 1, d.only_blurred);
        f.number("ZValue", 1, d.depth);
        f.byte("NumPasses", 1, d.passes);
    });
}
uint32_t define_motion_blur(addr, XmlDocument* xml) {
    return define<MotionBlurDefinition>(xml, old::kMotionBlurText, [](Fields& f, MotionBlurDefinition& d) {
        f.byte("BlendFactor", 32, d.strength);
        f.name("BlendMode", d.blend);
        for (uint32_t i = 0; i < 4; ++i) f.byte(kColors[i], 127, d.color[i]);
        f.number("Xscale", 1, d.layer.scale_x);
        f.number("Yscale", 1, d.layer.scale_y);
        f.number("Xoffset", 1, d.layer.offset_x);
        f.number("Yoffset", 1, d.layer.offset_y);
        f.byte("Glow_BlendFactor", 32, d.glow_strength);
        for (uint32_t i = 0; i < 4; ++i) {
            char key[16];
            std::snprintf(key, sizeof key, "Glow_%s", kColors[i]);
            f.byte(key, 127, d.glow_color[i]);
        }
        f.number("Glow_Xscale", 1, d.glow.scale_x);
        f.number("Glow_Yscale", 1, d.glow.scale_y);
        f.number("Glow_Xoffset", 1, d.glow.offset_x);
        f.number("Glow_Yoffset", 1, d.glow.offset_y);
    });
}
uint32_t define_lens_flare(addr, XmlDocument* xml) {
    return define<LensFlareDefinition>(xml, old::kLensFlareText, [](Fields& f, LensFlareDefinition& d) {
        for (uint32_t i = 0; i < 4; ++i) f.number(kColors[i], 128, d.color[i]);
        f.number("Brightness", 1, d.brightness);
        f.whole("SizeX", 20, d.size_x);
        f.whole("SizeY", 20, d.size_y);
        f.whole("OcclusionRate", 5, d.occlusion_rate);
        f.whole("NumLayers", 4, d.layers);
        f.flag("UseDirection", d.uses_direction);
        f.flag("SpreadOcclusion", d.spreads_occlusion);
    });
}
uint32_t define_trail(addr, XmlDocument* xml) {
    return define<TrailDefinition>(xml, old::kTrailText, [](Fields& f, TrailDefinition& d) {
        f.number("MaxLength", 5, d.max_length);
        f.number("MinLength", 0, d.min_length);
        f.number("CollapseRate", 5, d.shrink);
        f.object(&read_material, "Texture", kMustExist, d.texture);
        f.number("HeadRadius", 0.100000001f, d.start_width);
        f.number("TailRadius", 0.100000001f, d.end_width);
        f.whole("TextureRepeatCount", 1, d.repeats);
        f.number("USize", 1, d.picture_right);
        f.number("VSize", 1, d.picture_bottom);
        for (uint32_t i = 0; i < 4; ++i) f.number(kColors[i], 255, d.color[i]);
        f.whole("NumPoints", 8, d.points);
        f.whole("CrossSections", 1, d.turns);
        f.whole("Hotness", 1, d.passes);
        f.number("Speed", 10, d.spacing);
    });
}

// ---- functions of time ---------------------------------------------------------------------------------------------------------------
namespace {
template <class F, class Read> uint32_t define_function(XmlDocument* xml, addr text, addr table, Read read) {
    const Name name(xml);
    void* const memory = xmn::effects::allocate_definition_memory(sizeof(F), old::kFunctionLine, text);
    if (!memory) return 0;
    FunctionDefinition::construct(static_cast<FunctionDefinition*>(memory), name.hash);
    F& f = *static_cast<F*>(memory);
    f.table = table;
    f.hold();
    Fields fields(xml, nullptr);
    fields.plain_number("Min", 0, f.low);
    fields.plain_number("Max", 1, f.high);
    fields.plain_number("Period", 1, f.period);
    fields.plain_number("Lifetime", 0, f.lifetime);
    fields.bit("Public", f.flags, FunctionDefinition::Public);
    fields.bit("Idle", f.flags, FunctionDefinition::Idle);
    read(fields, f);
    return 0;
}
}
uint32_t define_template_function(addr, XmlDocument* xml) {
    return define_function<TemplateFunctionDefinition>(xml, old::kTemplateText, old::kTemplateFunctionTable, [](Fields&, TemplateFunctionDefinition&) {});
}
uint32_t define_adsr(addr, XmlDocument* xml) {
    return define_function<AdsrDefinition>(xml, old::kAdsrText, old::kAdsrTable, [](Fields& f, AdsrDefinition& d) {
        f.plain_number("FadeInDuration", 0.25f, d.fades_in);
        f.plain_number("FadeOutDuration", 0.25f, d.fades_out);
    });
}
uint32_t define_perlin(addr, XmlDocument* xml) {
    return define_function<PerlinDefinition>(xml, old::kPerlinText, old::kPerlinTable, [](Fields& f, PerlinDefinition& d) {
        f.plain_number("Persistence", 0.699999988f, d.persistence);
        f.whole("NumOctaves", 6, d.octaves);
    });
}
uint32_t define_sine(addr, XmlDocument* xml) { return define_function<SineDefinition>(xml, old::kSineText, old::kSineTable, [](Fields&, SineDefinition&) {}); }
uint32_t define_curve(addr, XmlDocument* xml) {
    return define_function<CurveDefinition>(xml, old::kCurveText, old::kCurveTable, [](Fields& f, CurveDefinition& d) { f.plain_number("Order", 1, d.order); });
}
uint32_t define_template(addr, XmlDocument* xml) {       // a function that only holds its number
    return define_function<FunctionDefinition>(xml, old::kTemplateText, old::kTemplateTable, [](Fields&, FunctionDefinition&) {});
}
uint32_t define_switch(addr, XmlDocument* xml) {
    return define_function<SwitchDefinition>(xml, old::kSwitchText, old::kSwitchTable, [](Fields& f, SwitchDefinition& d) {
        f.plain_number("Value1", 0, d.values[0]);
        f.plain_number("Value2", 1, d.values[1]);
        f.plain_number("Duration1", 1, d.seconds[0]);
        f.plain_number("Duration2", 1, d.seconds[1]);
        f.plain_number("RandomDurationFactor1", 0.200000003f, d.varies[0]);
        f.plain_number("RandomDurationFactor2", 0.200000003f, d.varies[1]);
    });
}
} // namespace xmn::effects
