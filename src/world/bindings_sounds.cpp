#include "world/bindings.h"
#include "world/original.h"
#include "world/sound_sets.h"

namespace xmn::world {
namespace {
using port::function;
using port::method;
template <class Set> uint32_t read_sounds(SoundReader<Set>* r, const zge::XmlDocument* xml, const char* prefix) {
    if constexpr (std::is_same_v<Set, MobileSoundSet>) return uint8_t(original::read_mobile_sounds(&r->set, xml, prefix)) ? 1 : 0;
    else return Set::read(&r->set, xml, prefix) ? 1 : 0;
}
template <class Set, addr Base, addr Type> void inherit_sounds(SoundReader<Set>* r, void* from) {
    Set* const other = static_cast<Set*>(original::dynamic_cast_to(from, 0, Base, Type, 0));
    if (!other) return;
    if constexpr (std::is_same_v<Set, MobileSoundSet>) original::inherit_mobile_sounds(&r->set, other);
    else Set::inherit(&r->set, other);
}
template <class Set> SoundReader<Set>* destroy_reader(SoundReader<Set>* r, uint32_t with_memory) {
    Set::destruct(&r->set);
    r->table = original::kNoMobileSoundsTable;
    if (with_memory & 1) zge::operator_delete(r);
    return r;
}
constexpr addr kSoundsType = 0x825b34, kMobileSoundsType = 0x825b98, kAISoundsType = 0x827634;
constexpr port::Binding kSets[] = {
    method<&FadingSoundSet::construct>(0x4fed90, "world::FadingSoundSet::construct"),
    method<&SoundSet::destruct>(0x4fee20, "world::SoundSet::destruct"),
    method<&MobileSoundSet::construct>(0x4fee60, "world::MobileSoundSet::construct"),
    method<&MobileSoundSet::destruct>(0x4fef40, "world::MobileSoundSet::destruct"),
    method<&read_sounds<MobileSoundSet>>(0x4ff000, "world::read_sounds<MobileSoundSet>"),
    method<&inherit_sounds<MobileSoundSet, kSoundsType, kMobileSoundsType>>(0x4ff050, "world::inherit_sounds<MobileSoundSet>"),
    method<&SoundScope::construct>(0x4ff280, "world::SoundScope::construct"),
    method<&SoundScope::element>(0x4ff2e0, "world::SoundScope::element"),
    method<&construct_projectile_reader>(0x50e7c0, "world::construct_projectile_reader"),
    method<&read_sounds<PlacedSoundSet>>(0x50e820, "world::read_sounds<PlacedSoundSet>"),
    method<&PlacedSoundSet::read>(0x50e840, "world::PlacedSoundSet::read"),
    method<&FadingSoundSet::read>(0x50e970, "world::FadingSoundSet::read"),
    method<&SoundSet::read>(0x50e9f0, "world::SoundSet::read"),
    method<&WeaponSoundSet::construct>(0x50ea70, "world::WeaponSoundSet::construct"),
    method<&WeaponSoundSet::destruct>(0x50ead0, "world::WeaponSoundSet::destruct"),
    method<&read_sounds<WeaponSoundSet>>(0x50eb10, "world::read_sounds<WeaponSoundSet>"),
    method<&WeaponSoundSet::read>(0x50eb30, "world::WeaponSoundSet::read"),
    method<&AISoundSet::construct>(0x50eb80, "world::AISoundSet::construct"),
    method<&AISoundSet::destruct>(0x50ec10, "world::AISoundSet::destruct"),
    method<&read_sounds<AISoundSet>>(0x50eca0, "world::read_sounds<AISoundSet>"),
    method<&AISoundSet::read>(0x50ecc0, "world::AISoundSet::read"),
    method<&CollisionSounds::read>(0x50ed10, "world::CollisionSounds::read"),
    method<&SoundSet::take>(0x50f200, "world::SoundSet::take"),
    method<&SoundSet::has_starts>(0x50f280, "world::SoundSet::has_starts"),
    method<&SoundSet::has_ends>(0x50f2b0, "world::SoundSet::has_ends"),
    method<&SoundSet::has_ends_too>(0x50f2e0, "world::SoundSet::has_ends_too"),
    method<&PlacedSoundSet::inherit>(0x50f340, "world::PlacedSoundSet::inherit"),
    method<&SoundSet::inherit>(0x50f3c0, "world::SoundSet::inherit"),
    method<&destroy_reader<PlacedSoundSet>>(0x50f530, "world::destroy_reader<PlacedSoundSet>"),
    method<&WeaponSoundSet::inherit>(0x50f630, "world::WeaponSoundSet::inherit"),
    method<&destroy_reader<WeaponSoundSet>>(0x50f6a0, "world::destroy_reader<WeaponSoundSet>"),
    method<&inherit_sounds<AISoundSet, kSoundsType, kAISoundsType>>(0x50f7c0, "world::inherit_sounds<AISoundSet>"),
    method<&AISoundSet::inherit>(0x50f7f0, "world::AISoundSet::inherit"),
    method<&CollisionSounds::inherit>(0x50f840, "world::CollisionSounds::inherit"),
    method<&destroy_reader<AISoundSet>>(0x50f8b0, "world::destroy_reader<AISoundSet>"),
    method<&read_enabled_bone>(0x50f8e0, "world::read_enabled_bone"),
};
}
std::vector<std::span<const port::Binding>> sound_bindings() { return {kSets}; }
} // namespace xmn::world
