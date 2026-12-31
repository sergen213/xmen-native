#include "effects/containers.h"
#include "effects/definitions.h"
#include "effects/original.h"
#include "heroes/character_effects.h"
#include "zge/runtime_types.h"
#include <algorithm>
#include <cmath>

namespace xmn::effects {
namespace old = original;
namespace {
template <class T> T* begin(T* d, uint32_t name, addr table) {
    xmn::effects::Definition::construct(d, name);
    d->table = table;
    return d;
}
template <class T> T* construct_part(void* memory, EffectOfElement* e, const Definition* d, old::PartTables tables) {
    old::create_part(memory, e, d);
    T* const p = static_cast<T*>(memory);
    p->table = tables.part;
    p->place.table = tables.place;
    return p;
}
}
FunctionDefinition* FunctionDefinition::construct(FunctionDefinition* f, uint32_t name) {
    f->table = old::kFunctionDefinitionTable;
    f->low = 0;
    f->high = f->period = 1;
    f->users = 0;
    f->flags = 0;
    f->entry = {};
    f->entry.key = name;
    zge::insert(&*old::function_definitions, &f->entry);
    return f;
}
void FunctionDefinition::destruct(FunctionDefinition* f) {
    f->table = old::kFunctionDefinitionTable;
    zge::remove(&*old::function_definitions, &f->entry);
}
FunctionDefinition* FunctionDefinition::find(uint32_t name) {
    for (const zge::HashEntry* n = zge::find(&*old::function_definitions, name); n; n = zge::find_next(n)) {
        auto* const f = guest::ptr<FunctionDefinition>(guest::to_guest(n) - offsetof(FunctionDefinition, entry));
        if (f->users) return f;
    }
    return nullptr;
}
MovedNumber* MovedNumber::construct(MovedNumber* m, const FunctionDefinition* f, uint32_t key, uint32_t type) {
    m->function = {guest::to_guest(f)};
    m->key = key;
    m->type = type;
    return m;
}
MovedNumber* MovedNumber::make(const FunctionDefinition* f, const char* key, const char* type) {
    auto* const m = static_cast<MovedNumber*>(xmn::effects::allocate_definition_memory(sizeof(MovedNumber), old::kBindingLine, old::kBindingText));
    const uint32_t name = zge::name_hash(0, key);
    return construct(m, f, name, zge::name_hash(0, type));
}

// ---- transforms --------------------------------------------------------------------------------------------------------------------
TransformDefinition* TransformDefinition::construct(TransformDefinition* d, uint32_t name) {
    begin(d, name, old::kTransformTable);
    d->child = {};
    d->object = d->bone = 0;
    std::ranges::fill(d->offset, 0.0f);
    std::ranges::fill(d->angles, 0.0f);
    std::ranges::fill(d->scales, 1.0f);
    d->relations = PlacedRelative;
    return d;
}
Part* TransformDefinition::make_part(TransformDefinition* d, EffectOfElement* e, uint32_t) {
    Part* const p = construct_part<TransformPart>(old::transform_parts->take(), e, d, old::kTransformPart);
    if (d->relations & HasOwnPlace) e->flags |= 3;
    return p;
}
void TransformDefinition::start(TransformDefinition* d, Part* p) {
    Part* const child = port::virtual_call<Part*>(d->child.get(), 5, p->effect.get(), 0u);
    port::virtual_call<void>(child, 5, &p->place);
    port::virtual_call<void>(d->child.get(), 6, child);
    if (child->flags & heroes::EffectPart::Lasts) p->flags |= heroes::EffectPart::Lasts;
}
void TransformDefinition::finish(TransformDefinition* d) {
    d->flags &= uint16_t(~Endless);
    if (d->object && d->object != zge::name_hash(0, "0")) d->relations |= PlacedRelative;
}
int TransformDefinition::differs(TransformDefinition* d, TransformDefinition* other) {
    const auto kind_of = [](Definition* of) { return port::virtual_call<uint32_t>(of, 2); };
    const uint32_t theirs = kind_of(other);
    if (kind_of(d) != theirs) return 1;
    Definition* const mine = d->child.get();
    Definition* const its = other->child.get();
    const uint32_t first = kind_of(mine);
    if (first != kind_of(its)) return 1;
    return d->child->entry.key != other->child->entry.key;
}

// ---- simple ones -------------------------------------------------------------------------------------------------------------------
ActionDefinition* ActionDefinition::construct(ActionDefinition* d, uint32_t name) {
    begin(d, name, old::kActionTable);
    d->action = 0;
    d->reach_of_action = 1;
    d->materials = {};
    d->effect = {};
    return d;
}
DirectorDefinition* DirectorDefinition::construct(DirectorDefinition* d, uint32_t name) {
    begin(d, name, old::kDirectorTable)->scene = 0;
    return d;
}
LightDefinition* LightDefinition::construct(LightDefinition* d, uint32_t name) { return begin(d, name, old::kLightTable); }
ModelDefinition* ModelDefinition::construct(ModelDefinition* d, uint32_t name) {
    begin(d, name, old::kModelTable);
    d->geometry = 0;
    d->opacity = 1;
    d->turns = zge::name_hash(0, "NONE");
    return d;
}
EmitterDefinition* EmitterDefinition::construct(EmitterDefinition* d, uint32_t name) {
    begin(d, name, old::kEmitterTable)->particles = 0;
    reinterpret_cast<heroes::EmitterDefinition*>(d)->clear_numbers();
    return d;
}

// ---- groups and targets ------------------------------------------------------------------------------------------------------------
GroupDefinition* GroupDefinition::construct(GroupDefinition* d, uint32_t name) {
    begin(d, name, old::kGroupTable)->parts = {};
    return d;
}
void GroupDefinition::destruct(GroupDefinition* d) {
    d->table = old::kGroupTable;
    if (d->parts) {
        d->parts->destroy();
        xmn::effects::release_definition_memory(d->parts.get());
    }
    xmn::effects::Definition::destruct(d);
}
GroupDefinition* GroupDefinition::release(GroupDefinition* d, uint32_t how) {
    destruct(d);
    if (how & 1) xmn::effects::release_definition_memory(d);
    return d;
}
Part* GroupDefinition::make_part(GroupDefinition* d, EffectOfElement* e, uint32_t a) {
    auto* const p = construct_part<GroupPart>(old::group_parts->take(), e, d, old::kGroupPart);
    p->unknown_34 = a;
    return p;
}
TargetDefinition* TargetDefinition::construct(TargetDefinition* d, uint32_t name) {
    begin(d, name, old::kTargetTable);
    d->target = d->unknown_38 = 0;
    return d;
}
Part* TargetDefinition::make_part(TargetDefinition* d, EffectOfElement* e, uint32_t) {
    void* const memory = xmn::effects::allocate_part_memory(sizeof(TargetPart), old::kPartLine, old::kTargetText);
    return memory ? construct_part<TargetPart>(memory, e, d, old::kTargetPart) : nullptr;
}

// ---- those that own a material -----------------------------------------------------------------------------------------------------
BeamDefinition* BeamDefinition::construct(BeamDefinition* d, uint32_t name) {
    begin(d, name, old::kBeamTable);
    d->target = d->texture = 0;
    d->rate_u = d->rate_v = 0;
    d->impact = {};
    d->beam_flags = d->unknown_8d[0] = 0;
    d->size_u = d->size_v = 1;
    d->noise_strength = 128;
    return d;
}
BeamDefinition* BeamDefinition::release(BeamDefinition* d, uint32_t how) {
    d->table = old::kBeamTable;
    if (d->texture) old::release_material(d->texture);
    xmn::effects::Definition::destruct(d);
    if (how & 1) xmn::effects::release_definition_memory(d);
    return d;
}
ScorchMarkDefinition* ScorchMarkDefinition::construct(ScorchMarkDefinition* d, uint32_t name) {
    begin(d, name, old::kScorchMarkTable)->texture = 0;    // the original does not, and frees garbage when the file names no texture that exists
    return d;
}
ScorchMarkDefinition* ScorchMarkDefinition::release(ScorchMarkDefinition* d, uint32_t how) {
    d->table = old::kScorchMarkTable;
    if (d->texture) old::release_material(d->texture);
    xmn::effects::Definition::destruct(d);
    if (how & 1) xmn::effects::release_definition_memory(d);
    return d;
}

TrailDefinition* TrailDefinition::construct(TrailDefinition* d, uint32_t name) {
    begin(d, name, old::kTrailTable)->texture = 0;
    return d;
}
TrailDefinition* TrailDefinition::release(TrailDefinition* d, uint32_t how) {
    d->table = old::kTrailTable;
    if (d->texture) old::release_material(d->texture);
    xmn::effects::Definition::destruct(d);
    if (how & 1) xmn::effects::release_definition_memory(d);
    return d;
}

// ---- those that show over the whole picture, and two that show nothing --------------------------------------------------------------
TemplateDefinition* TemplateDefinition::construct(TemplateDefinition* d, uint32_t name) { return begin(d, name, old::kTemplateTable); }
MessageDefinition* MessageDefinition::construct(MessageDefinition* d, uint32_t name) { return begin(d, name, old::kMessageTable); }
LensFlareDefinition* LensFlareDefinition::construct(LensFlareDefinition* d, uint32_t name) { return begin(d, name, old::kLensFlareTable); }
BloomDefinition* BloomDefinition::construct(BloomDefinition* d, uint32_t name) {
    begin(d, name, old::kBloomTable);
    std::ranges::fill(d->light, uint8_t(0x7f));
    d->blur_levels = 3;
    d->extreme = 0x25;
    d->strength = 0x60;
    return d;
}
SaturationDefinition* SaturationDefinition::construct(SaturationDefinition* d, uint32_t name) {
    begin(d, name, old::kSaturationTable);
    std::ranges::fill(d->blend_color, uint8_t(0x7f));
    std::ranges::fill(d->min_color, uint8_t(0x7f));
    std::ranges::fill(d->max_color, uint8_t(0x7f));
    d->only_blurred = d->depth = 1;
    d->blend = d->vertex_blend = d->kind = 0;
    d->passes = 1;
    return d;
}
MotionBlurDefinition* MotionBlurDefinition::construct(MotionBlurDefinition* d, uint32_t name) {
    begin(d, name, old::kMotionBlurTable);
    std::ranges::fill(d->color, uint8_t(0x7f));
    std::ranges::fill(d->glow_color, uint8_t(0x7f));
    d->strength = d->glow_strength = 0x20;
    d->blend = 0;
    d->layer = {1, 1, 1, 1};
    d->glow.scale_x = d->glow.offset_x = d->glow.offset_y = 1; // scale_y is left
    return d;
}

// ---- sounds ------------------------------------------------------------------------------------------------------------------------
SoundDefinition* SoundDefinition::construct(SoundDefinition* d, uint32_t name) {
    xmn::effects::Definition::construct(d, name);
    d->set_table = old::kSoundSetBaseTable;
    for (world::NamedSound& s : d->sounds) world::NamedSound::construct(&s, 0);
    d->table = old::kSoundTable;
    d->set_table = old::kSoundSetTable;
    return d;
}
void SoundDefinition::destruct(SoundDefinition* d) {
    d->table = old::kSoundTable;
    d->set_table = old::kSoundSetBaseTable;
    for (uint32_t i = kSounds; i--;) world::NamedSound::destruct(&d->sounds[i]);
    xmn::effects::Definition::destruct(d);
}
SoundDefinition* SoundDefinition::release(SoundDefinition* d, uint32_t how) {
    destruct(d);
    if (how & 1) xmn::effects::release_definition_memory(d);
    return d;
}

// ---- lightning ---------------------------------------------------------------------------------------------------------------------
VertexStore* VertexStore::create(VertexStore* s, uint32_t count) {
    s->entries = heroes::keep(static_cast<Entry*>(zge::operator_new(count * sizeof(Entry))));
    zge::clear(&s->used);
    zge::clear(&s->unused);
    for (uint32_t i = 0; i < count; ++i) zge::push_front(&s->unused, s->entries.get() + i);
    return s;
}
LightningDefinition* LightningDefinition::construct(LightningDefinition* d, uint32_t name) {
    begin(d, name, old::kLightningTable);
    d->bolt_flags = d->unknown_35[0] = 0;
    d->texture = 0;
    d->most_instances = 1;
    d->store = {};
    return d;
}
void LightningDefinition::destruct(LightningDefinition* d) {
    d->table = old::kLightningTable;
    if (d->texture) old::release_material(d->texture);
    if (VertexStore* const s = d->store.get()) {
        auto* e = static_cast<VertexStore::Entry*>(s->unused.first.get());
        for (int32_t i = 0; i < s->unused.count; ++i, e = static_cast<VertexStore::Entry*>(e->next.get())) {
            if (!e->vertices) continue;
            zge::destroy(e->vertices.get());
            e->vertices = {};
        }
        zge::operator_delete(s->entries.get());
        zge::operator_delete(s);
    }
    xmn::effects::Definition::destruct(d);
}
LightningDefinition* LightningDefinition::release(LightningDefinition* d, uint32_t how) {
    destruct(d);
    if (how & 1) xmn::effects::release_definition_memory(d);
    return d;
}
void LightningDefinition::make_vertices(LightningDefinition* d) {
    static const float kShortest = 0.00999999978f, kNever = 0, kUsual = 30, kOne = 1, kFrame = 0.0333333351f;
    constexpr uint32_t kLeast = 200, kMostSegments = 32, kVerticesOfSegment = 8, kStrip = 2;
    d->store = {};
    const uint32_t strikes = std::max(std::max(d->random_bolts + d->bolts, 1u) >> 1, 1u);
    zge::x87 life = zge::x87(d->bolt_lifetime) + d->varies;
    if (life < kShortest) life = kShortest;
    float frequency = d->strike_frequency;
    for (const zge::Link* l = d->moved.first.get(); l; l = l->next.get()) {
        const auto* const m = static_cast<const MovedNumber*>(l);
        if (m->key != zge::name_hash(0, "StrikeFrequency")) continue;
        frequency = m->function->low > m->function->high ? m->function->low : m->function->high;
        break;
    }
    if (frequency == kNever) frequency = kUsual;
    zge::x87 pause = kOne / zge::x87(frequency);
    if (pause < kFrame) pause = kFrame;
    const uint32_t wanted = (uint32_t(int32_t(float(life / pause))) + 1) * d->most_instances * strikes * 2;
    uint32_t count = std::max(wanted, kLeast);
    count = std::max(count * 2 / 10 + count, kLeast);
    d->store = heroes::keep(VertexStore::create(static_cast<VertexStore*>(zge::operator_new(sizeof(VertexStore))), count));
    const uint32_t vertices = std::min(d->segments + 1, kMostSegments) * kVerticesOfSegment;
    auto* e = static_cast<VertexStore::Entry*>(d->store->unused.first.get());
    for (uint32_t i = 0; i < count; ++i, e = static_cast<VertexStore::Entry*>(e->next.get()))
        e->vertices = i < wanted ? heroes::keep(zge::create_vertices(kStrip, 0, vertices)) : Ptr<zge::DrawVertices>{};
}
namespace {
heroes::CharacterEffects* effects_of_holder(const Making* from) {
    using namespace heroes::original;
    using heroes::Kind;
    EffectOfElement* const effect = from->part ? from->part->effect.get() : nullptr;
    void* const holder = effect ? effect->holder.get() : nullptr;
    if (!holder) return nullptr;
    void* const entity = guest::ptr<void>(entity_of_model(port::virtual_call<uint32_t>(holder, 11)));
    if (const void* const c = zge::dynamic_cast_to(entity, kEntityType, type_of(Kind::Character))) return guest::ref<Ptr<heroes::CharacterEffects>>(guest::to_guest(c) + 0xd68).get();
    const void* const f = zge::dynamic_cast_to(entity, kEntityType, type_of(Kind::Fighter));
    const addr parts = f ? guest::ref<addr>(guest::to_guest(f) + 0x4d0) : 0;
    return parts ? guest::ref<Ptr<heroes::CharacterEffects>>(parts + 0x854).get() : nullptr;
}
}
EffectElement* LightningDefinition::make_element(LightningDefinition* d, Making* from) {
    from->definition = heroes::keep<Definition>(d);
    heroes::CharacterEffects* const effects = d->bolt_flags & (Skeleton | SkeletonRandom) ? effects_of_holder(from) : nullptr;
    if (effects && effects->playing) return nullptr;    // lightning runs over the character
    auto* const e = static_cast<heroes::LightningElement*>(heroes::original::lightning_elements->take())->create(from);
    e->make_modifiers();
    if (effects) effects->playing = e->is_noted = 1;
    return e;
}
} // namespace xmn::effects
