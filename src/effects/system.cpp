#include "effects/system.h"
#include "effects/containers.h"
#include "effects/original_containers.h"
#include "zge/containers.h"
#include "zge/memory.h"
#include "zge/string.h"
#include "zge/texture_stores.h"

namespace xmn::effects {
namespace old = original;
using guest::ref;
using zge::HashEntry;
namespace {
// Nothing was found that adds to this list, which every step and every end of a level empty.
Ptr<Listed>& doomed() { return ref<Ptr<Listed>>(old::kDoomed); }
zge::List& containers() { return ref<zge::List>(old::kContainers); }
Ptr<zge::TextureStore>& textures() { return ref<Ptr<zge::TextureStore>>(old::kTextureStore); }
void release_textures() {
    zge::TextureStore* const store = textures().get();
    if (!store) return;
    zge::destroy_texture_store(store);
    zge::engine_heap().release(store);
    textures() = {};
}
Effect& effect_of(HashEntry* e) { return *guest::ptr<Effect>(guest::to_guest(e) - offsetof(Effect, entry)); }
Definition& definition_of(HashEntry* e) { return *guest::ptr<Definition>(guest::to_guest(e) - offsetof(Definition, entry)); }
FunctionDefinition& function_of(HashEntry* e) { return *guest::ptr<FunctionDefinition>(guest::to_guest(e) - offsetof(FunctionDefinition, entry)); }
// visit(entry) for each one; the one behind is found first, so that visit may take the entry out of the table.
template <class Visit> void for_each_taken(const zge::HashTable* t, Visit visit) {
    for (HashEntry* e = zge::first(t), *next; e; e = next) {
        next = zge::following(t, e);
        visit(e);
    }
}
void forget_variable(Effect& e) {
    if (!e.reference) return;
    *e.reference = {};
    e.reference = {};
}
constexpr uint32_t kBuckets = 100, kFunctionBuckets = 20, kTextureBuckets = 20;
constexpr uint32_t kAtOnce = 1;                         // bit of the flags of effects
enum DefinitionSlot : uint32_t { Release = 0, MakeVertices = 8 };
enum ElementSlot : uint32_t { DropPictures = 22 };
} // namespace

struct Listed { zge::AnyPtr object; Ptr<Listed> next, previous; };

void destroy_listed(Ptr<Listed>* first) {
    for (Listed *l = first->get(), *next; l; l = next) {
        next = l->next.get();
        void* const object = l->object.get();
        if (l->previous) l->previous->next = l->next;
        if (l->next) l->next->previous = l->previous;
        if (l == first->get()) *first = l->next;
        l->next = {};
        l->previous = {};
        old::effect_heap->release(l);                   // only what lies in it
        if (object) port::virtual_call<void>(object, 0, 1u);
    }
}
void start_effects() {
    start_heap();
    textures() = {};
    ref<uint32_t>(old::kFlags) = 0;
    zge::create(&*old::definitions, kBuckets);
    zge::create(&*old::function_definitions, kFunctionBuckets);
    zge::create(&*old::effects, kBuckets);
    ref<zge::Quaternion>(old::kUnusedTurn) = {0, 0, 0, 1}; // nothing was found that reads it
    containers() = {};
    ref<float>(old::kSpeed) = 1.0f;
    ref<uint32_t>(old::kNoName) = zge::name_hash(0, "VFXTAG:NONE");
    ref<uint32_t>(old::kDefaultName) = zge::name_hash(0, "VFXTAG:Default");
}
void end_effects() {
    release_textures();
    zge::destroy(&*old::function_definitions);
    zge::destroy(&*old::definitions);
    end_heap();
}
void make_definition_vertices() {
    for_each_taken(&*old::definitions, [](HashEntry* e) { port::virtual_call<void>(&definition_of(e), MakeVertices); });
}
void set_effects_start_at_once(bool at_once) {
    uint32_t& flags = ref<uint32_t>(old::kFlags);
    flags = at_once ? flags | kAtOnce : flags & ~kAtOnce;
}
void release_effects() {
    release_textures();
    const zge::HashTable* const running = &*old::effects;
    for (HashEntry* e = zge::first(running); e; e = zge::following(running, e)) {
        forget_variable(effect_of(e));
        effect_of(e).users = 0;
    }
    for (HashEntry* e = zge::first(running); e; e = zge::following(running, e)) {
        Effect& effect = effect_of(e);
        if (!effect.root) continue;
        for (Part *part = effect.giver.first_child.get(), *next; part; part = next) {
            next = part->next.get();
            if (EffectElement* const element = part->element.get()) port::virtual_call<void>(element, DropPictures);
            visit_children(&part->place, old::kDropPicturesOfChild, nullptr);
        }
    }
    for_each_taken(running, [](HashEntry* e) { port::virtual_call<void>(&effect_of(e), Release, 1u); });
    destroy_listed(&doomed());
    for_each_taken(&*old::definitions, [](HashEntry* e) { definition_of(e).let_go(); });
    for_each_taken(&*old::function_definitions, [](HashEntry* e) {
        FunctionDefinition& f = function_of(e);
        if (!--f.users) port::virtual_call<void>(&f, Release, 1u);
    });
}
void update_effects(float seconds) {
    destroy_listed(&doomed());
    const zge::HashTable* const running = &*old::effects;
    for (HashEntry* e = zge::first(running); e; e = zge::following(running, e)) Effect::advance(&effect_of(e), seconds);
    // One that nobody uses lives one step longer.
    for_each_taken(running, [](HashEntry* e) {
        Effect& effect = effect_of(e);
        if (effect.users < 0) port::virtual_call<void>(&effect, Release, 1u);
        else if (!effect.users) --effect.users;
    });
}
zge::Texture* effect_texture(const char* path) {
    zge::TextureStore* store = textures().get();
    if (!store) {
        // Only a table's two words are asked for; destroy_texture_store() reads one more behind them, in what the heap rounded up.
        store = static_cast<zge::TextureStore*>(zge::engine_heap().allocate(16, sizeof(zge::HashTable)));
        if (store) zge::create(reinterpret_cast<zge::HashTable*>(store), kTextureBuckets);
        textures() = zge::ptr_to(store);
    }
    return zge::find_or_load_texture(path, store);
}
void set_effect_speed(float speed) { ref<float>(old::kSpeed) = speed; }
void switch_effects_of(guest::addr model, uint32_t on) {
    for (zge::Link *l = containers().first.get(), *next; l; l = next) {
        next = l->next.get();
        const Container& c = *guest::ptr<const Container>(guest::to_guest(l) - offsetof(Container, link));
        if (c.holder != model || !c.first_child) continue;
        // The first thing that hangs there is taken for an effect, also if it is a part of one.
        Effect* const e = guest::ptr<Effect>(c.first_child.value - offsetof(Effect, link));
        if (on) Effect::turn(e, on);
        else if (!e->root || e->root->flags & heroes::EffectPart::Lasts) Effect::turn(e, 0);
        else {
            forget_variable(*e);
            e->users = 0;
        }
    }
}
} // namespace xmn::effects
