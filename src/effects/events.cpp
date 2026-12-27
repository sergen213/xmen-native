#include "effects/events.h"
#include "effects/original.h"

namespace xmn::effects {
namespace old = original;
namespace {
struct Effect : EffectOfElement {
    uint32_t unknown_120;
    Ptr<addr> keeper;                                      // 124: variable of the one who started it
};
static_assert(offsetof(Effect, keeper) == 0x124);
template <class Event> Event* begin_reading(addr track, zge::XmlDocument* xml) {
    uint32_t name;
    zge::read_name(xml, "event", 0, &name, nullptr);
    const port::Temporary<float> frame;
    zge::read_range(xml, "frame", 0, &*frame, nullptr);
    return Event::construct(static_cast<Event*>(guest::ref<zge::ClassPool>(Event::kPool).take()), track, *frame, name);
}
Effect* find_effect(addr scene, uint32_t name, bool asks_scene) {
    if (!guest::ref<uint32_t>(scene + 0x24)) return nullptr;
    EffectOfElement* const own = asks_scene ? port::virtual_call<EffectOfElement*>(guest::ptr<void>(scene), 4, name) : nullptr;
    return static_cast<Effect*>(own ? own : old::effect_of_name(name));
}
}
EnableEffectEvent* EnableEffectEvent::construct(EnableEffectEvent* e, addr track, float frame, uint32_t name) { e->prepare(track, frame, name, kTable); return e; }
KillEffectEvent* KillEffectEvent::construct(KillEffectEvent* e, addr track, float frame, uint32_t name) { e->prepare(track, frame, name, kTable); return e; }
EffectMemoryEvent* EffectMemoryEvent::construct(EffectMemoryEvent* e, addr track, float frame, uint32_t name) { e->prepare(track, frame, name, kTable); return e; }

EnableEffectEvent* EnableEffectEvent::read(addr track, zge::XmlDocument* xml) {
    auto* const e = begin_reading<EnableEffectEvent>(track, xml);
    zge::read_name(xml, "instance", 0, &e->effect, nullptr);
    zge::read_name(xml, "node", 0, &e->unknown_28, nullptr);
    zge::read_byte(xml, "enable", 0, &e->is_on);
    zge::read_byte(xml, "UseDirRef", 0, &e->asks_scene);
    return e;
}
void EnableEffectEvent::fire(EnableEffectEvent* e, addr scene) {
    if (Effect* const effect = find_effect(scene, e->effect, e->asks_scene)) old::turn_effect(effect, e->is_on);
}
KillEffectEvent* KillEffectEvent::read(addr track, zge::XmlDocument* xml) {
    auto* const e = begin_reading<KillEffectEvent>(track, xml);
    zge::read_name(xml, "instance", 0, &e->effect, nullptr);
    zge::read_byte(xml, "soft", 1, &e->fades);
    zge::read_byte(xml, "UseDirRef", 0, &e->asks_scene);
    return e;
}
void KillEffectEvent::fire(KillEffectEvent* e, addr scene) {
    Effect* const effect = find_effect(scene, e->effect, e->asks_scene);
    if (!effect) return;
    if (e->fades) return old::stop_effect(effect);
    if (effect->keeper) {
        *effect->keeper = 0;
        effect->keeper = {};
    }
    effect->users = 0;
}
EffectMemoryEvent* EffectMemoryEvent::read(addr track, zge::XmlDocument* xml) {
    auto* const e = begin_reading<EffectMemoryEvent>(track, xml);
    zge::read_number(xml, "primexHeapSize", 0x190000, &e->draw_bytes);
    zge::read_number(xml, "vfxHeapSize", 0xbb800, &e->effect_bytes);
    zge::set_draw_heap_size(uint32_t(e->draw_bytes));
    old::set_effect_heap_size(uint32_t(e->effect_bytes));
    return e;
}
} // namespace xmn::effects
