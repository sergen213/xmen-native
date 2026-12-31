#include "sounds/voices.h"
#include "world/sound_events.h"
#include "world/anim_object.h"
#include "world/level_things.h"
#include "world/music.h"
#include "world/sound_files.h"
#include "world/trigger.h"
#include "zge/text.h"
#include <cstring>

namespace xmn::world {
namespace {
namespace old = original;
enum Slot : uint32_t { Message = 8, PlaceOf = 13 };
template <class Event> Event* new_event() { return static_cast<Event*>(take(guest::ref<Pool>(Event::kPool))); }
NamedSound& named(SoundName& s) { return reinterpret_cast<NamedSound&>(s); }
uint32_t name_in(zge::XmlDocument* xml, const char* key) { return read_sound_name(xml, key, 0, nullptr, nullptr); }
float frame_in(zge::XmlDocument* xml) { return read_sound_number(xml, "frame", 0, nullptr); }
bool range_in(zge::XmlDocument* xml, const char* key, float* to) { return zge::read_range(xml, key, *to, to, nullptr); }
void append(zge::Link& list, zge::Link& l) {
    l = {to_ptr(&list), list.previous};
    list.previous->next = to_ptr(&l);
    list.previous = to_ptr(&l);
}
void leave(zge::Link& l) {
    l.next->previous = l.previous;
    l.previous->next = l.next;
    l = {};
}
void construct_names(SoundSet* s) { for (SoundName* n : {&s->goes_on, &s->goes_on_too, &s->starts, &s->ends, &s->ends_too}) NamedSound::construct(&named(*n), 0); }
void destruct_names(SoundSet* s) { for (SoundName* n : {&s->ends_too, &s->ends, &s->starts, &s->goes_on_too, &s->goes_on}) NamedSound::destruct(&named(*n)); }
void construct_collisions(CollisionSounds* c) {
    constexpr float kGate = 0.2f, kSpeed = 0.00100000005f;
    c->table = old::kCollisionSoundsTable;
    NamedSound::construct(&named(c->sound), 0);
    c->gate_time = kGate;
    c->silent_speed = c->loud_speed = kSpeed;
}
void* place_of(void* entity) { return port::virtual_call<void*>(entity, PlaceOf); }
const Vec* voice_place_of(void* anim, uint32_t part) { return old::voice_place(anim, part); }
void switch_loops(LoopPlayer* p, const SoundSet* set, const SoundSwitchEvent* e, const void* place, uint8_t with_ends) {
    LoopPlayer::update(p, set, e->flags & SoundSwitchEvent::On, static_cast<const Vec*>(place), nullptr, e->flags >> 2 & 1, with_ends, nullptr, nullptr, nullptr, 0, 1, 0);
}
template <class Set, class Inherit> void hand_over(addr& to, Set* mine, Inherit inherit) {
    if (to) inherit(mine, guest::ptr<const Set>(to));
    to = guest::to_guest(mine);
}
addr& word(void* object, uint32_t offset) { return guest::ref<addr>(guest::to_guest(object) + offset); }
uint32_t name_of(void* entity) { return word(entity, 0xc); }
constexpr uint32_t kPart = 0x28, kCollisions = 0x74;       // in things of a level
}
// ---- lists
void create_event_sounds() { for (zge::Link* l : {&old::switches_for_all(), &old::switches(), &old::switches_without_target()}) l->next = l->previous = to_ptr(l); }
SoundSwitchEvent* find_switch(const zge::Link* list, uint32_t target) {
    for (const zge::Link* l = list->next.get(); l != list; l = l->next.get())
        if (auto* const e = guest::ptr<SoundSwitchEvent>(guest::to_guest(l) - offsetof(SoundSwitchEvent, link)); e->target == target) return e;
    return nullptr;
}
SoundSwitchEvent* SoundSwitchEvent::construct(SoundSwitchEvent* e, addr track, float frame, uint32_t name) {
    e->prepare(track, frame, name, old::kSoundSwitchTable);
    e->flags &= uint8_t(~(On | EvenIfSame | ForAll));
    e->target = 0;
    append(old::switches_without_target(), e->link);
    return e;
}
void SoundSwitchEvent::destruct(SoundSwitchEvent* e) {
    leave(e->link);
    e->table = old::kSceneEventTable;
}
void SoundSwitchEvent::set_target(SoundSwitchEvent* e, uint32_t target, uint8_t for_all) {
    leave(e->link);
    append(!target ? old::switches_without_target() : for_all ? old::switches_for_all() : old::switches(), e->link);
    e->flags = uint8_t((e->flags & ~ForAll) | (for_all & 1 ? ForAll : 0));
    e->target = target;
}
uint8_t SoundSwitchEvent::read_switch(SoundSwitchEvent* e, zge::XmlDocument* xml) {
    zge::TemporaryString text("");
    uint32_t target = 0;
    for (const char* key : {"obj", "object", "animObj"}) {
        target = read_sound_name(xml, key, 0, &*text, nullptr);
        if (target) break;
    }
    bool for_all = false;
    if (text->length) for (const char* def : {"Def", "def", "DEF"}) for_all |= std::strstr(text->text.get(), def) != nullptr;
    zge::TemporaryString enable;
    xml->attribute(&*enable, "enable");
    if (!enable->length) e->flags &= uint8_t(~Switches);
    else e->flags = uint8_t((e->flags & ~On) | (enable->text.get()[0] != '0' ? On : 0) | Switches);
    e->flags = uint8_t((e->flags & ~EvenIfSame) | (read_sound_flag(xml, "retrigger", 0, nullptr) & 1 ? EvenIfSame : 0));
    set_target(e, target, for_all);
    return 1;
}

// ---- finding what it is for
static int give_if(SoundSwitchEvent* e, Entity* entity, uint32_t kind, bool also = false) {
    if (!e) e = guest::ptr<SoundSwitchEvent>(old::switch_for_kind(kind));
    return e && (e->target == kind || (also && e->target == name_of(entity))) ? e->give_to(entity) : 0;
}
int give_sounds_of_figure(Entity* entity, SoundSwitchEvent* e) {
    const addr object = old::figure_of(entity);
    return object ? give_if(e, entity, guest::ref<uint32_t>(guest::ref<addr>(object + 0xc) + 0x54)) : 0;
}
int give_sounds_of_emitter(Entity* entity, SoundSwitchEvent* e) {
    const addr emitter = old::emitter_of(entity);
    if (!emitter) return 0;
    const addr kind = guest::ref<addr>(emitter + 0x90);
    const uint32_t name = old::name_of_emitter_kind(kind);
    if (!e) e = guest::ptr<SoundSwitchEvent>(old::switch_for_kind(name));
    return e && kind && (e->target == name || e->target == name_of(entity)) ? e->give_to(entity) : 0;
}
int give_sounds_of_light(Entity* entity, SoundSwitchEvent* e) {
    const addr light = old::light_of(entity);
    return light ? give_if(e, entity, guest::ref<uint32_t>(light + 0x18)) : 0;
}
int give_sounds_of_kind(Entity* entity, SoundVisit* v) {
    SoundSwitchEvent* const e = v->event.get();
    v->found |= uint32_t(give_sounds_of_figure(entity, e) || give_sounds_of_emitter(entity, e) || give_sounds_of_light(entity, e));
    return 1;
}
void SoundSwitchEvent::fire(SoundSwitchEvent* e, addr scene) {
    if (e->flags & ForAll) {
        Local<SoundVisit> visit;
        *visit = {to_ptr(e), e->target, 0};
        old::visit_all_components(old::named_objects(), old::kGiveSoundsOfKind, &*visit);
        return;
    }
    void* const entity = scene ? guest::ptr(old::object_of_scene(scene, e, e->target)) : find_thing(e->target);
    if (entity) e->give_to(entity);
}

// ---- things with a figure
AnimObjSoundEvent* AnimObjSoundEvent::construct(AnimObjSoundEvent* e, addr track, float frame, uint32_t name, const char*) {
    SoundSwitchEvent::construct(e, track, frame, name);
    construct_names(&e->set);
    e->table = old::kAnimObjSoundTable, e->set.table = old::kAnimObjSetSoundTable;
    e->part = 0;
    return e;
}
void AnimObjSoundEvent::destruct(AnimObjSoundEvent* e) {
    e->set.table = old::kSoundSetTable;
    destruct_names(&e->set);
    SoundSwitchEvent::destruct(e);
}
void AnimObjSoundEvent::give(AnimObjSoundEvent* e, SoundPart* part, void* entity) {
    if (part->set) SoundSet::inherit(&e->set, part->set.get());
    part->set = to_ptr(&e->set);
    auto* const player = reinterpret_cast<LoopPlayer*>(part);
    if (void* const emitter = old::cast<void>(entity, old::kEmitterType)) {
        if (e->flags & On && e->flags & Switches) old::start_emitter_sounds(emitter);
    } else if (void* const anim = old::cast<void>(entity, old::kAnimObjectType)) {
        word(anim, 0x64) = e->part == zge::name_hash(0, "NULL") ? 0 : e->part;
        if (e->flags & Switches) {
            const Vec* const place = voice_place_of(anim, word(anim, 0x64));
            if (part->set) switch_loops(player, part->set.get(), e, place, 1);
            port::virtual_call<void>(anim, Message, e->flags & On ? zge::name_hash(0, "ActivateSound") : zge::name_hash(0, "DeactivateSound"), 0);
        }
    } else if (e->flags & Switches) {
        const void* const place = place_of(entity);
        if (part->set) switch_loops(player, part->set.get(), e, place, 1);
    }
    if (!old::hub_listens(old::named_objects(), entity)) old::hub_listen(old::named_objects(), entity);
}
void AnimObjSoundEvent::give_to_hero(AnimObjSoundEvent* e, SoundSet* set, LoopPlayer* player, void* entity) {
    constexpr uint32_t kSet = 0x4c, kPlayer = 0x80;
    if (set) SoundSet::inherit(&e->set, set);
    SoundSet::take(set, &e->set);
    void* const hero = old::cast<void>(entity, old::kCharacterType);
    if (!(e->flags & Switches)) return;
    if (hero) switch_loops(guest::ptr<LoopPlayer>(guest::to_guest(hero) + kPlayer), guest::ptr<SoundSet>(guest::to_guest(hero) + kSet), e, place_of(hero), 0);
    else switch_loops(player, set, e, place_of(entity), 1);
}
int AnimObjSoundEvent::accept(AnimObjSoundEvent* e, void* entity) {
    auto* const part = old::cast<SoundPart>(entity, old::kSoundPartType);
    auto* const set = old::cast<SoundSet>(entity, old::kSoundSetOfEntityType);
    auto* const player = old::cast<LoopPlayer>(entity, old::kSoundPlayerType);
    if (part) give(e, part, entity);
    else if (set && player) give_to_hero(e, set, player, entity);
    else return 0;
    return 1;
}
template <class Event> static Event* read_event(addr track, zge::XmlDocument* xml, const char* kind) {
    Event* const e = new_event<Event>();
    const uint32_t name = name_in(xml, "event");
    const float frame = frame_in(xml);
    Event::construct(e, track, frame, name, kind);
    SoundSwitchEvent::read_switch(e, xml);
    return e;
}
AnimObjSoundEvent* AnimObjSoundEvent::read(addr track, zge::XmlDocument* xml) {
    AnimObjSoundEvent* const e = read_event<AnimObjSoundEvent>(track, xml, "XMenSoundAnimObj");
    SoundSet::read(&e->set, xml, nullptr);
    e->part = name_in(xml, "part");
    return e;
}

// ---- the place that fire raptors come out of
FireRaptorSpawnEvent* FireRaptorSpawnEvent::read(addr track, zge::XmlDocument* xml) {
    constexpr const char* kKind = "XMenSoundFireRaptorSpawn";
    FireRaptorSpawnEvent* const e = new_event<FireRaptorSpawnEvent>();
    const uint32_t name = name_in(xml, "event");
    const float frame = frame_in(xml);
    construct_cries(&e->cries, kKind, "Destructible");
    AnimObjSoundEvent::construct(&e->event, track, frame, name, kKind);
    e->cries.table = old::kFireRaptorCriesSoundTable, e->event.table = old::kFireRaptorSoundTable, e->event.set.table = old::kFireRaptorSetSoundTable;
    SoundSwitchEvent::read_switch(&e->event, xml);
    read_cries(&e->cries, xml, nullptr);
    SoundSet::read(&e->event.set, xml, nullptr);
    return e;
}
FireRaptorSpawnEvent* FireRaptorSpawnEvent::destroy(FireRaptorSpawnEvent* e, uint32_t with_memory) {
    e->cries.table = old::kFireRaptorCriesSoundTable, e->event.table = old::kFireRaptorSoundTable, e->event.set.table = old::kFireRaptorSetSoundTable;
    AnimObjSoundEvent::destruct(&e->event);
    e->cries.table = old::kCriesTable;
    NamedSound::destruct(&named(e->cries.damaged));
    if (with_memory & 1) give(guest::ref<Pool>(FireRaptorSpawnEvent::kPool), e);
    return e;
}
int FireRaptorSpawnEvent::accept(AnimObjSoundEvent* event, void* entity) {
    constexpr uint32_t kCries = 0x78;
    auto* const thing = static_cast<uint8_t*>(old::cast<void>(entity, old::kFireRaptorSpawnType));
    if (!thing) {
        old::format_one_name(guest::ptr<char>(0x7fa158), name_of(entity));  // "Entity Names are Not Activated, ..."; nothing shows the text
        return 0;
    }
    auto* const e = reinterpret_cast<FireRaptorSpawnEvent*>(reinterpret_cast<uint8_t*>(event) - offsetof(FireRaptorSpawnEvent, event));
    if (const addr cries = word(thing, kCries)) old::inherit_cries(&e->cries, guest::ptr(cries));
    word(thing, kCries) = guest::to_guest(&e->cries);
    AnimObjSoundEvent::give(&e->event, guest::ptr<SoundPart>(guest::to_guest(thing) + kPart), entity);
    return 1;
}

// ---- things that others hit
CollidableSoundEvent* CollidableSoundEvent::construct(CollidableSoundEvent* e, addr track, float frame, uint32_t name, const char* kind) {
    AnimObjSoundEvent::construct(e, track, frame, name, kind);
    construct_collisions(&e->collisions);
    e->table = old::kCollidableSoundTable, e->set.table = old::kCollidableSetSoundTable, e->collisions.table = old::kCollidableCollisionsSoundTable;
    return e;
}
void CollidableSoundEvent::destruct(CollidableSoundEvent* e) {
    e->collisions.table = old::kCollisionSoundsTable;
    NamedSound::destruct(&named(e->collisions.sound));
    AnimObjSoundEvent::destruct(e);
}
int CollidableSoundEvent::accept(CollidableSoundEvent* e, void* entity) {
    void* const thing = old::cast<void>(entity, old::kDynamicType);
    if (!thing) return 0;
    hand_over(word(thing, kCollisions), &e->collisions, &CollisionSounds::inherit);
    give(e, guest::ptr<SoundPart>(guest::to_guest(thing) + kPart), entity);
    return 1;
}
CollidableSoundEvent* CollidableSoundEvent::read(addr track, zge::XmlDocument* xml) {
    CollidableSoundEvent* const e = read_event<CollidableSoundEvent>(track, xml, "XmenSoundCollidable");
    CollisionSounds::read(&e->collisions, xml, nullptr);
    SoundSet::read(&e->set, xml, nullptr);
    return e;
}
DestructibleSoundEvent* DestructibleSoundEvent::construct(DestructibleSoundEvent* e, addr track, float frame, uint32_t name, const char* kind) {
    CollidableSoundEvent::construct(e, track, frame, name, kind);
    construct_cries(&e->cries, kind, "Destructible");
    e->cries.table = old::kDestructibleCriesSoundTable, e->table = old::kDestructibleSoundTable, e->set.table = old::kDestructibleSetSoundTable, e->collisions.table = old::kDestructibleCollisionsSoundTable;
    return e;
}
void DestructibleSoundEvent::destruct(DestructibleSoundEvent* e) {
    e->cries.table = old::kCriesTable;
    NamedSound::destruct(&named(e->cries.damaged));
    CollidableSoundEvent::destruct(e);
}
void DestructibleSoundEvent::give(DestructibleSoundEvent* e, void* thing, void* entity) {
    hand_over(word(thing, 0xb4), &e->cries, &inherit_cries);
    hand_over(word(thing, kCollisions), &e->collisions, &CollisionSounds::inherit);
    AnimObjSoundEvent::give(e, guest::ptr<SoundPart>(guest::to_guest(thing) + kPart), entity);
}
int DestructibleSoundEvent::accept(DestructibleSoundEvent* e, void* entity) {
    void* const thing = old::cast<void>(entity, old::kDestructibleType);
    if (thing) give(e, thing, entity);
    return thing != nullptr;
}
DestructibleSoundEvent* DestructibleSoundEvent::read(addr track, zge::XmlDocument* xml) {
    DestructibleSoundEvent* const e = read_event<DestructibleSoundEvent>(track, xml, "XMenSoundDestructible");
    read_cries(&e->cries, xml, nullptr);
    CollisionSounds::read(&e->collisions, xml, nullptr);
    SoundSet::read(&e->set, xml, nullptr);
    return e;
}
ProjectileSounds* construct_projectile_sounds(ProjectileSounds* s, const char* name, const char* kind) {
    WeaponSoundSet::construct(s, name, kind);
    FadingSoundSet::construct(&s->flies, name, kind);
    s->flies.table = old::kPlacedSoundSetTable;
    s->flies.set_defaults();
    s->flies.fades_in = s->flies.fades_out = 0;
    s->moves.table = old::kSoundSetTable;
    construct_names(&s->moves);
    return s;
}
void destruct_projectile_sounds(ProjectileSounds* s) {
    s->moves.table = old::kSoundSetTable;
    destruct_names(&s->moves);
    s->flies.table = old::kSoundSetTable;
    destruct_names(&s->flies);
    NamedSound::destruct(&named(s->empty));
    s->table = old::kSoundSetTable;
    destruct_names(s);
}
TurretSoundEvent* TurretSoundEvent::construct(TurretSoundEvent* e, addr track, float frame, uint32_t, const char* kind) {
    DestructibleSoundEvent::construct(e, track, frame, 0, kind);
    construct_projectile_sounds(&e->turret, kind, "TurretSounds");
    e->cries.table = old::kTurretCriesSoundTable, e->table = old::kTurretSoundTable, e->set.table = old::kTurretSetSoundTable, e->collisions.table = old::kTurretCollisionsSoundTable;
    return e;
}
void TurretSoundEvent::destruct(TurretSoundEvent* e) {
    destruct_projectile_sounds(&e->turret);
    DestructibleSoundEvent::destruct(e);
}
void TurretSoundEvent::give(TurretSoundEvent* e, void* turret, void* entity) {
    hand_over(word(turret, 0x540), &e->turret, [](ProjectileSounds* s, const ProjectileSounds* from) {
        WeaponSoundSet::inherit(s, from);
        PlacedSoundSet::inherit(&s->flies, &from->flies);
        SoundSet::inherit(&s->moves, &from->moves);
    });
    DestructibleSoundEvent::give(e, turret, entity);
}
int TurretSoundEvent::accept(TurretSoundEvent* e, void* entity) {
    void* const turret = old::cast<void>(entity, old::kTurretType);
    if (turret) give(e, turret, entity);
    return turret != nullptr;
}
TurretSoundEvent* TurretSoundEvent::read(addr track, zge::XmlDocument* xml) {
    TurretSoundEvent* const e = read_event<TurretSoundEvent>(track, xml, "XMenSoundTurret");
    read_projectile_sounds(&e->turret, xml, nullptr);
    read_cries(&e->cries, xml, nullptr);
    CollisionSounds::read(&e->collisions, xml, nullptr);
    SoundSet::read(&e->set, xml, nullptr);
    return e;
}
ClothSoundEvent* ClothSoundEvent::construct(ClothSoundEvent* e, addr track, float frame, uint32_t name, const char* kind) {
    AnimObjSoundEvent::construct(e, track, frame, name, kind);
    construct_cries(&e->cries, kind, "Destructible");
    construct_collisions(&e->collisions);
    e->cries.table = old::kClothCriesSoundTable, e->table = old::kClothSoundTable, e->set.table = old::kClothSetSoundTable, e->collisions.table = old::kClothCollisionsSoundTable;
    return e;
}
void ClothSoundEvent::destruct(ClothSoundEvent* e) {
    e->collisions.table = old::kCollisionSoundsTable;
    NamedSound::destruct(&named(e->collisions.sound));
    e->cries.table = old::kCriesTable;
    NamedSound::destruct(&named(e->cries.damaged));
    AnimObjSoundEvent::destruct(e);
}
void ClothSoundEvent::give(ClothSoundEvent* e, void* curtain, void* entity) {
    hand_over(word(curtain, 0x78), &e->cries, &inherit_cries);
    hand_over(word(curtain, kCollisions), &e->collisions, &CollisionSounds::inherit);
    AnimObjSoundEvent::give(e, guest::ptr<SoundPart>(guest::to_guest(curtain) + kPart), entity);
}
int ClothSoundEvent::accept(ClothSoundEvent* e, void* entity) {
    void* const curtain = old::cast<void>(entity, old::kCurtainType);
    if (curtain) give(e, curtain, entity);
    return curtain != nullptr;
}
ClothSoundEvent* ClothSoundEvent::read(addr track, zge::XmlDocument* xml) {
    ClothSoundEvent* const e = read_event<ClothSoundEvent>(track, xml, "XMenSoundCloth");
    read_cries(&e->cries, xml, nullptr);
    CollisionSounds::read(&e->collisions, xml, nullptr);
    SoundSet::read(&e->set, xml, nullptr);
    return e;
}

// ---- triggers and speech
template <class Event> static Event* begin_switch(addr track, zge::XmlDocument* xml, addr table) {
    Event* const e = new_event<Event>();
    const uint32_t name = name_in(xml, "event");
    SoundSwitchEvent::construct(e, track, frame_in(xml), name);
    e->table = table;
    return e;
}
TriggerSoundEvent* TriggerSoundEvent::read(addr track, zge::XmlDocument* xml) {
    TriggerSoundEvent* const e = begin_switch<TriggerSoundEvent>(track, xml, old::kTriggerSoundTable);
    NamedSound::construct(&e->sound, 0);
    read_sound(xml, "sound", nullptr, &e->sound, nullptr);
    read_switch(e, xml);
    return e;
}
void TriggerSoundEvent::destruct(TriggerSoundEvent* e) {
    NamedSound::destruct(&e->sound);
    SoundSwitchEvent::destruct(e);
}
int TriggerSoundEvent::accept(TriggerSoundEvent* e, void* entity) {
    void* const trigger = old::cast<void>(entity, old::kTriggerType);
    if (!trigger) return 0;
    old::play_trigger_sound(trigger, &e->sound);
    if (e->flags & Switches) old::switch_trigger_sound(trigger, e->flags & On);
    return 1;
}
SpeakEvent* SpeakEvent::read(addr track, zge::XmlDocument* xml) {
    SpeakEvent* const e = begin_switch<SpeakEvent>(track, xml, old::kSpeakSoundTable);
    e->goes_on &= 0xfe;
    e->sound = 0;
    read_switch(e, xml);
    e->sound = name_in(xml, "sound");
    zge::TemporaryString stops;
    xml->attribute(&*stops, "streamStopAfterIGC");
    if (stops->length) e->goes_on = uint8_t((e->goes_on & 0xfe) | (stops->text.get()[0] == '0'));
    return e;
}
void SpeakEvent::destruct(SpeakEvent* e) { SoundSwitchEvent::destruct(e); }
int SpeakEvent::accept(SpeakEvent* e, void* entity) {
    constexpr float kLongest = 30;
    void* const anim = old::cast<void>(entity, old::kAnimObjectType);
    const auto* const place = anim ? voice_place_of(anim, word(anim, 0x64)) : static_cast<const Vec*>(place_of(entity));
    const VoiceSlot* const slot = Speech::speak(guest::to_guest(entity), e->sound, place, nullptr, kLongest, 0, nullptr);
    if (slot && slot->kind == NamedSound::Stream && e->goes_on & 1) old::keep_voice_after_scene(slot->voice, 1);
    return 1;
}

// ---- props
PropSoundEvent* PropSoundEvent::construct(PropSoundEvent* e, addr track, float frame, uint32_t name) {
    e->prepare(track, frame, name, kTable);
    NamedSound::construct(&e->sound, 0);
    e->flags = uint8_t((e->flags & ~Switches) | On);
    e->source = {};
    e->prop = 0;
    return e;
}
void PropSoundEvent::destruct(PropSoundEvent* e) {
    NamedSound::destruct(&e->sound);
    e->table = old::kSceneEventTable;
}
PropSoundEvent* PropSoundEvent::read(addr track, zge::XmlDocument* xml) {
    PropSoundEvent* const e = new_event<PropSoundEvent>();
    const uint32_t name = name_in(xml, "event");
    construct(e, track, frame_in(xml), name);
    port::Temporary<int32_t> on;
    const bool switches = zge::read_flag(xml, "enable", 0, &*on);
    e->flags = uint8_t((e->flags & ~(On | Switches)) | (*on ? On : 0) | (switches ? Switches : 0));
    NamedSound::set(&e->sound, name_in(xml, "sound"), 0, 1);
    const uint32_t prop = name_in(xml, "prop");
    e->source = to_ptr(Source::find(prop));
    if (!e->source) e->prop = prop;
    return e;
}
void PropSoundEvent::fire(PropSoundEvent* e, addr) {
    if (e->prop && !e->source) {
        e->source = to_ptr(Source::find(e->prop));
        if (!e->source) e->prop = 0;
    }
    Source* const s = e->source.get();
    if (!s) return;
    if (e->sound.kind() != NamedSound::Unknown) old::change_source(s, &e->sound, 0);
    if (!(e->flags & Switches)) return;
    if (e->flags & On) Source::start(s, nullptr, nullptr, 0, 1);
    else Source::stop(s);
}

// ---- music, and what counts where nothing is said
SoundDefaultsEvent* SoundDefaultsEvent::construct(SoundDefaultsEvent* e, addr track, float frame, uint32_t name) {
    const SoundDefaults& d = old::sound_defaults();
    e->prepare(track, frame, name, kTable);
    e->distance = 0.5f;
    e->doppler = e->pan_side = e->pan_front = 1;
    e->fade_in = d.fade_in, e->fade_out = d.fade_out, e->lasts = d.lasts, e->rests = d.rests, e->plays = d.plays, e->plays_at_least = d.plays_at_least;
    e->given &= 0xfc40;                                    // the flag of the playing time keeps what it was
    return e;
}
SoundDefaultsEvent* SoundDefaultsEvent::read(addr track, zge::XmlDocument* xml) {
    SoundDefaultsEvent* const e = new_event<SoundDefaultsEvent>();
    const uint32_t name = name_in(xml, "event");
    construct(e, track, frame_in(xml), name);
    const struct { const char* key; float* to; uint32_t bit; } values[] = {
        {"dopplerFactor", &e->doppler, 0}, {"distanceFactor", &e->distance, 1}, {"leftRightPanWidth", &e->pan_side, 2}, {"frontBackPanWidth", &e->pan_front, 3},
        {"musicFadeInTime", &e->fade_in, 4}, {"musicFadeOutTime", &e->fade_out, 5}, {"musicPlayTime", &e->lasts, 6}, {"musicActiveTime", &e->plays, 8},
        {"musicMinActiveTime", &e->plays_at_least, 9}, {"musicInactiveTime", &e->rests, 7}};
    for (const auto& v : values) e->given = uint16_t((e->given & ~(1 << v.bit)) | range_in(xml, v.key, v.to) << v.bit);
    port::virtual_call<void>(e, 1, 0);
    return e;
}
void SoundDefaultsEvent::fire(SoundDefaultsEvent* e, addr) {
    SoundDefaults& d = old::sound_defaults();
    const auto given = [e](uint32_t bit) { return (e->given >> bit & 1) != 0; };
    if (given(0)) xmn::sounds::set_doppler_factor(e->doppler);
    if (given(1)) old::set_distance_factor(e->distance);
    if (given(2)) old::set_side_pan(e->pan_side);
    if (given(3)) old::set_front_pan(e->pan_front);
    if (given(4)) d.fade_in = e->fade_in;
    if (given(5)) d.fade_out = e->fade_out;
    if (given(6)) d.lasts = e->lasts;
    if (given(8)) d.plays = e->plays;
    if (given(7)) d.rests = e->rests;
    if (given(9)) d.plays_at_least = e->plays_at_least;
}
MusicEvent* MusicEvent::construct(MusicEvent* e, addr track, float frame, uint32_t name) {
    const SoundDefaults& d = old::sound_defaults();
    e->prepare(track, frame, name, kTable);
    e->fade_in = d.fade_in, e->fade_out = d.fade_out, e->lasts = d.lasts, e->rests = d.rests, e->plays = d.plays, e->plays_at_least = d.plays_at_least;
    e->priority = 0;
    NamedSound::construct(&e->sound, 0);
    e->flags = uint8_t((e->flags & 0x81) | Plays);
    e->music = 0;
    return e;
}
void MusicEvent::destruct(MusicEvent* e) {
    NamedSound::destruct(&e->sound);
    e->table = old::kSceneEventTable;
}
MusicEvent* MusicEvent::read(addr track, zge::XmlDocument* xml) {
    MusicEvent* const e = new_event<MusicEvent>();
    const uint32_t name = name_in(xml, "event");
    construct(e, track, frame_in(xml), name);
    read_sound(xml, "music", nullptr, &e->sound, nullptr);
    const auto read = [&](const char* key, float* to, Flag flag) { e->flags = uint8_t((e->flags & ~flag) | (range_in(xml, key, to) ? flag : 0)); };
    read("fadeInTime", &e->fade_in, FadeIn);
    read("fadeOutTime", &e->fade_out, FadeOut);
    read("playTime", &e->lasts, Lasts);
    read("activeTime", &e->plays, PlaysFor);
    read("minActiveTime", &e->plays_at_least, AtLeast);
    read("inactiveTime", &e->rests, Rests);
    e->priority = read_sound_number(xml, "priority", e->priority, nullptr);
    e->flags = uint8_t((e->flags & ~Plays) | (read_sound_flag(xml, "play", e->flags & Plays, nullptr) & 1));
    e->music = name_in(xml, "name");
    return e;
}
void MusicEvent::fire(MusicEvent* e, addr) {
    const SoundDefaults& d = old::sound_defaults();
    Music* m = e->music ? Music::find(e->music) : nullptr;
    if (!(e->flags & Plays)) {
        if (m) {
            m->wanted = Music::Silent;
            m->lasts = 0;
        } else stop_music(0, 1);
        return;
    }
    if (!m) m = Music::take(e->music);
    if (!m) return;
    m->fade_in = e->flags & FadeIn ? e->fade_in : d.fade_in;
    m->fade_out = e->flags & FadeOut ? e->fade_out : d.fade_out;
    m->lasts = e->flags & Lasts ? e->lasts : d.lasts;
    m->plays_at_least = e->flags & AtLeast ? e->plays_at_least : d.plays_at_least;
    m->plays = e->flags & PlaysFor ? e->plays : d.plays;
    m->rests = e->flags & Rests ? e->rests : d.rests;
    m->priority = e->priority;
    NamedSound::assign(&m->sound, &e->sound);
    Music::list(m);
}
StopStreamsEvent* StopStreamsEvent::construct(StopStreamsEvent* e, addr track, float frame, uint32_t name) {
    e->prepare(track, frame, name, kTable);
    return e;
}
StopStreamsEvent* StopStreamsEvent::read(addr track, zge::XmlDocument* xml) {
    StopStreamsEvent* const e = new_event<StopStreamsEvent>();
    const uint32_t name = name_in(xml, "event");
    return construct(e, track, frame_in(xml), name);
}
void StopStreamsEvent::fire(StopStreamsEvent*, addr) { stop_files(1, 0, 0); }

StealthEvent* StealthEvent::construct(StealthEvent* e, addr track, float frame, uint32_t name, float goal, float seconds) {
    e->prepare(track, frame, name, kTable);
    e->seconds = seconds, e->goal = goal;
    return e;
}
StealthEvent* StealthEvent::read(addr track, zge::XmlDocument* xml) { // not a step of the sound: it reads its attributes directly
    port::Temporary<uint32_t> name;
    port::Temporary<float> frame, goal, seconds;
    zge::read_name(xml, "event", 0, &*name, nullptr);
    zge::read_range(xml, "frame", 0, &*frame, nullptr);
    zge::read_range(xml, "targetStealthFactor", 0, &*goal, nullptr);
    zge::read_range(xml, "duration", 0, &*seconds, nullptr);
    return construct(new_event<StealthEvent>(), track, *frame, *name, *goal, *seconds);
}
void StealthEvent::fire(StealthEvent* e, addr) { old::fade_hero_to(e->goal, e->seconds); }
} // namespace xmn::world
