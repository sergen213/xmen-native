#include "world/sound_play.h"
#include "world/sound_slot.h"
#include "world/sound_sets.h"
#include "world/original.h"
#include "world/xml.h"

namespace xmn::world {
namespace {
namespace old = original;
using Xml = const zge::XmlDocument*;
void construct(SoundName& s) { xmn::world::NamedSound::construct(guest::ptr<world::NamedSound>(guest::to_guest(&s)), 0); }
void destruct(SoundName& s) { xmn::world::NamedSound::destruct(guest::ptr<world::NamedSound>(guest::to_guest(&s))); }
void copy(SoundName& to, const SoundName& from) { xmn::world::NamedSound::assign(guest::ptr<world::NamedSound>(guest::to_guest(&to)), reinterpret_cast<const world::NamedSound*>(&from)); }
void inherit(SoundName& to, const SoundName& from) { if (from.is_set() && !to.is_set()) copy(to, from); }
void read(Xml xml, const char* name, SoundName& to, const char* prefix) { old::read_sound(xml, name, 0, &to, prefix); }
void read(Xml xml, const char* name, float& value, const char* prefix) { value = old::read_sound_number(xml, name, value, prefix); }
template <class S> auto sounds_of(S* s) { return std::array{&s->goes_on, &s->goes_on_too, &s->starts, &s->ends, &s->ends_too}; }
void construct_five(SoundSet* s) {
    s->table = old::kNoSoundsTable;
    for (SoundName* const sound : sounds_of(s)) construct(*sound);
}
void construct_cries(Cries* c, const char* name, const char* kind, addr table) {
    xmn::world::construct_cries(c, name, kind);
    c->table = table;
}
void destruct_cries(Cries* c) {
    c->table = old::kNoCriesTable;
    destruct(c->damaged);
}
}
bool SoundName::is_set() const { return (kind & KindMask) != None || (kind & InSlot && old::sound_of_slot(guest::to_guest(this))); }

void SoundSet::destruct(SoundSet* s) {
    // NOLINTNEXTLINE(clang-analyzer-core.NullDereference): every caller destructs a set that it holds
    s->table = old::kNoSoundsTable;
    const auto all = sounds_of(s);
    for (uint32_t i = all.size(); i-- > 0;) world::destruct(*all[i]);
}
SoundSet* SoundSet::destroy(SoundSet* s, uint32_t with_memory) {
    destruct(s);
    if (with_memory & 1) zge::operator_delete(s);
    return s;
}
uint8_t SoundSet::read(SoundSet* s, Xml xml, const char* prefix) {
    const std::array<const char*, 5> names{text::kAmbienceSound, text::kAmbience2Sound, text::kActivateSound, text::kDeactivateSound, text::kDeactivate2Sound};
    const auto all = sounds_of(s);
    for (uint32_t i = 0; i < all.size(); ++i) world::read(xml, names[i], *all[i], prefix);
    return 1;
}
void SoundSet::inherit(SoundSet* s, const SoundSet* from) {
    const auto to = sounds_of(s);
    const auto all = sounds_of(from);
    for (uint32_t i = 0; i < all.size(); ++i) world::inherit(*to[i], *all[i]);
}
void SoundSet::take(SoundSet* s, const SoundSet* from) {
    const auto to = sounds_of(s);
    const auto all = sounds_of(from);
    for (uint32_t i = 0; i < all.size(); ++i) if (all[i]->is_set()) copy(*to[i], *all[i]);
}
int SoundSet::has_starts(const SoundSet* s) { return s->starts.is_set(); }
int SoundSet::has_ends(const SoundSet* s) { return s->ends.is_set(); }
int SoundSet::has_ends_too(const SoundSet* s) { return s->ends_too.is_set(); }

FadingSoundSet* FadingSoundSet::construct(FadingSoundSet* s, const char*, const char*) {
    construct_five(s);
    s->fades_in = s->fades_out = 1;
    s->table = old::kFadingSoundsTable;
    return s;
}
uint8_t FadingSoundSet::read(FadingSoundSet* s, Xml xml, const char* prefix) { // both spellings occur
    world::read(xml, text::kFadeInTime, s->fades_in, prefix);
    world::read(xml, text::kfadeInTime, s->fades_in, prefix);
    world::read(xml, text::kFadeOutTime, s->fades_out, prefix);
    world::read(xml, text::kfadeOutTime, s->fades_out, prefix);
    return SoundSet::read(s, xml, prefix);
}
void PlacedSoundSet::set_defaults() {
    fades_in = fades_out = 0;
    pan_width = 20;
    trigger_distance = -1;
    pitch = 1;
    flags = uint8_t((flags & ~UsedFlags) | OneShot | EndsOneShot);
    table = old::kPlacedSoundsTable;
}
uint8_t PlacedSoundSet::read(PlacedSoundSet* s, Xml xml, const char* prefix) {
    const auto flag = [&](const char* name, Flag bit) {
        const bool on = uint8_t(old::read_sound_flag(xml, name, s->flags & bit ? 1 : 0, prefix)) & 1;
        s->flags = uint8_t((s->flags & ~bit) | (on ? bit : 0));
    };
    flag(text::kPositionAtClosestPoint, AtClosestPoint);
    flag(text::kTriggerAtClosestPoint, StartsAtClosestPoint);
    world::read(xml, text::kPanWidth, s->pan_width, prefix);
    flag(text::kOneShot, OneShot);
    flag(text::kAttachActivate, StartsAttached);
    world::read(xml, text::kTriggerDistance, s->trigger_distance, prefix);
    flag(text::kOneShotDeactivate, EndsOneShot);
    world::read(xml, text::kAmbiencePitch, s->pitch, prefix);
    return FadingSoundSet::read(s, xml, prefix);
}
void PlacedSoundSet::inherit(PlacedSoundSet* s, const PlacedSoundSet* from) { // the numbers are taken in any case
    s->pan_width = from->pan_width;
    s->trigger_distance = from->trigger_distance;
    s->flags = uint8_t((s->flags & ~UsedFlags) | (from->flags & UsedFlags));
    s->pitch = from->pitch;
    SoundSet::inherit(s, from);
    s->fades_in = from->fades_in;
    s->fades_out = from->fades_out;
}

void PlacedSoundSet::take(PlacedSoundSet* s, const PlacedSoundSet* from) {
    s->pan_width = from->pan_width;
    s->trigger_distance = from->trigger_distance;
    s->flags = uint8_t((s->flags & ~UsedFlags) | (from->flags & UsedFlags));
    s->pitch = from->pitch;
    SoundSet::take(s, from);
    s->fades_in = from->fades_in;
    s->fades_out = from->fades_out;
}

void WeaponSoundSet::take(WeaponSoundSet* s, const WeaponSoundSet* from) {
    if (from->empty.is_set()) copy(s->empty, from->empty);
    s->gate_time = from->gate_time;
    SoundSet::take(s, from);
}
void CollisionSounds::take(CollisionSounds* s, const CollisionSounds* from) {
    if (from->sound.is_set()) copy(s->sound, from->sound);
    s->gate_time = from->gate_time;
    s->silent_speed = from->silent_speed;
    s->loud_speed = from->loud_speed;
}
void AISoundSet::take(AISoundSet* s, const AISoundSet* from) {
    SoundSet::take(s, from);
    CollisionSounds::take(&s->collisions, &from->collisions);
    take_cries(&s->cries, &from->cries);
}
void MobileSoundSet::take(MobileSoundSet* s, const MobileSoundSet* from) {
    SoundSet::take(s, from);
    take_cries(&s->cries, &from->cries);
    SoundSet::take(&s->seeks, &from->seeks);
    PlacedSoundSet::take(&s->near, &from->near);
}
void BamfSounds::take(BamfSounds* s, const BamfSounds* from) {
    if (from->sound.is_set()) copy(s->sound, from->sound);
    SoundSet::take(s, from);
    s->fades_in = from->fades_in;
    s->fades_out = from->fades_out;
}
void BamfSounds::inherit(BamfSounds* s, const BamfSounds* from) {
    world::inherit(s->sound, from->sound);
    SoundSet::inherit(s, from);
    s->fades_in = from->fades_in;
    s->fades_out = from->fades_out;
}

WeaponSoundSet* WeaponSoundSet::construct(WeaponSoundSet* s, const char*, const char*) {
    construct_five(s);
    world::construct(s->empty);
    s->gate_time = 0;
    return s;
}
void WeaponSoundSet::destruct(WeaponSoundSet* s) {
    world::destruct(s->empty);
    SoundSet::destruct(s);
}
uint8_t WeaponSoundSet::read(WeaponSoundSet* s, Xml xml, const char* prefix) {
    world::read(xml, text::kFireEmptySound, s->empty, prefix);
    world::read(xml, text::kFireGateTime, s->gate_time, prefix);
    return SoundSet::read(s, xml, prefix);
}
void WeaponSoundSet::inherit(WeaponSoundSet* s, const WeaponSoundSet* from) {
    world::inherit(s->empty, from->empty);
    s->gate_time = from->gate_time;
    SoundSet::inherit(s, from);
}

uint8_t CollisionSounds::read(CollisionSounds* s, Xml xml, const char* prefix) {
    world::read(xml, text::kCollisionSound, s->sound, prefix);
    world::read(xml, text::kCollisionGateTime, s->gate_time, prefix);
    world::read(xml, text::kMinGainSpeed, s->silent_speed, prefix);
    world::read(xml, text::kMaxGainSpeed, s->loud_speed, prefix);
    if (s->loud_speed < 0) s->loud_speed = 0;
    if (s->loud_speed <= s->silent_speed) s->silent_speed = s->loud_speed;
    if (!(s->silent_speed > 0)) s->silent_speed = 0;
    return 1;
}
void CollisionSounds::inherit(CollisionSounds* s, const CollisionSounds* from) {
    world::inherit(s->sound, from->sound);
    s->gate_time = from->gate_time;
    s->silent_speed = from->silent_speed;
    s->loud_speed = from->loud_speed;
}

AISoundSet* AISoundSet::construct(AISoundSet* s, const char* name, const char* kind) {
    construct_five(s);
    s->collisions.table = old::kNoCollisionSoundsTable;
    world::construct(s->collisions.sound);
    s->collisions.silent_speed = s->collisions.loud_speed = 0.00100000005f;
    s->collisions.gate_time = 0.200000003f;
    construct_cries(&s->cries, name, kind, old::kAISoundsTables[2]);
    s->table = old::kAISoundsTables[0];
    s->collisions.table = old::kAISoundsTables[1];
    return s;
}
void AISoundSet::destruct(AISoundSet* s) {
    destruct_cries(&s->cries);
    s->collisions.table = old::kNoCollisionSoundsTable;
    world::destruct(s->collisions.sound);
    SoundSet::destruct(s);
}
uint8_t AISoundSet::read(AISoundSet* s, Xml xml, const char* prefix) {
    return SoundSet::read(s, xml, prefix) && CollisionSounds::read(&s->collisions, xml, prefix) && uint8_t(old::read_cries(&s->cries, xml, prefix)) ? 1 : 0;
}
void AISoundSet::inherit(AISoundSet* s, const AISoundSet* from) {
    SoundSet::inherit(s, from);
    CollisionSounds::inherit(&s->collisions, &from->collisions);
    xmn::world::inherit_cries(&s->cries, &from->cries);
}

MobileSoundSet* MobileSoundSet::construct(MobileSoundSet* s, const char* name, const char* kind) {
    construct_five(s);
    construct_cries(&s->cries, name, kind, old::kMobileCriesTable);
    s->table = old::kMobileSetTable;
    construct_five(&s->seeks);
    FadingSoundSet::construct(&s->near, name, kind);
    s->near.set_defaults();
    return s;
}
void MobileSoundSet::destruct(MobileSoundSet* s) {
    SoundSet::destruct(&s->near);
    SoundSet::destruct(&s->seeks);
    destruct_cries(&s->cries);
    SoundSet::destruct(s);
}

// ---- readers
ProjectileSoundReader* construct_projectile_reader(ProjectileSoundReader* r, const char* name, const char* kind) {
    FadingSoundSet::construct(&r->set, name, kind);
    r->set.set_defaults();
    r->set.table = old::kProjectileSetTable;
    r->table = old::kProjectileReaderTable;
    return r;
}
SoundScope* SoundScope::construct(SoundScope* s, addr reader, uint32_t name, uint32_t opens, uint32_t prefix) {
    s->name = name;
    s->is_open &= 0xfe;
    s->table = old::kScopeTable;
    if (uint8_t(opens)) old::open_scope(old::xml_loader(), s);
    s->readers = {guest::to_guest(&s->one)};
    s->one = reader;
    s->table = old::kSoundScopeTable;
    s->count = 1;
    s->prefix = prefix;
    return s;
}
uint8_t SoundScope::element(SoundScope* s, Xml xml, uint32_t, uint32_t) {
    for (uint32_t i = 0; i < s->count; ++i) port::virtual_call<void>(guest::ptr(s->readers.get()[i]), 1, xml, s->prefix);
    return 1;
}
uint8_t read_enabled_bone(BoneScope* scope, Xml xml, uint32_t, uint32_t) {
    struct Bones { uint32_t names[0x20], count; };
    Bones& bones = guest::ref<Bones>(scope->definition + 0x88c);
    if (bones.count >= std::size(bones.names)) return 0;
    zge::TemporaryString name;
    xml->attribute(&*name, old::name_attribute());
    bones.names[bones.count] = zge::name_hash(0, name->text.get());
    if (bones.names[bones.count]) ++bones.count;
    return 1;
}


// ---- ends with the memory given back
Cries* destroy_cries(Cries* c, uint32_t with_memory) {
    c->table = old::kNoCriesTable;
    destruct(c->damaged);
    if (with_memory & 1) zge::operator_delete(c);
    return c;
}
CollisionSounds* CollisionSounds::destroy(CollisionSounds* c, uint32_t with_memory) {
    c->table = old::kNoCollisionSoundsTable;
    world::destruct(c->sound);
    if (with_memory & 1) zge::operator_delete(c);
    return c;
}
MobileSoundReader* MobileSoundReader::destroy(MobileSoundReader* r, uint32_t with_memory) {
    MobileSoundSet::destruct(r ? &r->set : nullptr);
    r->table = old::kNoMobileSoundsTable;
    if (with_memory & 1) zge::operator_delete(r);
    return r;
}
} // namespace xmn::world
