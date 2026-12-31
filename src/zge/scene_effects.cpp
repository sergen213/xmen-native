#include "zge/scene_effects.h"
#include "zge/screen_filters.h"
#include "zge/frame.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/text.h"
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
Pool* running() { return ptr<Pool>(ref<addr>(original::kEffectPool)); }
Tree* kinds() { return ptr<Tree>(original::kEffectKinds); }
Link* first() { return running() ? running()->used.first.get() : nullptr; }
RunningEffect* effect_of(Link* l) { return reinterpret_cast<RunningEffect*>(static_cast<PoolLink*>(l) + 1); }
RunningEffect* find_running(uint32_t effect) {
    if (effect == kNoEffect) return nullptr;
    for (Link* l = running()->used.first.get(); l; l = l->next.get()) if (guest::to_guest(effect_of(l)) == effect) return effect_of(l);
    return nullptr;
}
} // namespace
void register_effect_kind(const char* name, bool updated, bool drawn, const addr (&f)[5]) {
    const port::Temporary<EffectKind> k;
    std::memset(static_cast<void*>(&*k), 0, sizeof *k);
    k->one = 1;
    k->updated = updated;
    k->drawn = drawn;
    k->create = {f[0]};
    k->update = {f[1]};
    k->draw = {f[2]};
    k->remove = {f[3]};
    k->change = {f[4]};
    zge::register_effect(name, &*k);
}
void start_lens_flares() { register_effect_kind("LensFlare", false, true, original::kLensFlare); }
void start_sun_glare() { register_effect_kind("SunGlare", false, true, original::kSunGlare); }
void start_sea() { register_effect_kind("Ocean", true, false, original::kSea); }

int start_scene_effects() {
    if (ref<uint32_t>(original::kEffectsOn) == 1) return 0;
    ref<uint32_t>(original::kEffectsOn) = 1;
    ref<Ptr<Pool>>(original::kEffectPool) = ptr_to(create_pool(sizeof(RunningEffect), 64, 0, 0, 0));
    create(kinds(), original::kKeyLess, 0);
    const char* const file = ptr<char>(original::kEffectSource);
    ref<Ptr<FrameCall>>(original::kEffectCalls) = ptr_to(add_to(frame_list(FrameList::Scene), 24, original::kUpdateEffects, nullptr, file, 226));
    ref<Ptr<FrameCall>>(original::kEffectCalls + 4) = ptr_to(add_to(frame_list(FrameList::Effects), 63, original::kDrawEffects, nullptr, file, 227));
    start_screen_effects();
    start_lens_flares();
    start_sun_glare();
    start_sea();
    return 1;
}
int end_scene_effects() {
    if (!ref<uint32_t>(original::kEffectsOn)) return 0;
    ref<uint32_t>(original::kEffectsOn) = 0;
    while (Link* const l = first()) remove_effect(guest::to_guest(effect_of(l)));
    if (kinds()->root.value != original::kTreeEnd) {
        clear(kinds(), {original::kDeleteEffectKind}, nullptr);
        kinds()->repeats = 0;
    }
    remove_frame_call(ref<Ptr<FrameCall>>(original::kEffectCalls).get());
    remove_frame_call(ref<Ptr<FrameCall>>(original::kEffectCalls + 4).get());
    destroy(running());
    return 1;
}
int delete_effect_kind(EffectKind* k, void*) {
    if (k->count) return 0;
    if (k->end) k->end(k);
    engine_heap().release(k);
    return 1;
}
uint32_t register_effect(const char* name, const EffectKind* from) {
    const uint32_t key = name_hash(0, name);
    if (find(*kinds(), key)) return 0;
    auto* const k = static_cast<EffectKind*>(engine_heap().allocate(16, sizeof(EffectKind)));
    std::memcpy(static_cast<void*>(k), from, sizeof *k);
    k->count = 0;
    k->unknown_1c = 0;
    k->key = key;
    insert(kinds(), k);
    if (k->start) k->start(k);
    return key;
}
uint32_t create_effect(uint32_t name, uint32_t argument) {
    auto* const k = find<EffectKind>(*kinds(), name);
    if (!k) return kNoEffect;
    auto* const e = static_cast<RunningEffect*>(take(running()));
    e->flags = (e->flags & ~7u) | (k->updated ? uint32_t(RunningEffect::Updated) : 0u) | (k->drawn ? uint32_t(RunningEffect::Drawn) : 0u);
    e->unknown_08 = 0;
    e->kind = ptr_to(k);
    if (k->create && !k->create(e, argument)) {
        give_back(running(), e);
        return kNoEffect;
    }
    k->count = (k->count + 1) & 0x3ff;
    return k->one ? guest::to_guest(e) : 0;
}
void change_effect(uint32_t effect, uint32_t argument) {
    if (RunningEffect* const e = find_running(effect); e && e->kind->change) e->kind->change(e, argument);
}
void remove_effect(uint32_t effect) {
    RunningEffect* const e = find_running(effect);
    if (!e) return;
    if (e->kind->remove) e->kind->remove(e);
    e->kind->count = (e->kind->count - 1) & 0x3ff;
    if (!ref<uint32_t>(original::kEffectsUpdated)) give_back(running(), e);
    else if (!e->kind->one) {                           // and the others stay in the list for ever
        ref<uint32_t>(original::kEffectsRemoved) = 1;
        e->flags |= RunningEffect::Removed;
    }
}
int update_scene_effects(void*) {
    ref<uint32_t>(original::kEffectsRemoved) = 0;
    ref<uint32_t>(original::kEffectsUpdated) = 1;
    for (Link* l = first(); l; l = l->next.get()) {
        RunningEffect* const e = effect_of(l);
        if (e->flags & RunningEffect::Updated && e->kind->update) e->kind->update(e);
    }
    ref<uint32_t>(original::kEffectsUpdated) = 0;
    if (!ref<uint32_t>(original::kEffectsRemoved)) return 1;
    for (Link* l = first(); l;) {
        if (!(effect_of(l)->flags & RunningEffect::Removed)) { l = l->next.get(); continue; }
        give_back(running(), effect_of(l));
        l = first();
    }
    return 1;
}
int draw_scene_effects(void*) {
    for (Link* l = first(); l; l = l->next.get()) {
        RunningEffect* const e = effect_of(l);
        if (e->flags & RunningEffect::Drawn && e->kind->draw) e->kind->draw(e);
    }
    return 1;
}
} // namespace xmn::zge
