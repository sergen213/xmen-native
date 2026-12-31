#include "zge/emitter.h"
#include "world/sound_events.h"
#include "world/sound_slot.h"
#include "world/button.h"
#include "world/level_things.h"
#include "world/original.h"
#include "zge/components.h"
#include "zge/original.h"
#include "zge/text.h"

namespace xmn::world {
using zge::name_hash;
namespace {
namespace old = original;
Button* of_use(addr p) { return guest::ptr<Button>(p - offsetof(Button, use_interface)); }
Button* of_blip(addr p) { return guest::ptr<Button>(p - offsetof(Button, blip)); }
addr own_properties(Button* b) { return b->call<addr>(11); }
void set_tables(Button* b) {
    b->table = old::kButtonTable;
    b->damage_interface = old::kButtonDamageTable;
    b->inner_table = old::kButtonInnerTable;
    b->watcher = old::kButtonWatcherTable;
    b->use_interface = old::kButtonUseTable;
    b->blip.table = old::kButtonBlipTable;
}
void show_effect(Button* b, uint32_t at, const char* end) {
    uint32_t name = zge::whole_property(own_properties(b), 4, at);
    if (!name) name = name_hash(guest::ref<uint32_t>(guest::to_guest(b) + 0xc), end);
    if (name) start_effect_on(name, 1, b->model());
}
template <class F> void for_listeners(Button* b, F f) { for (int32_t i = 0; i < b->listeners.count; ++i) f(guest::ptr(b->listeners.items.get()[i])); }
int32_t index_of(const Button* b, addr listener) {
    for (int32_t i = 0; i < b->listeners.count; ++i) if (b->listeners.items.get()[i] == listener) return i;
    return -1;
}
constexpr uint32_t kUnowned = 0x80000000, kRoomMask = 0x3fffffff; // of the array
}
Button* Button::construct(Button* b, const char* name, const void* source) {
    constexpr uint32_t kPoints = 0xed4d0c4;                // type of the places in the level
    Target::construct(b, name, source);
    b->use_interface = old::kNoButtonUseTable;
    b->blip.table = old::kNoBlipTable;
    b->blip.is_visible = 1;
    port::Temporary<addr> mark;
    *mark = guest::to_guest(&b->blip);
    add_radar_mark(old::radar(), &*mark);
    set_tables(b);
    b->listeners = {{}, 0, kUnowned};
    const uint32_t point = zge::whole_property(guest::to_guest(b->entity()->unknown_11()), 4, 0x18);
    b->point = {point ? guest::to_guest(zge::find_place(kPoints, point, 0)) : 0};
    return b;
}
Button* Button::create(const char* name, const void* source) { return construct(guest::ptr<Button>(old::allocate(sizeof(Button))), name, source); }
void Button::destruct(Button* b) {
    set_tables(b);
    if (!(b->listeners.room & kUnowned)) old::release_physics_block(b->listeners.items.value, (b->listeners.room & kRoomMask) * 4, 0x14);
    b->blip.table = old::kNoBlipTable;
    port::Temporary<addr> mark;
    *mark = guest::to_guest(&b->blip);
    remove_radar_mark(old::radar(), &*mark);
    b->use_interface = old::kNoButtonUseTable;
    Target::destruct(b);
}
Button* Button::destroy(Button* b, uint32_t with_memory) {
    destruct(b);
    if (with_memory & 1) zge::operator_delete(b);
    return b;
}
int Button::message(Button* b, uint32_t name, void* data) {
    constexpr uint32_t kUpdate = 0, kIgnored = 0x17b87a9;
    if (name == kUpdate) b->call<void>(Update, *static_cast<const float*>(data));
    else if (name != kIgnored) return Target::message(b, name, data);
    return 1;
}
void Button::add_listener(Button* b, addr listener) {
    if (index_of(b, listener) >= 0) return;
    if (uint32_t(b->listeners.count) == (b->listeners.room & kRoomMask)) old::grow_array(&b->listeners, 4);
    b->listeners.items.get()[b->listeners.count++] = listener;
}
void Button::remove_listener(Button* b, addr listener) {
    const int32_t i = index_of(b, listener);
    if (i < 0) return;
    --b->listeners.count;
    b->listeners.items.get()[i] = b->listeners.items.get()[b->listeners.count];
}
uint8_t Button::kind(addr p, uint32_t) { return zge::flag_property(own_properties(of_use(p)), 2, 8); }
uint32_t Button::animation(addr p, uint32_t) { return zge::whole_property(own_properties(of_use(p)), 4, 0x1c); }
void Button::begin(addr p) {
    Button* const b = of_use(p);
    for_listeners(b, [b](void* l) { port::virtual_call<void>(l, 1, b); });
    show_effect(b, 0xc, "_begin");
    port::virtual_call<void>(&b->use_interface, 1, 2);
}
void Button::finish(addr p) {
    Button* const b = of_use(p);
    for_listeners(b, [b](void* l) { port::virtual_call<void>(l, 3, b); });
    show_effect(b, 0x14, "_finish");
}
bool Button::stand_at(addr p, float* to) {
    const Point* const point = of_use(p)->point.get();
    if (point) to[0] = point->place[0], to[1] = point->place[1], to[2] = point->place[2];
    return point;
}
bool Button::stand_like(addr p, float* to) {
    const Point* const point = of_use(p)->point.get();
    if (point) for (uint32_t i = 0; i < 4; ++i) to[i] = point->turn[i];
    return point;
}
void Button::cancel(addr use_interface) {
    Button* const b = guest::ptr<Button>(use_interface - offsetof(Button, use_interface));
    for (int32_t i = 0; i < b->listeners.count; ++i) port::virtual_call<void>(guest::ptr(b->listeners.items.get()[i]), 2, b);
    uint32_t name = zge::whole_property(b->call<addr>(Target::Properties), 4, 0x10);
    if (!name) name = name_hash(guest::ref<uint32_t>(guest::to_guest(b) + 0xc), text::kCancelSuffix);
    if (!name) return;
    const addr definition = old::find_effect(name);
    if (!definition) return;
    const addr memory = old::effect_memory(0xb0);
    const addr effect = memory ? old::construct_effect(memory, definition, 1) : 0;
    guest::ref<uint32_t>(effect + 0x3c) = 0;
    guest::ref<uint32_t>(effect + 0x94) = b->model();
    port::virtual_call<void>(guest::ptr(effect), 3, 0);
}
void Button::radar_place(addr p, float* to) {
    if (const Vec* const place = of_blip(p)->call<const Vec*>(13)) to[0] = place->x, to[1] = place->y, to[2] = place->z;
}
uint32_t Button::is_on_radar(addr p) {
    Button* const b = of_blip(p);
    return b->is_enabled && zge::has_property(own_properties(b), 1, 0xb);
}
uint32_t Button::radar_kind(addr p) { return zge::flag_property(own_properties(of_blip(p)), 2, 8) == 3 ? 4 : 3; }

// ---- emitters
void start_attached(AttachedSound* s, const uint32_t* sound, const Vec* where, uint32_t a, uint32_t voice, uint32_t b, uint32_t c) {
    constexpr uint32_t kKind = 7, kNoSound = 1;
    if ((uint8_t(sound[1]) & kKind) == kNoSound) return;
    const addr self = guest::to_guest(&s->next);
    if (s->to && (!s->next || !s->previous || s->next == self || s->previous == self)) {
        struct Ring { addr next, previous; };
        Ring& all = guest::ref<Ring>(old::kPlayingAttachedSounds);
        s->previous = guest::to_guest(&all);
        s->next = all.next;
        guest::ref<Ring>(all.next).previous = self;
        all.next = self;
    }
    xmn::world::NamedSound::assign(guest::ptr<world::NamedSound>(guest::to_guest(s->sound)), reinterpret_cast<const world::NamedSound*>(sound));
    old::play_in_slot(guest::to_guest(&s->slot), guest::to_guest(s->sound), where, a, voice, int(b), int(c), -1);
}
namespace {
void leave_ring(AttachedSound& s) {
    struct Ring { addr next, previous; };
    const addr self = guest::to_guest(&s.next);
    if (!s.next || !s.previous || s.next == self || s.previous == self) return;
    guest::ref<Ring>(s.next).previous = s.previous;
    guest::ref<Ring>(s.previous).next = s.next;
    s.next = s.previous = self;
}
// Sounds that a level gives an emitter: two that go on, then those of its start and of its end.
const uint32_t* sound_at(const Emitter* e, uint32_t at) { return guest::ptr<const uint32_t>(e->sound.sound + at); }
enum : uint8_t { Runs = 1 };                               // of the body
}
void Emitter::start_sounds(Emitter* e) {
    if (!e->sound.sound) return;
    const Vec* const where = port::virtual_call<const Vec*>(e, 13);
    for (AttachedSound& s : e->sources) xmn::world::AttachedSource::attach(reinterpret_cast<world::AttachedSource*>(&s), reinterpret_cast<world::Entity*>(e));
    start_attached(&e->sources[0], sound_at(e, 4), where, 0, 0, 0, 0);
    start_attached(&e->sources[1], sound_at(e, 0xc), where, 0, 0, 0, 0);
    old::play_sound(sound_at(e, 0x14), where, 0, 0, 1);
    e->is_heard |= 1;
}
void Emitter::stop_sounds(Emitter* e) {
    if (!e->sound.sound || !(e->is_heard & 1)) return;
    const Vec* const where = port::virtual_call<const Vec*>(e, 13);
    for (AttachedSound& s : e->sources) {
        leave_ring(s);
        xmn::world::VoiceSlot::stop(guest::ptr<world::VoiceSlot>(guest::to_guest(&s.slot)));
    }
    for (const uint32_t at : {0x1c, 0x24}) old::play_sound(sound_at(e, at), where, 0, 0, 1);
    e->is_heard &= 0xfe;
}
Emitter* Emitter::construct(Emitter* e, const char* name, zge::Emitter* body) {
    e->entity()->create();
    e->table = old::kGameEntityTable;
    xmn::world::VoiceSlot::construct(guest::ptr<world::VoiceSlot>(guest::to_guest(&e->sound.first)));
    xmn::world::VoiceSlot::construct(guest::ptr<world::VoiceSlot>(guest::to_guest(&e->sound.second)));
    e->sound.flags &= 0xfe;
    e->sound.sound = 0;
    e->table = old::kEmitterTable;
    for (AttachedSound& s : e->sources) xmn::world::AttachedSource::construct(reinterpret_cast<world::AttachedSource*>(&s));
    e->entity()->set_name(name);
    e->entity()->set_emitter(body);
    e->entity()->get_scene_object()->type = {old::kEmitterSceneType};
    const bool runs = zge::flag_property(guest::to_guest(e->entity()->unknown_11()), 2, 0) != 0;
    uint8_t& flags = e->entity()->emitter()->flags;
    flags = uint8_t((flags & ~Runs) | (runs ? Runs : 0));
    e->is_heard &= 0xfe;
    return e;
}
Emitter* Emitter::create(const char* name, const zge::EntitySource* source) {
    void* const memory = zge::take(old::emitter_pool().get());
    return memory ? construct(static_cast<Emitter*>(memory), name, source->emitter.get()) : nullptr;
}
Emitter* Emitter::destroy(Emitter* e, uint32_t with_memory) {
    e->table = old::kEmitterTable;
    stop_sounds(e);
    xmn::world::AttachedSource::destruct(reinterpret_cast<world::AttachedSource*>(&e->sources[1]));
    xmn::world::AttachedSource::destruct(reinterpret_cast<world::AttachedSource*>(&e->sources[0]));
    xmn::world::VoiceSlot::destruct(guest::ptr<world::VoiceSlot>(guest::to_guest(&e->sound.second)));
    xmn::world::VoiceSlot::destruct(guest::ptr<world::VoiceSlot>(guest::to_guest(&e->sound.first)));
    e->table = old::kGameEntityTable;
    e->entity()->destroy();
    if (with_memory & 1) zge::give_back(old::emitter_pool().get(), e);
    return e;
}
int Emitter::activate(Emitter* e) {
    xmn::world::give_sounds_of_emitter(reinterpret_cast<world::Entity*>(e), 0);
    if (!(e->sound.flags & 1)) start_sounds(e);
    return 1;
}
const zge::Vector* Emitter::place(Emitter* e) { return reinterpret_cast<const zge::Vector*>(guest::to_guest(e->entity()->emitter()) ? guest::ptr(guest::to_guest(e->entity()->emitter()) + 0x50) : nullptr); }
int Emitter::message(Emitter* e, uint32_t name, uint32_t value) {
    constexpr uint32_t kSetState = 0x7caa599;
    const auto body = [e] { return e->entity()->emitter(); };
    switch (name) {
    case name_hash(0, "Enable"):
        start_sounds(e);
        body()->flags |= Runs;
        return 1;
    case name_hash(0, "RESET"):
        zge::restart_emitter_time(guest::ptr<zge::Emitter>(guest::to_guest(body())), 1);
        body()->flags |= Runs;
        return 1;
    case name_hash(0, "STOP"):
        body()->flags &= uint8_t(~Runs);
        xmn::zge::show_kind(guest::ptr<zge::EmitterKind>(body()->settings.value), 0);
        return 1;
    case kSetState:
        if (value == 1 || value == 3) body()->flags |= Runs;
        else if (value == 2 || value == 4) body()->flags &= uint8_t(~Runs);
        return 1;
    case name_hash(0, "Disable"):
        body()->flags &= uint8_t(~Runs);
        stop_sounds(e);
        return 1;
    case name_hash(0, "ActivateSound"): start_sounds(e); return 1;
    case name_hash(0, "DeactivateSound"): stop_sounds(e); return 1;
    default: return 0;
    }
}
namespace {
uint32_t* own_type() { return guest::ptr<uint32_t>(old::kEmitterSceneType); }
const uint32_t* usual_type() { return guest::ptr<const uint32_t>(old::kUsualEmitterSceneType); }
}
void create_emitter_pool() {
    if (old::emitter_pool()) return;
    for (uint32_t i = 0; i < sizeof(zge::SceneType) / 4; ++i) own_type()[i] = usual_type()[i];
    own_type()[0] = old::kEmitterRemoved;
    old::emitter_pool() = to_ptr(zge::create_pool(sizeof(Emitter), 0x10, 0, 0, 0));
}
void destroy_emitter_pool() {
    if (!old::emitter_pool()) return;
    zge::destroy(old::emitter_pool().get());
    old::emitter_pool() = {};
}
void delete_emitter(Emitter* e) {
    own_type()[0] = usual_type()[0];
    if (e) port::virtual_call<void>(e, 7, 1);
    own_type()[0] = old::kEmitterRemoved;
}
int emitter_removed(zge::SceneObject* object) {
    Emitter* const e = old::cast<Emitter>(zge::entity_of(object), old::kEmitterType);
    const addr registry = old::registry_of_game();
    old::forget_component(registry, e);
    old::leave_hub(registry + 0x34, e);
    guest::ptr<zge::ComponentRegistry>(registry)->cancel_end(reinterpret_cast<zge::Component*>(e));
    delete_emitter(e);
    return 0;
}
} // namespace xmn::world
