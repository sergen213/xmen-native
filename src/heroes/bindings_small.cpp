// The small functions of the virtual tables of the world and the game, which have one of a few forms: a value, a field, a part of the
// object, a function of the whole object called through one of its parts, a destructor that only calls the one of the class before.
#include "heroes/bindings.h"
#include "zge/math.h"
#include "zge/memory.h"
#include "zge/runtime_types.h"
#include "world/sound_slot.h"
#include "zge/physics_memory.h"
#include <strings.h>
#include <utility>
#include "zge/bind.h"
#include "havok/memory.h"
#include "world/physics_original.h"
#include "heroes/hero_parts.h"

namespace xmn::heroes {
namespace {
using port::addr;
using port::function;
using port::function_std;
using port::method;

template <addr Value> uint32_t value(void*) { return guest::ref<uint32_t>(Value); }
template <addr Value> zge::x87 camera_number(void*) { return guest::ref<float>(Value); }
template <uint32_t Result, class... Arguments> uint32_t constant(void*, Arguments...) { return Result; }
template <uint32_t Offset> uint32_t field(const uint8_t* object) { return guest::ref<uint32_t>(guest::to_guest(object) + Offset); }
template <uint32_t Offset> zge::x87 number_field(const uint8_t* object) { return guest::ref<float>(guest::to_guest(object) + Offset); }
template <uint32_t Offset> uint32_t part_of(const uint8_t* object) { return guest::to_guest(object) + Offset; }
// A virtual function of a part of an object: the object begins Back bytes before it. The original jumps there.
template <uint32_t Back, addr Target, class... Arguments> uint32_t of_whole(uint8_t* part, Arguments... a) {
    port::call_at_depth(0);
    return port::Original<uint32_t(void*, Arguments...)>{"xmen", Target, port::Convention::Thiscall}(part - Back, a...);
}
// Destructors with the flag "give the memory back".
template <addr Table> void* delete_as(void* object, uint32_t release) {
    guest::ref<uint32_t>(guest::to_guest(object)) = Table;
    if (release & 1) zge::operator_delete(object);
    return object;
}
template <addr Destruct> void* destroy_by(void* object, uint32_t release) {
    port::call_at_depth(4);
    port::Original<void(void*)>{"xmen", Destruct, port::Convention::Thiscall}(object);
    if (release & 1) zge::operator_delete(object);
    return object;
}
template <addr Table, addr Destruct> void* destroy_as(void* object, uint32_t release) {
    guest::ref<uint32_t>(guest::to_guest(object)) = Table;
    return destroy_by<Destruct>(object, release);
}

// Forwarders: to a virtual function of the object, or of one of its parts.
template <uint32_t Slot, class... Arguments> uint32_t virtual_slot(void* object, Arguments... a) {
    port::call_at_depth(0);
    return port::virtual_call<uint32_t>(object, Slot, a...);
}
template <int32_t Part, uint32_t Slot, class... Arguments> uint32_t part_slot(uint8_t* object, Arguments... a) {
    port::call_at_depth(0);
    return port::virtual_call<uint32_t>(object + Part, Slot, a...);
}
template <int32_t Part, uint32_t Slot, class... Arguments> zge::x87 part_number(uint8_t* object, Arguments... a) { // the same with a number as result
    port::call_at_depth(0);
    return port::virtual_call<zge::x87>(object + Part, Slot, a...);
}
// The same with a second argument that the slot wants and its caller does not have.
template <int32_t Part, uint32_t Slot> uint32_t part_slot_without(uint8_t* object, uint32_t a) {
    port::call_at_depth(12);                       // two arguments and the return address, as the original pushes them
    return port::virtual_call<uint32_t>(object + Part, Slot, a, 0);
}
// Fields.
template <uint32_t Offset, uint32_t Value, class... Arguments> void set_to(uint8_t* object, Arguments...) { guest::ref<uint32_t>(guest::to_guest(object) + Offset) = Value; }
template <uint32_t Offset> void store(uint8_t* object, uint32_t v) { guest::ref<uint32_t>(guest::to_guest(object) + Offset) = v; }
template <uint32_t Offset> uint32_t exchange(uint8_t* object, uint32_t v) { return std::exchange(guest::ref<uint32_t>(guest::to_guest(object) + Offset), v); }
template <addr Place> void store_global(uint32_t v) { guest::ref<uint32_t>(Place) = v; }
template <uint32_t Offset> uint32_t is_set(const uint8_t* object) { return field<Offset>(object) != 0; }
template <uint32_t Pointer, uint32_t Offset> uint32_t field_of(const uint8_t* object) { return guest::ref<uint32_t>(field<Pointer>(object) + Offset); }
template <uint32_t Pointer, uint32_t Offset> zge::x87 number_of(const uint8_t* object) { return guest::ref<float>(field<Pointer>(object) + Offset); }

// A number of the entity of the object, or the usual one without it; `part` lies Part bytes into the object that has the entity.
constexpr addr kEntityObject = 0x4128d0, kUsualNumber = 0x80099c;
template <uint32_t Part> zge::x87 entity_number(uint8_t* part) {
    const addr o = port::Original<addr(void*)>{"xmen", kEntityObject, port::Convention::Thiscall}(part - Part);
    return guest::ref<float>(o ? o + 0xcc : kUsualNumber);
}
void release(uint32_t what) { if (what) zge::engine_heap().release(guest::ptr(what)); }
template <uint32_t Offset> void release_field(const uint8_t* object) { zge::engine_heap().release(guest::ptr(field<Offset>(object))); }

// The readers of the sets of sounds in XML: what was read is added to the reader's list, when it is a set of the right kind.
constexpr addr kSetXml = 0x825b34;                 // its type
template <addr Kind, addr Add> void add_to_set(uint8_t* reader, void* read) {
    void* const set = zge::dynamic_cast_to(read, kSetXml, Kind);
    if (!set) return;
    port::call_at_depth(4);
    port::Original<void(void*, void*)>{"xmen", Add, port::Convention::Thiscall}(reader + 4, set);
}

// A slot that hands the call on to a slot of another part of the same object, Offset bytes on.
template <int32_t Offset, uint32_t Slot, class... Arguments> uint32_t of_part(uint8_t* part, Arguments... a) {
    port::call_at_depth(0);
    return port::virtual_call<uint32_t>(part + Offset, Slot, a...);
}
template <uint32_t Slot, uint32_t Then> void one_after_another(void* object) {
    port::virtual_call<void>(object, Slot);
    port::virtual_call<void>(object, Then);
}
template <addr Add> void add_to_fading_set(uint8_t* reader, void* read) {
    constexpr addr kFadingType = 0x8231d4;
    auto* const from = static_cast<uint8_t*>(zge::dynamic_cast_to(read, kSetXml, kFadingType));
    if (!from) return;
    port::call_at_depth(4);
    port::Original<void(void*, void*)>{"xmen", Add, port::Convention::Thiscall}(reader + 4, from);
    for (const uint32_t at : {0x2cu, 0x30u}) guest::ref<uint32_t>(guest::to_guest(reader) + 4 + at) = guest::ref<uint32_t>(guest::to_guest(from) + at);
}
// The reader of a set of sounds of an object, or of one that fades.
void* destroy_set_reader(void* reader, uint32_t release) {
    const addr at = guest::to_guest(reader);
    guest::ref<uint32_t>(at + 4) = 0x7ac244;
    for (const uint32_t sound : {0x28u, 0x20u, 0x18u, 0x10u, 0x8u}) xmn::world::NamedSound::destruct(guest::ptr<xmn::world::NamedSound>(at + sound));
    guest::ref<uint32_t>(at) = 0x7b8dec;
    if (release & 1) zge::operator_delete(reader);
    return reader;
}
void* destroy_attack_broadcaster(uint8_t* broadcaster, uint32_t release) {
    const addr at = guest::to_guest(broadcaster);
    guest::ref<uint32_t>(at) = 0x7cb31c;
    guest::ref<zge::PhysicsArray<uint32_t>>(at + 4).free(); // of the physics' memory
    if (release & 1) zge::operator_delete(broadcaster);
    return broadcaster;
}
void no_velocity(void*, uint32_t, uint32_t, uint32_t* to) { to[0] = to[1] = to[2] = to[3] = 0; }
zge::x87 hundred(void*, uint32_t) { return 100.0f; }
void midpoint_of_edge(const uint8_t* edge, float* to) {
    static const float kHalf = 0.5f;
    const float* const ends = guest::ptr<const float>(guest::to_guest(edge) + 0x30); // start, end: 4 numbers each
    for (uint32_t i = 0; i < 3; ++i) to[i] = float((zge::x87(ends[4 + i]) - ends[i]) * kHalf + ends[i]);
}
// What the XML of a director calls a layer of collisions.
uint32_t collision_layer_of(void*, const char* name, uint32_t* to) {
    struct Layer { const char* name; uint32_t layer; };
    static constexpr Layer kLayers[] = {{"Static", 1}, {"Dynamic", 2}, {"Keyframed", 1}, {"Particle", 3}, {"PlayerTerrain", 7}, {"AITerrain", 8},
        {"CameraTerrain", 9}, {"PlayerAndAITerrain", 10}};
    for (const Layer& l : kLayers)
        if (!strcasecmp(l.name, name)) {
            *to = l.layer;
            return 1;
        }
    return 0;
}

// ---- deleting destructors that only the table of an object leads to
// The reader of a hero's sounds: the sounds it fills follow it.
template <void (*Destroy)(addr)> void* destroy_hero_reader(void* reader, uint32_t release) {
    const addr at = guest::to_guest(reader);
    Destroy(at + 4);
    guest::ref<uint32_t>(at) = 0x7b8dec;
    if (release & 1) zge::operator_delete(reader);
    return reader;
}
// The same, asked through the object's second table, which begins four bytes further.
template <void (*Destroy)(addr)> void* destroy_hero_reader_part(void* part, uint32_t release) {
    return destroy_hero_reader<Destroy>(guest::ptr(guest::to_guest(part) - 4), release);
}
void destroy_named_sound(addr at) { xmn::world::NamedSound::destruct(guest::ptr<xmn::world::NamedSound>(at)); }
void* destroy_character_sounds(void* sounds, uint32_t release) {
    const addr at = guest::to_guest(sounds);
    destroy_named_sound(at + 0x14);
    guest::ref<uint32_t>(at) = 0x7b8e00;
    destroy_named_sound(at + 4);
    if (release & 1) zge::operator_delete(sounds);
    return sounds;
}
void* destroy_bamf_sounds(void* sounds, uint32_t release) {
    const addr at = guest::to_guest(sounds);
    destroy_named_sound(at + 0x34);
    guest::ref<uint32_t>(at) = 0x7ac244;
    for (const uint32_t sound : {0x24u, 0x1cu, 0x14u, 0xcu, 4u}) destroy_named_sound(at + sound);
    if (release & 1) zge::operator_delete(sounds);
    return sounds;
}
// The collectors of the physics.
void* destroy_all_ray_hits(void* collector, uint32_t release) {
    struct AllHits { uint32_t table, unknown_04[3]; addr hits; uint32_t count, capacity; };
    AllHits* const c = static_cast<AllHits*>(collector);
    c->table = 0x7bba50;
    if (int32_t(c->capacity) >= 0) havok::release_chunk(c->hits, (c->capacity & 0x3fffffff) * 48, 0x14);
    c->table = 0x7bba20;
    if (release & 1) zge::operator_delete(collector);
    return collector;
}
void* destroy_point_collector(void* collector, uint32_t release) {
    guest::ref<uint32_t>(guest::to_guest(collector)) = 0x7ab528;
    if (release & 1) havok::release_chunk(guest::to_guest(collector), 8, 0x1c);
    return collector;
}
void* destroy_iceman_phantom(void* phantom, uint32_t release) { // a box phantom of the physics with its own table
    port::call_at_depth(4);
    world::original::destruct_box_phantom(phantom);
    if (release & 1) havok::release_chunk(guest::to_guest(phantom), guest::ref<uint16_t>(guest::to_guest(phantom) + 4), 0x2e);
    return phantom;
}

constexpr port::Binding kSmall[] = {
    method<&destroy_all_ray_hits>(0x52c9f0, "heroes::hkAllRayHitCollector::destroy"),
    method<&destroy_iceman_phantom>(0x5d0630, "heroes::xmenIcemanAabbPhantom::destroy"),
    method<&destroy_point_collector>(0x58bd40, "heroes::hkCdPointCollector::destroy"),
    method<&delete_as<0x7bba20>>(0x5d2560, "heroes::hkRayHitCollector::destroy"),
    method<&destroy_hero_reader_part<&destroy_iceman_sounds>>(0x5d2410, "heroes::Sound::SetIcemanXMLReader::destroy_part"),
    method<&destroy_hero_reader<&destroy_iceman_sounds>>(0x5d3e70, "heroes::Sound::SetIcemanXMLReader::destroy"),
    method<&destroy_character_sounds>(0x5d6b80, "heroes::Sound::SetCharacter::destroy"),
    method<&destroy_bamf_sounds>(0x5d6ef0, "heroes::Sound::SetNightcrawler::Bamf::destroy"),
    method<&destroy_hero_reader_part<&destroy_nightcrawler_sounds>>(0x5d7000, "heroes::Sound::SetNightcrawlerXMLReader::destroy_part"),
    method<&destroy_hero_reader<&destroy_nightcrawler_sounds>>(0x5d8650, "heroes::Sound::SetNightcrawlerXMLReader::destroy"),
    method<&destroy_hero_reader_part<&destroy_wolverine_sounds>>(0x5daae0, "heroes::Sound::SetWolverineXMLReader::destroy_part"),
    method<&destroy_hero_reader<&destroy_wolverine_sounds>>(0x5dbd10, "heroes::Sound::SetWolverineXMLReader::destroy"),
    method<&of_part<0x1cc, 13, uint32_t>>(0x560190, "heroes::xmenStorm::add_hit_listener"),
    method<&of_part<0x1cc, 14, uint32_t>>(0x5601a0, "heroes::xmenStorm::remove_hit_listener"),
    method<&of_part<0x1cc, 11, uint32_t>>(0x5601b0, "heroes::xmenStorm::tell_hit"),
    method<&of_part<-0x74, 30, uint32_t>>(0x560670, "heroes::xmenStorm::slot_30_from_0x74"),
    method<&of_part<0xb4, 1>>(0x5cc870, "heroes::xmenMobile::slot_10"),
    method<&of_part<0, 48>>(0x5d4ba0, "heroes::xmenIceman::slot_49"),
    method<&one_after_another<2, 18>>(0x5e2c90, "heroes::xmenNightcrawlerTeleportAttackTargetList::slot_15"),
    method<&add_to_fading_set<0x50f200>>(0x5d6ae0, "world::SetFaderXmlReader::add@5d6ae0"),
    method<&add_to_fading_set<0x50f3c0>>(0x5d6b30, "world::SetFaderXmlReader::add@5d6b30"),
    method<&destroy_set_reader>(0x5cdec0, "heroes::Sound::SetObjXMLReader::destroy"),
    method<&destroy_attack_broadcaster>(0x5cf820, "heroes::AttackBroadCaster::destroy"),
    method<&no_velocity>(0x555e30, "heroes::xmenMobile::no_velocity"),
    method<&hundred>(0x5cfe10, "heroes::hundred"),
    method<&midpoint_of_edge>(0x5dff90, "heroes::xmenTeleportTargetFixedEdge::midpoint"),
    method<&collision_layer_of>(0x5e4ba0, "heroes::collision_layer_of"),
    method<&entity_number<0x4bc>>(0x527690, "world::xmenAIEntity::entity_number@527690"),
    method<&entity_number<0x80>>(0x4fad40, "world::xmenMobile::entity_number@4fad40"),
    method<&release_field<0xcfc>>(0x5cc6f0, "heroes::xmenIceman::release_cfc"),
    function_std<&release>(0x5275c0, "world::xmenAIEntity::release_argument"),
    method<&is_set<0x3fc>>(0x4cf180, "world::xmenDamageable::slot_1@4cf180"),
    function<&store_global<0x8c3b0c>>(0x4d9460, "world::unnamed::at_4d9460@4d9460"),
    method<&of_whole<0u, 0x4dadb0>>(0x4dafa0, "world::unnamed::at_4dafa0@4dafa0"),
    method<&set_to<0x2804, 0x0u>>(0x4df5b0, "world::xmenTuningTable::slot_5@4df5b0"),
    method<&field_of<0x220, 0x30>>(0x4eea20, "world::xmenAISpawn::slot_51@4eea20"),
    method<&virtual_slot<30>>(0x4f47e0, "world::xmenTarget::slot_31@4f47e0"),
    method<&virtual_slot<5>>(0x4f4810, "world::xmenTarget::slot_11@4f4810"),
    method<&of_whole<0xffffffccu, 0x4cef70, uint32_t>>(0x4f4890, "world::xmenTarget::slot_3@4f4890"),
    method<&of_whole<0xffffffccu, 0x4cef80, uint32_t, uint32_t>>(0x4f48a0, "world::xmenTarget::slot_4@4f48a0"),
    method<&exchange<0x5a4>>(0x4fa4d0, "world::xmenMobile::slot_24@4fa4d0"),
    method<&of_whole<0xffffff4cu, 0x4cef70, uint32_t>>(0x4fa740, "world::xmenMobile::slot_3@4fa740"),
    method<&of_whole<0xffffff4cu, 0x4cef80, uint32_t, uint32_t>>(0x4fa750, "world::xmenMobile::slot_4@4fa750"),
    method<&exchange<0x6c8>>(0x4fa880, "world::xmenMobile::slot_52@4fa880"),
    method<&exchange<0x6cc>>(0x4fa8a0, "world::xmenMobile::slot_53@4fa8a0"),
    method<&field_of<0x220, 0x7b4>>(0x5004d0, "world::xmenMobSpawn::slot_51@5004d0"),
    method<&virtual_slot<79, uint32_t>>(0x51f410, "world::xmenAIEntity::slot_41@51f410"),
    method<&number_of<0x4d0, 0xe4>>(0x527500, "world::xmenAIEntity::slot_74@527500"),
    method<&field_of<0x4d0, 0x388>>(0x527510, "world::xmenAIEntity::slot_82@527510"),
    method<&field_of<0x460, 0x3ac>>(0x527530, "world::xmenAIEntity::slot_10@527530"),
    method<&store<0x7e4>>(0x527600, "world::xmenAIEntity::slot_119@527600"),
    method<&set_to<0x14, 0x1u>>(0x52fa60, "world::xmenAIAction_MeleeAttack::slot_12@52fa60"),
    method<&set_to<0xd0, 0x1u>>(0x53a210, "world::xmenProjectileWeaponAIComponent::slot_6@53a210"),
    method<&of_whole<0xfffffff4u, 0x4cef70, uint32_t>>(0x550110, "world::xmenFireRaptor::slot_3@550110"),
    method<&virtual_slot<34, uint32_t>>(0x589a00, "heroes::xmenCmdNc::slot_35@589a00"),
    method<&part_number<40, 2, uint32_t>>(0x5cfe20, "heroes::xmenCharacter::slot_55@5cfe20"),
    method<&set_to<0x8, 0x0u, uint32_t>>(0x5d5950, "heroes::xmenNcTargetIndicatorManager::slot_1@5d5950"),
    method<&virtual_slot<2>>(0x5d5df0, "heroes::xmenAITargetList::slot_15@5d5df0"),
    method<&of_whole<0u, 0x5cc580, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t>>(0x5d87a0, "heroes::xmenNightcrawler::slot_26@5d87a0"),
    method<&add_to_set<0x825b98, 0x608380>>(0x4ff020, "world::SetMobileXmlReader::add@4ff020"),
    method<&add_to_set<0x825b74, 0x50f180>>(0x50f150, "world::SetProjectileXmlReader::add@50f150"),
    method<&add_to_set<0x825b74, 0x50f340>>(0x50f310, "world::SetProjectileXmlReader::add@50f310"),
    method<&add_to_set<0x8275ec, 0x50f590>>(0x50f560, "world::SetWeaponXmlReader::add@50f560"),
    method<&add_to_set<0x8275ec, 0x50f630>>(0x50f600, "world::SetWeaponXmlReader::add@50f600"),
    method<&add_to_set<0x827634, 0x50f700>>(0x50f6d0, "world::SetAIXmlReader::add@50f6d0"),
    method<&add_to_set<0x8231b8, 0x50f200>>(0x5cde60, "world::SetObjXmlReader::add@5cde60"),
    method<&add_to_set<0x8231b8, 0x50f3c0>>(0x5cde90, "world::SetObjXmlReader::add@5cde90"),
    method<&add_to_set<0x82e684, 0x607fe0>>(0x5d23b0, "world::SetIcemanXmlReader::add@5d23b0"),
    method<&add_to_set<0x82e684, 0x608170>>(0x5d23e0, "world::SetIcemanXmlReader::add@5d23e0"),
    method<&add_to_set<0x82e930, 0x5d6c30>>(0x5d6c00, "world::SetBamfXmlReader::add@5d6c00"),
    method<&add_to_set<0x82e930, 0x5d6cd0>>(0x5d6ca0, "world::SetBamfXmlReader::add@5d6ca0"),
    method<&add_to_set<0x82ea40, 0x607d50>>(0x5d6fa0, "world::SetNightcrawlerXmlReader::add@5d6fa0"),
    method<&add_to_set<0x82ea40, 0x607db0>>(0x5d6fd0, "world::SetNightcrawlerXmlReader::add@5d6fd0"),
    method<&add_to_set<0x82eadc, 0x5db9e0>>(0x5db9b0, "world::SetWolverineXmlReader::add@5db9b0"),
    method<&add_to_set<0x82eadc, 0x5dbb60>>(0x5dbb30, "world::SetWolverineXmlReader::add@5dbb30"),
    method<&constant<0, uint32_t, uint32_t, uint32_t>>(0x4c8540, "world::VFXAttache::slot_9"),
    method<&delete_as<0x7fbde4>>(0x4c92a0, "world::IXBoxMaterial::destroy"),
    method<&destroy_by<0x4cb9b0>>(0x4cba10, "world::xmenCameraBehavior::destroy"),
    method<&delete_as<0x7ab5a0>>(0x4cd690, "world::hkCharacterProxyListener::destroy"),
    method<&destroy_by<0x4d0620>>(0x4d06a0, "world::xmenDamageable::destroy"),
    method<&constant<0x54>>(0x4d4d70, "world::xmenTeleportAttackBehavior::slot_14"),
    method<&value<0x8249e4>>(0x4da750, "world::xmenPlayerSpawn::slot_9"),
    method<&delete_as<0x7b5a94>>(0x4df540, "world::xmenTuningTable::destroy"),
    method<&constant<0xa00>>(0x4df580, "world::xmenTuningTable::slot_1"),
    method<&of_whole<0xc, 0x4e2c20, uint32_t>>(0x4e2c80, "world::GameXmlLoader::destroy_from_0xc"),
    method<&value<0x8252a0>>(0x4eeb50, "world::xmenAISpawn::slot_9"),
    method<&of_whole<0x28, 0x4eec90, uint32_t>>(0x4eeb70, "world::delete_enemy_spawner_from_0x28"),
    method<&constant<0x8c8e68>>(0x4eebd0, "world::xmenSpawnManagerGeomQueueEntry_VxmenAISpawn::slot_1"),
    method<&delete_as<0x7b75e8>>(0x4ef550, "world::hkEntityListener::destroy"),
    method<&value<0x8254cc>>(0x4f0a50, "world::xmenAnimLight::slot_9"),
    method<&value<0x8254ec>>(0x4f1030, "world::xmenAnimObj::slot_9"),
    method<&destroy_by<0x4f19a0>>(0x4f1a40, "world::xmenAttackDataManager::destroy"),
    method<&destroy_by<0x4f3100>>(0x4f31a0, "world::xmenAttackReactionDataManager::destroy"),
    method<&value<0x826d30>>(0x4f3fe0, "world::xmenTriggerCamera::slot_9"),
    method<&value<0x8cb250>>(0x4f3ff0, "world::xmenTriggerCamera::slot_10"),
    method<&of_whole<0x28, 0x4f4000, uint32_t>>(0x4f40d0, "world::xmenTriggerCamera::slot_2"),
    method<&delete_as<0x7b7f94>>(0x4f4110, "world::xmenButtonInterface::destroy"),
    method<&value<0x82564c>>(0x4f4740, "world::xmenButton::slot_9"),
    method<&part_slot_without<0xa4, 16>>(0x4f47b0, "world::Target::change_pool"),
    method<&part_slot_without<0xa4, 4>>(0x4f4860, "world::Target::set_most"),
    method<&part_slot<0x34, 11, uint32_t>>(0x4f48d0, "world::unnamed::at_4f48d0"),
    method<&part_slot<0xc, 11, uint32_t>>(0x54f830, "world::unnamed::at_54f830"),
    method<&part_slot<0xc, 1>>(0x4f63e0, "world::unnamed::at_4f63e0"),
    method<&of_whole<0x78, 0x4f4a30, uint32_t>>(0x4f4760, "world::Button::destroy_from_0x78"),
    method<&of_whole<0x4b0, 0x4f4a30, uint32_t>>(0x4f4770, "world::Button::destroy_from_0x4b0"),
    method<&of_whole<0x4b4, 0x4f4a30, uint32_t>>(0x4f4780, "world::Button::destroy_from_0x4b4"),
    method<&camera_number<0x8009d8>>(0x4f4a50, "world::xmenDynamic::slot_21"),
    method<&of_whole<0xa0, 0x4f4b70, uint32_t>>(0x4f4b60, "world::ForceArea::destroy_from_0xa0"),
    method<&value<0x825800>>(0x4f57a0, "world::xmenCloth::slot_9"),
    method<&value<0x82581c>>(0x4f6470, "world::xmenDestructible::slot_9"),
    method<&value<0x825878>>(0x4f7b40, "world::xmenDynamic::slot_9"),
    method<&of_whole<0x4, 0x4f7be0, uint32_t>>(0x4f7bd0, "world::BodyListener::destroy_from_0x4"),
    method<&value<0x8258b0>>(0x4f8a60, "world::xmenEmitter::slot_9"),
    method<&value<0x8258d0>>(0x4f8b50, "world::xmenEnableSplineTriggerCamera::slot_9"),
    method<&of_whole<0x28, 0x4f8b70, uint32_t>>(0x4f8c80, "world::SplineTrigger::destroy_from_0x28"),
    method<&value<0x825970>>(0x4f9420, "world::xmenFunction::slot_9"),
    method<&value<0x825994>>(0x4fa170, "world::xmenGlobals::slot_9"),
    method<&value<0x8259cc>>(0x4fa260, "world::xmenMobile::slot_9@4fa260"),
    method<&field<0x52c>>(0x4fa2a0, "world::xmenMobile::slot_28"),
    method<&field<0x53c>>(0x4fa510, "world::xmenMobile::slot_26"),
    method<&field<0x530>>(0x4fa520, "world::xmenMobile::slot_37"),
    method<&field<0x5a8>>(0x4fa590, "world::xmenMobile::slot_38"),
    method<&number_field<0x644>>(0x4fa670, "world::xmenMobile::slot_46"),
    method<&number_field<0x538>>(0x4fa680, "world::xmenMobile::slot_62"),
    method<&part_of<0xb4>>(0x4fa760, "world::xmenMobile::slot_9@4fa760"),
    method<&number_field<0x648>>(0x4fa7f0, "world::xmenMobile::slot_48"),
    method<&number_field<0x650>>(0x4fa850, "world::xmenMobile::slot_50"),
    method<&of_whole<0x74, 0x4fe4c0, uint32_t>>(0x4fe330, "world::Mobile::destroy_from_0x74"),
    method<&of_whole<0x78, 0x4fe4c0, uint32_t>>(0x4fe340, "world::Mobile::destroy_from_0x78"),
    method<&of_whole<0x7c, 0x4fa320, uint32_t, uint32_t>>(0x4fe350, "world::Mobile::message_from_0x7c"),
    method<&of_whole<0x80, 0x4fe4c0, uint32_t>>(0x4fe360, "world::Mobile::destroy_from_0x80"),
    method<&delete_as<0x7b8dec>>(0x4fed70, "world::Sound::SetXML::destroy"),
    method<&of_whole<0x4, 0x4ff340, uint32_t>>(0x4ff080, "world::Sound::SetMobileXMLReader::slot_0@4ff080"),
    method<&of_whole<0x30, 0x4ff340, uint32_t>>(0x4ff090, "world::Sound::SetMobileXMLReader::slot_0@4ff090"),
    method<&of_whole<0x2c, 0x4ff320, uint32_t>>(0x4ff0a0, "world::Sound::SetMobile::slot_0"),
    method<&destroy_by<0x4fef40>>(0x4ff320, "world::Sound::SetMobile::destroy"),
    method<&value<0x825c04>>(0x500400, "world::xmenMobSpawn::slot_9"),
    method<&of_whole<0x28, 0x5004f0, uint32_t>>(0x5004e0, "world::delete_mobile_spawner_from_0x28"),
    method<&constant<0x8ca97c>>(0x500700, "world::xmenSpawnManagerGeomQueueEntry_VxmenMobSpawn::slot_1"),
    method<&camera_number<0x800a88>>(0x5018f0, "world::xmenObjectiveScenePointRadarBlip::slot_4"),
    method<&value<0x825cd0>>(0x502960, "world::xmenObjectiveManager::slot_9"),
    method<&value<0x826af8>>(0x504200, "world::xmenOob180Trigger::slot_9"),
    method<&of_whole<0x28, 0x5042c0, uint32_t>>(0x5042b0, "world::EdgeTrigger::destroy_from_0x28"),
    method<&value<0x826b1c>>(0x504a50, "world::xmenPickup::slot_9"),
    method<&of_whole<0x28, 0x504ad0, uint32_t>>(0x504a70, "world::Pickup::destroy_from_0x28"),
    method<&value<0x826b3c>>(0x504ea0, "world::xmenPointSound::slot_9"),
    method<&value<0x826b8c>>(0x505b60, "world::Relay::slot_9"),
    method<&value<0x826ba4>>(0x505f70, "world::xmenSensor::slot_9"),
    method<&value<0x826ba8>>(0x505f90, "world::xmenAlarm::slot_9"),
    method<&delete_as<0x7b9848>>(0x507140, "world::zenDeletionListener::destroy"),
    method<&value<0x826c04>>(0x507ee0, "world::xmenSpawnManager::slot_9"),
    method<&value<0x8cb22c>>(0x507ef0, "world::xmenSpawnManager::slot_10"),
    method<&of_whole<0x28, 0x507f90, uint32_t>>(0x507f00, "world::xmenSpawnManager::slot_0"),
    method<&destroy_by<0x507f10>>(0x507f90, "world::xmenSpawnManager::destroy"),
    method<&constant<0x2, uint32_t>>(0x5080e0, "world::xmenStateMachine::slot_1"),
    method<&delete_as<0x7b9964>>(0x5080f0, "world::xmenStateMachine::destroy"),
    method<&of_whole<0x78, 0x508510, uint32_t>>(0x508230, "world::xmenTarget::slot_0"),
    method<&value<0x826c28>>(0x508240, "world::xmenTarget::slot_9"),
    method<&value<0x8cb230>>(0x508250, "world::xmenTarget::slot_10"),
    method<&of_whole<0x520, 0x508d10, uint32_t>>(0x508b10, "world::TargetableDestructible::destroy_from_0x520"),
    method<&of_whole<0x524, 0x508d10, uint32_t>>(0x508b20, "world::TargetableDestructible::destroy_from_0x524"),
    method<&value<0x826ca0>>(0x50ab70, "world::xmenTrigger::slot_9"),
    method<&of_whole<0x28, 0x50ad20, uint32_t>>(0x50ab90, "world::Trigger::destroy_from_0x28"),
    method<&value<0x826d34>>(0x50b0b0, "world::xmenTriggerDeathPlane::slot_9"),
    method<&of_whole<0x28, 0x50b160, uint32_t>>(0x50b150, "world::DeathTrigger::destroy_from_0x28"),
    method<&value<0x826d5c>>(0x50b2c0, "world::xmenTriggerDoor::slot_9"),
    method<&of_whole<0x28, 0x50b380, uint32_t>>(0x50b370, "world::DoorTrigger::destroy_from_0x28"),
    method<&value<0x826d80>>(0x50bde0, "world::xmenTriggerHurt::slot_9"),
    method<&of_whole<0x28, 0x50be80, uint32_t>>(0x50be00, "world::HurtTrigger::destroy_from_0x28"),
    method<&value<0x826da4>>(0x50bee0, "world::xmenTriggerLevel::slot_9"),
    method<&of_whole<0x28, 0x50bf00, uint32_t>>(0x50bf80, "world::LevelTrigger::destroy_from_0x28"),
    method<&value<0x826dc8>>(0x50c0d0, "world::xmenTriggerNotify::slot_9"),
    method<&of_whole<0x28, 0x50c0f0, uint32_t>>(0x50c170, "world::NotifyTrigger::destroy_from_0x28"),
    method<&value<0x826dec>>(0x50c600, "world::xmenTriggerTeleport::slot_9"),
    method<&of_whole<0x28, 0x50c8a0, uint32_t>>(0x50c620, "world::TeleportTrigger::destroy_from_0x28"),
    method<&destroy_by<0x50ec10>>(0x50ec80, "world::Sound::SetAI::destroy"),
    method<&of_whole<0x4, 0x50f530, uint32_t>>(0x50edd0, "world::destroy_reader<PlacedSoundSet>_from_0x4"),
    method<&of_whole<0x4, 0x50f8b0, uint32_t>>(0x50ede0, "world::destroy_reader<AISoundSet>_from_0x4"),
    method<&of_whole<0x30, 0x50f8b0, uint32_t>>(0x50edf0, "world::destroy_reader<AISoundSet>_from_0x30"),
    method<&of_whole<0x48, 0x50f8b0, uint32_t>>(0x50ee00, "world::destroy_reader<AISoundSet>_from_0x48"),
    method<&of_whole<0x2c, 0x50ec80, uint32_t>>(0x50ee10, "world::Sound::SetAI::slot_0@50ee10"),
    method<&of_whole<0x44, 0x50ec80, uint32_t>>(0x50ee20, "world::Sound::SetAI::slot_0@50ee20"),
    method<&constant<0x7babfc>>(0x519db0, "world::xmenAISightedPlayerEvent::slot_1"),
    method<&constant<0x7bac1c>>(0x519dd0, "world::xmenAILostSightOfPlayerEvent::slot_1"),
    method<&constant<0x7ba4bc>>(0x51f290, "world::xmenAICollisionEvent::slot_1"),
    method<&destroy_as<0x7bb10c, 0x468fe0>>(0x51f2b0, "world::xmenAICollisionEvent::destroy"),
    method<&constant<0x7bb128>>(0x51f2e0, "world::xmenAIContinueComboEvent::slot_1"),
    method<&destroy_as<0x7bb11c, 0x468fe0>>(0x51f300, "world::xmenAIContinueComboEvent::destroy"),
    method<&constant<0x7bb148>>(0x51f330, "world::xmenAIAboutToBeAttackedEvent::slot_1"),
    method<&destroy_as<0x7bb13c, 0x468fe0>>(0x51f350, "world::xmenAIAboutToBeAttackedEvent::destroy"),
    method<&constant<0x7bb1b8>>(0x51ff80, "world::xmenAIAnimAttackCheckEvent::slot_1"),
    method<&constant<0x7bb1d8>>(0x51ffa0, "world::xmenAIAnimVulnerableCheckEvent::slot_1"),
    method<&constant<0x7bb1fc>>(0x520090, "world::xmenAIHitImpactEvent::slot_1"),
    method<&constant<0x8e20964>>(0x5200a0, "world::xmenAIHitImpactEvent::slot_2"),
    method<&constant<0x7bb218>>(0x5200b0, "world::xmenAIReadyToTeleportEvent::slot_1"),
    method<&delete_as<0x7b763c>>(0x522ec0, "world::xmenRagdollCollisionListener::destroy"),
    method<&of_whole<0x78, 0x529f90, uint32_t>>(0x527420, "world::AIEntity::destroy_from_0x78"),
    method<&of_whole<0x4b0, 0x529f90, uint32_t>>(0x527430, "world::AIEntity::destroy_from_0x4b0"),
    method<&of_whole<0x4b4, 0x529f90, uint32_t>>(0x527440, "world::AIEntity::destroy_from_0x4b4"),
    method<&of_whole<0x4b8, 0x529f90, uint32_t>>(0x527450, "world::AIEntity::destroy_from_0x4b8"),
    method<&of_whole<0x4bc, 0x529f90, uint32_t>>(0x527460, "world::AIEntity::destroy_from_0x4bc"),
    method<&value<0x827714>>(0x527470, "world::xmenAIEntity::slot_9"),
    method<&camera_number<0x800944>>(0x527550, "world::xmenStorm::slot_89"),
    method<&field<0x7e4>>(0x5275e0, "world::xmenAIEntity::slot_117"),
    method<&field<0x7e8>>(0x5275f0, "world::xmenAIEntity::slot_118"),
    method<&delete_as<0x7bb9b4>>(0x52b260, "world::AIOperationalRegion::destroy"),
    method<&constant<0x7bbf5c>>(0x52fb10, "world::xmenAIAttackBlockedEvent::slot_1"),
    method<&constant<0x1ab2824>>(0x52fb20, "world::xmenAIAttackBlockedEvent::slot_2"),
    method<&destroy_by<0x468fe0>>(0x530d50, "world::xmenAIAnimAttackCheckEvent::destroy"),
    method<&constant<0x7bc324>>(0x5342c0, "world::xmenAIDamageCompleteEvent::slot_1"),
    method<&value<0x828048>>(0x537470, "world::xmenAIMeleeAttackGroup::slot_9"),
    method<&field<0x474>>(0x537490, "world::xmenAIMeleeAttackGroup::slot_34"),
    method<&constant<0x7bcb40>>(0x5388f0, "world::xmenAIAttackCollisionEvent::slot_1"),
    method<&delete_as<0x7bcce0>>(0x53d7a0, "world::xmenAIMagicAttack::destroy"),
    method<&value<0x82814c>>(0x53e2d0, "world::xmenAIMultMan::slot_9"),
    method<&of_whole<0x78, 0x53e3f0, uint32_t>>(0x53e300, "world::destroy_multiman_from_0x78"),
    method<&of_whole<0x4b0, 0x53e3f0, uint32_t>>(0x53e310, "world::destroy_multiman_from_0x4b0"),
    method<&of_whole<0x4b4, 0x53e3f0, uint32_t>>(0x53e320, "world::destroy_multiman_from_0x4b4"),
    method<&of_whole<0x4b8, 0x53e3f0, uint32_t>>(0x53e330, "world::destroy_multiman_from_0x4b8"),
    method<&of_whole<0x4bc, 0x53e3f0, uint32_t>>(0x53e340, "world::destroy_multiman_from_0x4bc"),
    method<&value<0x828150>>(0x53f060, "world::xmenAISabretooth::slot_9"),
    method<&of_whole<0x78, 0x53f870, uint32_t>>(0x53f080, "world::destroy_sabretooth_from_0x78"),
    method<&of_whole<0x4b0, 0x53f870, uint32_t>>(0x53f090, "world::destroy_sabretooth_from_0x4b0"),
    method<&of_whole<0x4b4, 0x53f870, uint32_t>>(0x53f0a0, "world::destroy_sabretooth_from_0x4b4"),
    method<&of_whole<0x4b8, 0x53f870, uint32_t>>(0x53f0b0, "world::destroy_sabretooth_from_0x4b8"),
    method<&of_whole<0x4bc, 0x53f870, uint32_t>>(0x53f0c0, "world::destroy_sabretooth_from_0x4bc"),
    method<&constant<0x70>>(0x541310, "world::VFXElementInst_Model::slot_14"),
    method<&constant<0x34>>(0x542060, "world::AIBehavior::slot_14"),
    method<&constant<0x44>>(0x547d50, "world::xmenPaceBehavior::slot_14"),
    method<&constant<0x60>>(0x5483e0, "world::xmenAdvanceBehavior::slot_14"),
    method<&constant<0x3c>>(0x548610, "world::xmenAmbushBehavior::slot_14"),
    method<&constant<0x38>>(0x5489a0, "world::VFXElementInst_Action::slot_14"),
    method<&value<0x8286f8>>(0x54a5d0, "world::xmenAIGiantSentinel::slot_9"),
    method<&of_whole<0x78, 0x54aaa0, uint32_t>>(0x54a5f0, "world::GiantSentinel::destroy_from_0x78"),
    method<&of_whole<0x4b0, 0x54aaa0, uint32_t>>(0x54a600, "world::GiantSentinel::destroy_from_0x4b0"),
    method<&of_whole<0x4b4, 0x54aaa0, uint32_t>>(0x54a610, "world::GiantSentinel::destroy_from_0x4b4"),
    method<&of_whole<0x4b8, 0x54aaa0, uint32_t>>(0x54a620, "world::GiantSentinel::destroy_from_0x4b8"),
    method<&of_whole<0x4bc, 0x54aaa0, uint32_t>>(0x54a630, "world::GiantSentinel::destroy_from_0x4bc"),
    method<&value<0x82877c>>(0x54adf0, "world::xmenAISilvSam::slot_9"),
    method<&of_whole<0x78, 0x54afb0, uint32_t>>(0x54ae30, "world::SilverSamurai::destroy_from_0x78"),
    method<&of_whole<0x4b0, 0x54afb0, uint32_t>>(0x54ae40, "world::SilverSamurai::destroy_from_0x4b0"),
    method<&of_whole<0x4b4, 0x54afb0, uint32_t>>(0x54ae50, "world::SilverSamurai::destroy_from_0x4b4"),
    method<&of_whole<0x4b8, 0x54afb0, uint32_t>>(0x54ae60, "world::SilverSamurai::destroy_from_0x4b8"),
    method<&of_whole<0x4bc, 0x54afb0, uint32_t>>(0x54ae70, "world::SilverSamurai::destroy_from_0x4bc"),
    method<&value<0x82879c>>(0x54b510, "world::xmenAIFSerpent::slot_9"),
    method<&of_whole<0x78, 0x54b880, uint32_t>>(0x54b570, "world::FireSerpent::destroy_from_0x78"),
    method<&of_whole<0x4b0, 0x54b880, uint32_t>>(0x54b580, "world::FireSerpent::destroy_from_0x4b0"),
    method<&of_whole<0x4b4, 0x54b880, uint32_t>>(0x54b590, "world::FireSerpent::destroy_from_0x4b4"),
    method<&of_whole<0x4b8, 0x54b880, uint32_t>>(0x54b5a0, "world::FireSerpent::destroy_from_0x4b8"),
    method<&of_whole<0x4bc, 0x54b880, uint32_t>>(0x54b5b0, "world::FireSerpent::destroy_from_0x4bc"),
    method<&value<0x8287c0>>(0x54d960, "world::xmenTurret::slot_9"),
    method<&of_whole<0x520, 0x54df40, uint32_t>>(0x54d980, "world::Turret::destroy_from_0x520"),
    method<&of_whole<0x524, 0x54df40, uint32_t>>(0x54d990, "world::Turret::destroy_from_0x524"),
    method<&part_of<0x1cc>>(0x5601c0, "heroes::xmenStorm::slot_9@5601c0"),
    method<&value<0x828db0>>(0x560650, "heroes::xmenStorm::slot_9@560650"),
    method<&of_whole<0x74, 0x561520, uint32_t>>(0x5606c0, "world::Storm::destroy_from_0x74"),
    method<&of_whole<0x78, 0x561520, uint32_t>>(0x5606d0, "world::Storm::destroy_from_0x78"),
    method<&value<0x828dcc>>(0x5618a0, "heroes::xmenStormSpawn::slot_9"),
    method<&delete_as<0x7c21d8>>(0x56dbb0, "heroes::VortexItem::destroy"),
    method<&of_whole<0x4, 0x5798e0, uint32_t>>(0x5792a0, "heroes::MemoryBank::destroy_from_0x4"),
    method<&of_whole<0x4, 0x579900, uint32_t>>(0x579610, "heroes::GuardianCrystal::destroy_from_0x4"),
    method<&of_whole<0x74c, 0x599430, uint32_t>>(0x597fe0, "heroes::WolverineCommands::destroy_with_from_0x74c"),
    method<&destroy_by<0x59ee10>>(0x59f160, "heroes::xmenIceBeamAttack::destroy"),
    method<&value<0x82d8dc>>(0x5a5cf0, "heroes::xmenDestructibleIceTrail::slot_9"),
    method<&value<0x82da64>>(0x5b5680, "heroes::tempDirectorAttachObj::slot_9"),
    method<&value<0x8d5b8c>>(0x5b5690, "heroes::tempDirectorAttachObj::slot_10"),
    method<&value<0x82da98>>(0x5b5c00, "heroes::TracerObj::slot_9"),
    method<&constant<0xb0>>(0x5b8940, "heroes::VFXElementInst_Beam::slot_21"),
    method<&constant<0x1c>>(0x5ba0b0, "heroes::VFXElementInst_Director::slot_21"),
    method<&constant<0x30>>(0x5bb7e0, "heroes::VFXElementInst_Light::slot_21"),
    method<&constant<0xa4>>(0x5bba90, "heroes::VFXElementInst_Lightning::slot_21"),
    method<&of_whole<0x14, 0x5be640, uint32_t>>(0x5be510, "heroes::SoundElement::release_from_0x14"),
    method<&constant<0x24>>(0x5be670, "heroes::VFXElementInst_Target::slot_21"),
    method<&constant<0xe0>>(0x5bf230, "heroes::VFXElementInst_Transform::slot_21"),
    method<&value<0x82e044>>(0x5c2180, "heroes::xmenCamera::slot_9"),
    method<&destroy_as<0x7c8c08, 0x5c6410>>(0x5c6cf0, "heroes::xmenIcemanFlyReverseCamBehavior::destroy"),
    method<&destroy_as<0x7c7358, 0x4cb9b0>>(0x5c7430, "heroes::xmenStructuredCamBehavior::destroy"),
    method<&of_whole<0x4, 0x5cdec0, uint32_t>>(0x5ccb40, "heroes::Sound::SetObjXMLReader::slot_0"),
    method<&of_whole<0x2c, 0x5d0170, uint32_t>>(0x5cfa80, "heroes::xmenCharacter::slot_2"),
    method<&of_whole<0x30, 0x5d0170, uint32_t>>(0x5cfa90, "heroes::xmenCharacter::slot_0@5cfa90"),
    method<&of_whole<0x40, 0x5d0170, uint32_t>>(0x5cfaa0, "heroes::xmenCharacter::slot_0@5cfaa0"),
    method<&of_whole<0x44, 0x5d0170, uint32_t>>(0x5cfab0, "heroes::xmenCharacter::slot_0@5cfab0"),
    method<&of_whole<0x48, 0x5d0170, uint32_t>>(0x5cfac0, "heroes::xmenCharacter::slot_0@5cfac0"),
    method<&of_whole<0x4c, 0x5d0170, uint32_t>>(0x5cfad0, "heroes::xmenCharacter::slot_0@5cfad0"),
    method<&of_whole<0x78, 0x5d0170, uint32_t>>(0x5cfae0, "heroes::xmenCharacter::slot_5"),
    method<&value<0x82e49c>>(0x5cfe70, "heroes::xmenCharacter::slot_9"),
    method<&destroy_by<0x5cfed0>>(0x5d0170, "heroes::xmenCharacter::destroy"),
    method<&destroy_by<0x5d2060>>(0x5d2370, "heroes::Sound::SetIceman::destroy"),
    method<&value<0x82e608>>(0x5d4b80, "heroes::xmenIceman::slot_9"),
    method<&constant<0x4d7a15e>>(0x5d4c00, "heroes::xmenIceman::slot_71"),
    method<&of_whole<0x2c, 0x5d50c0, uint32_t>>(0x5d4c10, "heroes::delete_hero<Iceman>_from_0x2c"),
    method<&of_whole<0x30, 0x5d50c0, uint32_t>>(0x5d4c20, "heroes::delete_hero<Iceman>_from_0x30"),
    method<&of_whole<0x40, 0x5d50c0, uint32_t>>(0x5d4c30, "heroes::delete_hero<Iceman>_from_0x40"),
    method<&of_whole<0x44, 0x5d50c0, uint32_t>>(0x5d4c40, "heroes::delete_hero<Iceman>_from_0x44"),
    method<&of_whole<0x48, 0x5d50c0, uint32_t>>(0x5d4c50, "heroes::delete_hero<Iceman>_from_0x48"),
    method<&of_whole<0x4c, 0x5d50c0, uint32_t>>(0x5d4c60, "heroes::delete_hero<Iceman>_from_0x4c"),
    method<&of_whole<0x78, 0x5d50c0, uint32_t>>(0x5d4c70, "heroes::delete_hero<Iceman>_from_0x78"),
    method<&of_whole<0xda0, 0x5d50c0, uint32_t>>(0x5d4c80, "heroes::delete_hero<Iceman>_from_0xda0"),
    method<&of_whole<0xda4, 0x5d50c0, uint32_t>>(0x5d4c90, "heroes::delete_hero<Iceman>_from_0xda4"),
    method<&delete_as<0x7cc8d4>>(0x5d5dd0, "heroes::xmenDirectorDeletionListener::destroy"),
    method<&of_whole<0x4, 0x5d6f40, uint32_t>>(0x5d6bf0, "heroes::Sound::SetNightcrawler::BamfXMLReader::slot_0"),
    method<&destroy_by<0x5d5d80>>(0x5d6f40, "heroes::Sound::SetNightcrawler::BamfXMLReader::destroy"),
    method<&destroy_by<0x5d6df0>>(0x5d6f60, "heroes::Sound::SetNightcrawler::destroy"),
    method<&value<0x82e70c>>(0x5d8780, "heroes::xmenNightcrawler::slot_9"),
    method<&constant<0xd4b1d22>>(0x5d87b0, "heroes::xmenNightcrawler::slot_71"),
    method<&of_whole<0x2c, 0x5da630, uint32_t>>(0x5d87e0, "heroes::delete_hero<Nightcrawler>_from_0x2c"),
    method<&of_whole<0x30, 0x5da630, uint32_t>>(0x5d87f0, "heroes::delete_hero<Nightcrawler>_from_0x30"),
    method<&of_whole<0x40, 0x5da630, uint32_t>>(0x5d8800, "heroes::delete_hero<Nightcrawler>_from_0x40"),
    method<&of_whole<0x44, 0x5da630, uint32_t>>(0x5d8810, "heroes::delete_hero<Nightcrawler>_from_0x44"),
    method<&of_whole<0x48, 0x5da630, uint32_t>>(0x5d8820, "heroes::delete_hero<Nightcrawler>_from_0x48"),
    method<&of_whole<0x4c, 0x5da630, uint32_t>>(0x5d8830, "heroes::delete_hero<Nightcrawler>_from_0x4c"),
    method<&of_whole<0x78, 0x5da630, uint32_t>>(0x5d8840, "heroes::delete_hero<Nightcrawler>_from_0x78"),
    method<&of_whole<0xda0, 0x5da630, uint32_t>>(0x5d8850, "heroes::delete_hero<Nightcrawler>_from_0xda0"),
    method<&of_whole<0xda4, 0x5da630, uint32_t>>(0x5d8860, "heroes::delete_hero<Nightcrawler>_from_0xda4"),
    method<&destroy_by<0x5da920>>(0x5daa30, "heroes::Sound::SetWolverine::destroy"),
    method<&value<0x82eabc>>(0x5dbfb0, "heroes::xmenWolverine::slot_9"),
    method<&constant<0x1aa3265>>(0x5dbfd0, "heroes::xmenWolverine::slot_71"),
    method<&number_field<0xf30>>(0x5dbfe0, "heroes::xmenWolverine::slot_72"),
    method<&of_whole<0x2c, 0x5dcbd0, uint32_t>>(0x5dc050, "heroes::delete_hero<Wolverine>_from_0x2c"),
    method<&of_whole<0x30, 0x5dcbd0, uint32_t>>(0x5dc060, "heroes::delete_hero<Wolverine>_from_0x30"),
    method<&of_whole<0x40, 0x5dcbd0, uint32_t>>(0x5dc070, "heroes::delete_hero<Wolverine>_from_0x40"),
    method<&of_whole<0x44, 0x5dcbd0, uint32_t>>(0x5dc080, "heroes::delete_hero<Wolverine>_from_0x44"),
    method<&of_whole<0x48, 0x5dcbd0, uint32_t>>(0x5dc090, "heroes::delete_hero<Wolverine>_from_0x48"),
    method<&of_whole<0x4c, 0x5dcbd0, uint32_t>>(0x5dc0a0, "heroes::delete_hero<Wolverine>_from_0x4c"),
    method<&of_whole<0x78, 0x5dcbd0, uint32_t>>(0x5dc0b0, "heroes::delete_hero<Wolverine>_from_0x78"),
    method<&of_whole<0xda0, 0x5dcbd0, uint32_t>>(0x5dc0c0, "heroes::delete_hero<Wolverine>_from_0xda0"),
    method<&of_whole<0xda4, 0x5dcbd0, uint32_t>>(0x5dc0d0, "heroes::delete_hero<Wolverine>_from_0xda4"),
    method<&destroy_as<0x7cd414, 0x5e2720>>(0x5e2930, "heroes::xmenIcemanTargetList::destroy"),
    method<&of_whole<0x4, 0x5e37e0, uint32_t>>(0x5e3690, "heroes::GrabTarget::destroy_from_0x4"),
    method<&of_whole<0x90, 0x5e5910, uint32_t>>(0x5e5470, "heroes::SceneInstance::release_base_from_0x90"),
    method<&of_whole<0x90, 0x5e59a0, uint32_t>>(0x5e5960, "heroes::SceneInstance::release_free_from_0x90"),
    method<&of_whole<0x90, 0x5e5b80, uint32_t>>(0x5e5ad0, "heroes::SceneInstance::release_with_reference_from_0x90"),
};
} // namespace

std::span<const port::Binding> small_bindings() { return kSmall; }
} // namespace xmn::heroes
