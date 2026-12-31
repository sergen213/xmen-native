// Ends of small classes of effects, their numbers by name, and two getters that hand on to another class.
#include "effects/ends.h"
#include "effects/containers.h"
#include "effects/original.h"
#include "zge/memory.h"

namespace xmn::effects {
namespace old = original;
using guest::ref;
namespace {
constexpr uint32_t kNumbers = 1, kMostNumbers = 10;
constexpr addr kNumbersTable = 0x7facd0, kNumberTable = 0x7facec, kNumbersPool = 0x4ab1224, kNumberPool = 0x4ab11b8, kTargetsPool = 0x4ab11dc,
               kVariableTable = 0x7fad08, kTargetsTable = 0x7fac68, kFunctionTable = 0x7fb420, kFunctionDefinitionsByName = 0x4a923d0, kTellChild = 0x44de80;
zge::ClassPool& pool_at(addr where) { return ref<zge::ClassPool>(where); }
}

EffectNumber* set_number(EffectNumbers* of, uint32_t name, float value) {
    zge::HashTable& table = of->numbers;
    zge::List* const buckets = table.buckets.get();
    for (zge::Link* l = buckets[name % table.size].first.get(); l; l = l->next.get())
        if (static_cast<zge::HashEntry*>(l)->key == name) {
            auto* const n = reinterpret_cast<EffectNumber*>(reinterpret_cast<char*>(l) - offsetof(EffectNumber, entry));
            n->value = value;
            return n;
        }
    uint32_t count = 0;
    for (uint32_t i = 0; i < table.size; ++i) count += buckets[i].count;
    if (count >= kMostNumbers) return nullptr;
    auto* const n = static_cast<EffectNumber*>(pool_at(kNumberPool).take());
    n->entry = {};
    n->entry.key = name;
    zge::insert(&table, &n->entry);
    n->table = kNumberTable;
    n->value = value;
    return n;
}
void give_number(Effect* e, uint32_t name, float value) {
    auto* numbers = static_cast<EffectNumbers*>(e->find(kNumbers));
    if (!numbers) {
        numbers = static_cast<EffectNumbers*>(pool_at(kNumbersPool).take());
        numbers->table = kNumbersTable;
        numbers->kind = kNumbers;
        zge::create(&numbers->numbers, kMostNumbers);
        e->add(numbers);
    }
    EffectNumber* const n = set_number(numbers, name, value);
    if (n && e->root) tell_number(e->root.get(), n);
}
void tell_number(Part* p, EffectNumber* n) {
    if (p->element) port::virtual_call<void>(p->element.get(), 24, n);
    visit_children(&p->place, kTellChild, n);
}
int tell_child_number(Part* child, uint32_t, EffectNumber* n) {
    tell_number(child, n);
    return 1;
}

void destruct_numbers(EffectNumbers* n) {
    n->table = kNumbersTable;
    zge::HashTable& table = n->numbers;
    for (zge::HashEntry* e = zge::first(&table), *next; e; e = next) {
        next = zge::following(&table, e);
        // Its destructor gives the number back to its pool; the table goes right after, so it stays linked.
        port::virtual_call<void>(reinterpret_cast<char*>(e) - offsetof(EffectNumber, entry), 0, 1u);
    }
    zge::destroy(&table);
    n->table = kTargetsTable;                              // that of every modifier
}
void* destroy_numbers(EffectNumbers* n, uint32_t with_memory) {
    destruct_numbers(n);
    if (with_memory & 1) pool_at(kNumbersPool).give_back(n);
    return n;
}
void* destroy_number(EffectNumber* n, uint32_t with_memory) {
    n->table = kVariableTable;
    if (with_memory & 1) pool_at(kNumberPool).give_back(n);
    return n;
}
void* destroy_targets(void* t, uint32_t with_memory) {
    ref<addr>(guest::to_guest(t)) = kTargetsTable;
    if (with_memory & 1) pool_at(kTargetsPool).give_back(t);
    return t;
}
void* destroy_variable(void* v, uint32_t with_memory) {
    ref<addr>(guest::to_guest(v)) = kVariableTable;
    if (with_memory & 1) release_part_memory(v);
    return v;
}
void* destroy_holder_link(HolderLink* l, uint32_t with_memory) {
    destruct_link(l);
    if (with_memory & 1) zge::operator_delete(l);
    return l;
}
void* destroy_place_giver(PlaceGiver* g, uint32_t with_memory) {
    destruct_place_giver(g);
    if (with_memory & 1) release_part_memory(g);
    return g;
}
void* destroy_container(PlaceGiver* g, uint32_t with_memory) {
    Container::destruct(static_cast<Container*>(g));
    if (with_memory & 1) release_part_memory(g);
    return g;
}
void* destroy_function_instance(void* f, uint32_t with_memory) {
    const addr at = guest::to_guest(f);
    ref<addr>(at) = kFunctionTable;
    if (ref<uint8_t>(ref<addr>(at + 0x1c) + 0x28) & 1) {  // the definition has a name
        const addr part = ref<addr>(ref<addr>(at + 0x24) + 0x10);
        if (const addr names = ref<addr>(ref<addr>(part + 0x20) + 0x120)) zge::remove(guest::ptr<zge::HashTable>(names), guest::ptr<zge::HashEntry>(at + 0xc));
    }
    if (with_memory & 1) release_part_memory(f);
    return f;
}
void* destroy_function_definition(void* f, uint32_t with_memory) {
    const addr at = guest::to_guest(f);
    ref<addr>(at) = old::kFunctionDefinitionTable;
    zge::remove(guest::ptr<zge::HashTable>(kFunctionDefinitionsByName), guest::ptr<zge::HashEntry>(at + 4));
    if (with_memory & 1) release_definition_memory(f);
    return f;
}
void* destroy_definition_of(Definition* d, uint32_t with_memory) {
    Definition::destruct(d);
    if (with_memory & 1) release_definition_memory(d);
    return d;
}
uint32_t differs_in_type(Definition* d, Definition* other) {
    const uint32_t theirs = port::virtual_call<uint32_t>(other, 2);
    return port::virtual_call<uint32_t>(d, 2) != theirs;
}
void forget_function_value(void* instance) {
    ref<float>(guest::to_guest(instance) + 0x2c) = 0;
    ref<float>(guest::to_guest(instance) + 0x28) = 0;
}

uint32_t second_of_definition(Part* p) { return ref<uint32_t>(guest::to_guest(p->definition.get()) + 0xc); }
uint32_t giver_of_link(HolderLink* l) { return ref<uint32_t>(guest::to_guest(l) - 0x14); }
void* release_of_place(PlaceGiver* g, uint32_t how) { return release_part(reinterpret_cast<Part*>(reinterpret_cast<char*>(g) - offsetof(Part, place)), how); }
void* release_of_link(HolderLink* l, uint32_t how) { return Effect::release(reinterpret_cast<Effect*>(reinterpret_cast<char*>(l) - offsetof(Effect, link)), how); }
void* release_of_giver(PlaceGiver* g, uint32_t how) { return Effect::release(reinterpret_cast<Effect*>(reinterpret_cast<char*>(g) - offsetof(Effect, giver)), how); }
} // namespace xmn::effects
