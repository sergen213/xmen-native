#pragma once
// What an effect is made of, as its file says it. The bases belong to the engine; here are the kinds that this game adds, and groups:
// a group is a set of named definitions, written as "name=definition name=definition".
#include "heroes/character_effects.h"
#include "heroes/effect_elements.h"
#include "zge/containers.h"


namespace xmn::heroes {
struct EmitterDefinition : ElementDefinition {
    uint32_t particles, numbers[16];               // 34: numbers that replace those of the particles
    float depends_on_speed, most_change;           // 78
    uint32_t restarts_with, bones;                 // 80: bones: name of a set of them
    float bones_from, bones_to;
    EmitterDefinition* create(uint32_t particles_, uint32_t name_);
    EmitterDefinition* release(uint32_t how);
    EmitterElement* make_element(void* made_from);
    void look_at_time();                           // whether it ends by itself
    void clear_numbers();
};
static_assert(offsetof(EmitterDefinition, depends_on_speed) == 0x78 && offsetof(EmitterDefinition, bones_to) == 0x8c && sizeof(EmitterDefinition) == 0x90);
ModelElement* make_model_element(ElementDefinition*, void* made_from); // methods of its definition
ElementDefinition* release_model_definition(ElementDefinition*, uint32_t how);
// Finds the definition with this name, or makes one for particles or a model of the game. nullptr: neither.
ElementDefinition* definition_named(const char* name);

struct NamedDefinitions {
    struct Entry : zge::HashEntry { Ptr<ElementDefinition> definition; };
    static_assert(sizeof(Entry) == 0x14);
    zge::HashTable table;
    Ptr<Entry> entries;
    uint32_t count;
    NamedDefinitions* create(char* text);          // changes the text
    void destroy();
    void for_each(port::addr visitor, uint32_t a, void* b); // visitor(definition, a, b)
};
struct GroupDefinition : ElementDefinition {
    float pause;                                   // 34: between the starts of two of them
    Ptr<NamedDefinitions> parts;
    void start(EffectPart* group);
    void turn_on(EffectOfElement*, uint32_t name); // the one with this name
};
struct TurnOn { uint32_t on, name, bits; port::addr shared; };
void create_model_definition(ElementDefinition*, uint32_t shape, uint32_t name);
void turn_on_if_named(const ElementDefinition*, uint32_t, const TurnOn*);
void start_part_of_group(ElementDefinition*, void* parts, EffectOfElement*);
void collect_target_part(EffectPart*, const uint32_t* list_and_name);
uint32_t skip_to_text(Ptr<char>* at);                  // over white space and "="; these return 0 at the end
uint32_t skip_to_gap(Ptr<char>* at);
} // namespace xmn::heroes
