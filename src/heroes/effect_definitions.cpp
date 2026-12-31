#include "heroes/effect_definitions.h"
#include "effects/definitions.h"
#include "heroes/original.h"
#include <algorithm>

namespace xmn::heroes {
using namespace original;
namespace {
constexpr uint8_t kEndless = 0x80;                 // flag of a definition
constexpr uint32_t kLine = 0x60e;
}
// ---- particles and models ---------------------------------------------------------------------------------------------------------------
void EmitterDefinition::clear_numbers() {
    constexpr uint32_t kUnset = 0xc640e6b7;        // -12345.67
    for (uint32_t& n : numbers) n = kUnset;
    depends_on_speed = 0;
    most_change = 300;
    bones = 0;
    bones_from = 0;
    bones_to = 1;
}
EmitterDefinition* EmitterDefinition::create(uint32_t particles_, uint32_t name_) {
    create_definition(this, name_);
    set_table(this, kEmitterDefinitionTable);
    clear_numbers();
    particles = particles_;
    flags = time_of_particles(particles_) <= 0 ? flags | kEndless : flags & ~kEndless;
    return this;
}
EmitterDefinition* EmitterDefinition::release(uint32_t how) {
    set_table(this, kEmitterDefinitionTable);
    end_definition(this);
    if (how & 1) free_definition(this);
    return this;
}
void EmitterDefinition::look_at_time() {
    const float own = guest::ref<float>(guest::to_guest(this) + 0x20);
    flags = time_of_particles(particles) <= 0 && own <= 0 ? flags | kEndless : flags & ~kEndless;
}
EmitterElement* EmitterDefinition::make_element(void* made_from) {
    guest::ref<uint32_t>(guest::to_guest(made_from) + 0x8c) = guest::to_guest(this);
    EmitterElement* const e = static_cast<EmitterElement*>(emitter_elements->take())->create(made_from);
    if (port::virtual_call<bool>(e, 1)) {
        e->make_modifiers();
        return e;
    }
    port::virtual_call<void>(e, 0, 1u);
    return nullptr;
}
ModelElement* make_model_element(ElementDefinition* d, void* made_from) {
    guest::ref<uint32_t>(guest::to_guest(made_from) + 0x8c) = guest::to_guest(d);
    ModelElement* const e = static_cast<ModelElement*>(model_elements->take())->create(made_from);
    e->make_modifiers();
    return e;
}
void create_model_definition(ElementDefinition* d, uint32_t shape, uint32_t name) {
    constexpr uint32_t kNone = 0x53425; // "NONE"
    effects::Definition::construct(reinterpret_cast<effects::Definition*>(d), name);
    set_table(d, kModelDefinitionTable);
    const uint32_t at = guest::to_guest(d);
    guest::ref<uint32_t>(at + 0x34) = shape;
    guest::ref<float>(at + 0x38) = 1;
    guest::ref<uint32_t>(at + 0x40) = kNone;
}
ElementDefinition* release_model_definition(ElementDefinition* d, uint32_t how) {
    set_table(d, kModelDefinitionTable);
    end_definition(d);
    if (how & 1) free_definition(d);
    return d;
}
ElementDefinition* definition_named(const char* name) {
    const uint32_t key = type_of_text(0, name);
    if (const void* const known = find_picture(key)) return static_cast<ElementDefinition*>(const_cast<void*>(known));
    const auto begins_with = [&](const Prefix& p) { return !compare_some(name, guest::ptr<const char>(p.text), p.length); };
    void* made = nullptr;
    if (begins_with(kParticlesPrefix)) {
        const uint32_t p = find_particles(key);
        if (!p) return nullptr;
        made = allocate_definition(sizeof(EmitterDefinition), kLine, kEmitterText);
        if (made) static_cast<EmitterDefinition*>(made)->create(p, key);
    } else if (std::ranges::any_of(kModelPrefixes, begins_with)) {
        constexpr uint32_t kModelBytes = 0x48;
        const uint32_t shape = select_geometry(key);
        if (!shape) return nullptr;
        made = allocate_definition(kModelBytes, kLine, kModelText);
        if (made) create_model_definition(static_cast<ElementDefinition*>(made), shape, key);
    } else return nullptr;
    hold_definition(made);
    return static_cast<ElementDefinition*>(made);
}

// ---- groups -----------------------------------------------------------------------------------------------------------------------------
namespace {
bool is_gap(char c) { return c == '\t' || c == '\n' || c == '\r' || c == ' ' || c == '='; }
}
uint32_t skip_to_text(Ptr<char>* at) {
    char* c = at->get();
    while (*c && is_gap(*c)) ++c;
    *at = keep(c);
    return *c != 0;
}
uint32_t skip_to_gap(Ptr<char>* at) {
    char* c = at->get();
    while (*c && !is_gap(*c)) ++c;
    *at = keep(c);
    return *c != 0;
}
NamedDefinitions* NamedDefinitions::create(char* text) {
    constexpr uint32_t kMost = 50;
    struct Pair { char *name, *value; } pairs[kMost];
    uint32_t found = 0;
    Ptr<char> at = keep(text);
    // A name or value ends where the next gap is; the last one of the text may end with it.
    const auto end_word = [&] {
        if (!skip_to_gap(&at)) return false;
        *at.get() = 0;
        at = keep(at.get() + 1);
        return true;
    };
    count = 0;
    while (found < kMost) {
        if (!skip_to_text(&at)) break;
        pairs[found].name = at.get();
        if (!end_word() || !skip_to_text(&at)) break;
        pairs[found++].value = at.get();
        if (!end_word()) break;
    }
    entries = {};
    if (!found) return this;
    zge::create(&table, found);
    entries = keep(static_cast<Entry*>(zge::operator_new(found * sizeof(Entry))));
    count = found;
    for (uint32_t i = 0; i < found; ++i) {
        Entry& e = entries.get()[i];
        const uint32_t key = type_of_text(0, pairs[i].name);
        zge::create(static_cast<zge::HashEntry*>(&e));
        e.key = key;
        e.definition = keep(definition_named(pairs[i].value));
        if (e.definition) zge::insert(&table, &e);
    }
    return this;
}
void NamedDefinitions::destroy() {
    if (!entries) return;
    zge::destroy(&table);
    zge::operator_delete(entries.get());
}
void NamedDefinitions::for_each(addr visitor, uint32_t a, void* b) {
    for (zge::HashEntry* e = zge::first(&table); e; e = zge::following(&table, e))
        port::Original<void(ElementDefinition*, uint32_t, void*)>::call(visitor, port::Convention::Cdecl, static_cast<Entry*>(e)->definition.get(), a, b);
}
void turn_on_if_named(const ElementDefinition* d, uint32_t, const TurnOn* t) {
    if (d->name != t->name) return;
    uint32_t& bits = guest::ref<uint32_t>(t->shared + 0x10);
    bits = t->on ? bits | t->bits : bits & ~t->bits;
}
void GroupDefinition::turn_on(EffectOfElement* e, uint32_t name_) {
    const StackObject<TurnOn> t;
    *t = {1, name_, 1, shared_of_effect(e)};
    parts->for_each(kTurnOnIfNamed, 0, t.get());
}
void start_part_of_group(ElementDefinition* d, void* parts, EffectOfElement* e) {
    EffectPart* const group = guest::ptr<EffectPart>(guest::to_guest(parts) - 0x10); // GroupDefinition::start always gives parts
    auto* const made = port::virtual_call<EffectPart*>(d, 5, e, 0u);
    port::virtual_call<void>(made, 5, parts);
    auto& starts = *group_starts;
    if (starts.pause != 0) {                       // each one a little later than the one before
        guest::ref<float>(guest::to_guest(made) + 0x2c) = -starts.time;
        starts.time = float(x87(starts.time) + starts.pause);
    }
    port::virtual_call<void>(d, 6, made);
    if (made->flags & EffectPart::Lasts) group->flags |= EffectPart::Lasts;
}
void GroupDefinition::start(EffectPart* group) {
    if (!parts || !parts->count) return;
    *group_starts = {0, pause};
    parts->for_each(kStartPartOfGroup, guest::to_guest(group) + 0x10, group->effect.get());
    *group_starts = {};
}
void collect_target_part(EffectPart* p, const uint32_t* list_and_name) {
    if (list_and_name[1] == guest::ref<uint32_t>(guest::to_guest(p->definition.get()) + 0x34))
        zge::push_front(guest::ptr<zge::List>(list_and_name[0]), guest::ptr<zge::Link>(guest::to_guest(p) + 0x34));
    visit_children(&p->attached, kCollectChildren, list_and_name);
}
} // namespace xmn::heroes
