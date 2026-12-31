#include "world/sound_slot.h"
#include "world/sound_ears.h"
#include "world/button.h"
#include "world/level_things.h"
#include "world/original.h"
#include "zge/entity.h"
#include "zge/original.h"
#include "zge/text.h"
#include <cfloat>
#include <cstring>

namespace xmn::world {
using zge::name_hash;
namespace {
namespace old = original;
const Vec* place_of(void* who) { return port::virtual_call<const Vec*>(who, 13); }
void begin(PointSound* s) { start_attached(reinterpret_cast<AttachedSound*>(&s->source), s->sound, place_of(s), 0, 0, s->flags & PointSound::Flag1, 0); }
}
PointSound* PointSound::construct(PointSound* s, const char* name, const void* source) {
    old::construct_entity(s, name, source);
    s->table = old::kPointSoundTable;
    xmn::world::NamedSound::construct(guest::ptr<world::NamedSound>(guest::to_guest(s->sound)), 0);
    xmn::world::AttachedSource::construct(reinterpret_cast<world::AttachedSource*>(&s->source));
    s->flags &= 0xfc;
    s->strength = 1;
    s->nearest = s->farthest = FLT_MAX;
    zge::Entity* const e = reinterpret_cast<zge::Entity*>(s);
    old::name_sound(s->sound, zge::whole_property(guest::to_guest(e->unknown_11()), 4, 0x20), 1, 1);
    xmn::world::AttachedSource::attach(reinterpret_cast<world::AttachedSource*>(&s->source), reinterpret_cast<world::Entity*>(s));
    if (zge::has_property(guest::to_guest(e->unknown_11()), 1, 0x120)) start(s, 0);
    return s;
}
PointSound* PointSound::create(const char* name, const void* source) { return construct(guest::ptr<PointSound>(old::allocate(sizeof(PointSound))), name, source); }
PointSound* PointSound::destroy(PointSound* s, uint32_t with_memory) {
    s->table = old::kPointSoundTable;
    xmn::world::AttachedSource::destruct(reinterpret_cast<world::AttachedSource*>(&s->source));
    xmn::world::NamedSound::destruct(guest::ptr<world::NamedSound>(guest::to_guest(s->sound)));
    s->table = old::kGameEntityTable;
    old::destruct_entity(s);
    if (with_memory & 1) zge::operator_delete(s);
    return s;
}
void PointSound::start(PointSound* s, uint32_t flag) {
    s->flags = uint8_t((s->flags & ~Flag1) | (flag & Flag1) | Wanted);
    begin(s);
}
int PointSound::message(PointSound* s, uint32_t name, void*) {
    switch (name) {
    case name_hash(0, "Entity"): return 1;
    case name_hash(0, "Enable"): start(s, 0); return 1;
    case name_hash(0, "Disable"): stop_point_sound(guest::to_guest(s)); return 1;
    case 0: break;
    default: return 0;
    }
    const Vec* const where = place_of(s->source.to ? static_cast<void*>(s->source.to.get()) : s);
    port::Temporary<float> distance;
    if (old::sound_is_ready(s->sound) && s->nearest != FLT_MAX)
        if (const Ears* const listener = nearest_ears(where, &*distance)) {
            const Vec& place = *old::place_of_listener(listener->number);
            if (*distance < s->farthest) {
                if (!(s->flags & Wanted) && !(about_length(about_length(place.x, place.y), place.z) < s->nearest)) start(s, s->flags & Flag1);
            } else if (s->source.slot.flags & 1) stop_point_sound(guest::to_guest(s));
        }
    if (!s->source.to) old::move_speech(guest::to_guest(&s->source.slot), where, 0, 0);
    if (s->source.slot.flags & 1) xmn::world::VoiceSlot::set_volume(guest::ptr<world::VoiceSlot>(guest::to_guest(&s->source.slot)), s->strength);
    return 1;
}

// ---- states of what flies by itself
void StateMachine::clear(StateMachine* m) {
    std::memset(m->states, 0, sizeof m->states);
    std::memset(m->times, 0, sizeof m->times);
}
StateMachine* StateMachine::construct(StateMachine* m, StateMachine* owner) {
    *m = {old::kStateMachineTable, to_ptr(owner), {}, {}};
    return m;
}
void StateMachine::destruct(StateMachine* m) { m->table = old::kStateMachineTable; }
void StateMachine::change(StateMachine* m, uint32_t level, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t f) {
    enum Slot : uint32_t { Enters, Steps, Leaves };
    const auto tell = [&](uint32_t slot) { if (port::virtual_call<int>(m, slot) == AskOwner) port::virtual_call<int>(m->owner.get(), slot); };
    tell(Leaves);
    const uint32_t states[] = {a, b, c, d, e, f};
    for (uint32_t i = level; i < 6; ++i) m->states[i] = states[i - level], m->times[i] = 0;
    tell(Enters);
}
void StateMachine::update(StateMachine* m, float dt) {
    constexpr int kMostChanges = 1000;
    for (float& t : m->times) t = dt + x87(t);
    for (int i = 0; i < kMostChanges; ++i) {
        int answer = port::virtual_call<int>(m, 1, dt);
        if (answer == AskOwner) answer = port::virtual_call<int>(m->owner.get(), 1, dt);
        if (answer == Ready) return;
    }
}
} // namespace xmn::world
