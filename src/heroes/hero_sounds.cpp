// The sounds of the heroes: those that their definitions name, and those that are running. The offsets are places within one block.
#include "heroes/hero_parts.h"
#include "heroes/original.h"
#include "zge/memory.h"

namespace xmn::heroes {
namespace {
using port::addr;
using namespace original;
Voice* voice(addr at) { return guest::ptr<Voice>(at); }
uint32_t& word(addr at) { return guest::ref<uint32_t>(at); }

// ---- names
void make_group(addr group, uint32_t table) {      // with two numbers
    word(group) = table;
    for (const uint32_t i : {4u, 0xcu, 0x14u, 0x1cu, 0x24u}) make_voice(voice(group + i), 0);
    guest::ref<float>(group + 0x2c) = guest::ref<float>(group + 0x30) = 1;
}
void destroy_group(addr group) {
    word(group) = kSoundGroupTable;
    for (const uint32_t i : {0x24u, 0x1cu, 0x14u, 0xcu, 4u}) forget_voice(voice(group + i));
}
void destroy_set(addr set) {
    destroy_group(set + 4);
    word(set) = kSoundReaderTable;
}
// What the sounds of each hero begin with.
void make_base(addr sounds, uint32_t a, uint32_t b, uint32_t table) {
    make_sound_base(sounds, a, b);
    make_voice(voice(sounds + 0x14), 0);
    word(sounds) = table;
}
void destroy_base(addr sounds) {
    word(sounds) = kSoundBaseTable;
    forget_voice(voice(sounds + 4));
}

// ---- running sounds
void make_playing(addr p, bool longer) {
    make_slot(p);
    make_slot(p + 8);
    guest::ref<uint8_t>(p + 0x10) &= ~1;
    for (const uint32_t i : {0x14u, 0x1cu, 0x24u}) make_slot(p + i);
    if (!longer) return;
    word(p + 0x2c) = 0;
    guest::ref<uint8_t>(p + 0x30) &= ~3;
}
void destroy_playing(addr p) {
    for (const uint32_t i : {0x14u, 0x1cu, 0x24u}) stop_sound(p + i);
    for (const uint32_t i : {0x24u, 0x1cu, 0x14u, 8u, 0u}) destroy_slot(p + i);
}

// While it lives, the XML readers fill the given objects from elements of this name.
class ReaderScope {
    struct Room {
        uint32_t table, name, unknown_08[2];
        uint8_t flags, unknown_11[3];
        uint32_t first;
        addr targets;
        uint32_t count, unknown_20;
        addr target[2];
    };
    port::Temporary<Room> room_;
public:
    ReaderScope(uint32_t name, uint32_t table) {
        room_->table = kScopeTable;
        room_->name = name;
        room_->flags = 0;
        enter_scope(readers(), &*room_);
        room_->table = table;
    }
    ReaderScope(uint32_t name, addr first, addr second) : ReaderScope(name, kTargetScopeTable) {
        room_->target[0] = room_->first = first;
        room_->target[1] = second;
        room_->targets = guest::to_guest(&room_->target[0]);
        room_->count = 2;
        room_->unknown_20 = 0;
    }
    ~ReaderScope() {
        room_->table = kScopeTable;
        if (room_->flags & 1) leave_scope(readers(), &*room_);
    }
    ReaderScope(const ReaderScope&) = delete;
};
}

SoundSet* make_sound_set(SoundSet* s, uint32_t, uint32_t) {
    const addr set = guest::to_guest(s);
    for (const uint32_t i : {8u, 0x10u, 0x18u, 0x20u, 0x28u}) make_voice(voice(set + i), 0);
    word(set) = kSoundSetTable;
    word(set + 4) = kSoundSetGroupTable;
    return s;
}
void destroy_shadow_sounds(SoundSet* s) {
    const addr set = guest::to_guest(s);
    forget_voice(voice(set + 0x38));
    destroy_set(set);
}
void destroy_beam_sounds(SoundGroup* g) {
    const addr group = guest::to_guest(g);
    forget_voice(voice(group + 0x50));
    forget_voice(voice(group + 0x48));
    word(group + 0x34) = kSoundBaseTable;
    forget_voice(voice(group + 0x38));
    destroy_group(group);
}

// ---- Wolverine: 1c fury, 54 block, 84 healing, bc and c4 his claws, cc a blow in fury
addr make_wolverine_sounds(addr s, uint32_t a, uint32_t b) {
    make_base(s, a, b, kWolverineSoundsTable);
    make_group(s + 0x20, kLongGroupTable);
    word(s + 0x1c) = kLongSetTable;
    make_sound_set(guest::ptr<SoundSet>(s + 0x54), a, b);
    make_group(s + 0x88, kLongGroupTable);
    word(s + 0x84) = kLongSetTable;
    for (const uint32_t i : {0xbcu, 0xc4u, 0xccu}) make_voice(voice(s + i), 0);
    return s;
}
void destroy_wolverine_sounds(addr s) {
    word(s) = kWolverineSoundsTable;
    for (const uint32_t i : {0xccu, 0xc4u, 0xbcu}) forget_voice(voice(s + i));
    for (const uint32_t i : {0x84u, 0x54u, 0x1cu}) destroy_set(s + i);
    forget_voice(voice(s + 0x14));
    destroy_base(s);
}
bool load_wolverine_sounds(addr s, uint32_t node, uint32_t reader) {
    struct Room { uint8_t bytes[0x24]; };
    const port::Temporary<Room> fury, block, heal;
    make_reader_scope(&*fury, s + 0x1c, "WolverineFury"_id, 1, reader);
    make_reader_scope(&*block, s + 0x54, "WolverineBlock"_id, 1, reader);
    make_reader_scope(&*heal, s + 0x84, "WolverineHeal"_id, 1, reader);
    const auto read = [&](const char* name, uint32_t at) {
        with_text(name, [&](const char* text) { read_sound(node, text, 0, voice(s + at), reader); });
    };
    read("ClawsExtendSound", 0xbc);
    read("ClawsRetractSound", 0xc4);
    read("FuryHitSound", 0xcc);
    bool good = port::virtual_call<bool>(readers(), 3, node, kEverything, 0u, 1u, 1u);
    if (good) {
        read("AttackSound", 0x14);
        good = load_sound_base(s, node, reader);
    }
    for (const auto* scope : {&heal, &block, &fury}) {
        const addr at = guest::to_guest(&**scope);
        word(at) = kScopeTable;
        if (guest::ref<uint8_t>(at + 0x10) & 1) leave_scope(readers(), guest::ptr<void>(at));
    }
    return good;
}

// ---- Nightcrawler: 1c teleporting with the sound of a failure, 5c, 8c and c4 unknown
addr make_nightcrawler_sounds(addr s, uint32_t a, uint32_t b) {
    make_base(s, a, b, kNightcrawlerSoundsTable);
    make_group(s + 0x20, kLongGroupTable);
    make_voice(voice(s + 0x54), 0);
    word(s + 0x1c) = kBamfSetTable;
    word(s + 0x20) = kBamfGroupTable;
    make_sound_set(guest::ptr<SoundSet>(s + 0x5c), a, b);
    make_group(s + 0x90, kLongGroupTable);
    make_sound_set(guest::ptr<SoundSet>(s + 0xc4), a, b);
    word(s + 0x8c) = kLongSetTable;
    return s;
}
void destroy_nightcrawler_sounds(addr s) {
    word(s) = kNightcrawlerSoundsTable;
    for (const uint32_t i : {0xc4u, 0x8cu, 0x5cu}) destroy_set(s + i);
    destroy_shadow_sounds(guest::ptr<SoundSet>(s + 0x1c));
    forget_voice(voice(s + 0x14));
    destroy_base(s);
}
uint32_t load_bamf_sounds(addr set, uint32_t node, uint32_t reader) {
    with_text("FailedSound", [&](const char* text) { read_sound(node, text, 0, voice(set + 0x38), reader); });
    return load_long_group(set + 4, node, reader);
}

void destroy_iceman_sounds(addr s) {
    word(s) = kIcemanSoundsTable;
    for (const uint32_t i : {0x288u, 0x258u, 0x228u, 0x1f8u, 0x1c8u, 0x190u, 0x158u, 0x120u, 0xe8u, 0xb0u}) destroy_set(s + i);
    destroy_beam_sounds(guest::ptr<SoundGroup>(s + 0x40));
    word(s + 0x3c) = kSoundReaderTable;
    for (const uint32_t i : {0x34u, 0x2cu, 0x24u, 0x1cu, 0x14u}) forget_voice(voice(s + i));
    destroy_base(s);
}

// ---- running sounds of each hero
addr make_wolverine_playing(addr p) {
    make_playing(p, true);                         // fury
    make_slot(p + 0x34);                           // block
    make_slot(p + 0x3c);
    guest::ref<uint8_t>(p + 0x44) &= ~1;
    make_playing(p + 0x48, true);                  // healing
    return p;
}
void destroy_wolverine_playing(addr p) {
    destroy_playing(p + 0x48);
    destroy_slot(p + 0x3c);
    destroy_slot(p + 0x34);
    destroy_playing(p);
}
addr make_nightcrawler_playing(addr p) {
    make_playing(p, true);
    make_playing(p + 0x34, false);
    make_playing(p + 0x60, true);
    make_playing(p + 0x94, false);
    guest::ref<uint8_t>(p + 0xc0) &= ~3;
    return p;
}
void destroy_nightcrawler_playing(addr p) {
    for (const uint32_t i : {0x94u, 0x60u, 0x34u, 0u}) destroy_playing(p + i);
}
void destroy_iceman_playing(addr p) {
    destroy_slot(p + 0x1bc);
    for (const uint32_t i : {0x190u, 0x164u, 0x138u, 0x104u, 0xd0u, 0x9cu, 0x68u, 0x34u, 0u}) destroy_playing(p + i);
}
void update_wolverine_sounds(addr p, addr sounds, float seconds, const Vector* place, uint32_t velocity) {
    update_loop(p, sounds + 0x20, seconds, place, velocity, 1.0f, 0, 1, 0, 1);
    update_pair(p + 0x34, sounds + 0x58, seconds, place, velocity);
    update_loop(p + 0x48, sounds + 0x88, seconds, place, velocity, 1.0f, 0, 1, 0, 1);
}
void update_flight_sound(addr p, addr sounds, uint8_t flies, const Vector* place, uint32_t velocity) {
    p += 0x164;
    if (flies) stop_sound(p + 0x14);
    else {
        stop_sound(p + 0x1c);
        stop_sound(p + 0x24);
    }
    update_steps(p, sounds + 0x25c, flies, place, velocity, 0, 1, p + 0x14, p + 0x1c, p + 0x24, 0, 1, 0);
}

// ---- files
uint8_t* load_attack_sounds(Who who, uint32_t unknown_1) {
    const addr name = (*all_hero_files)[uint32_t(who)].sounds;
    const port::Temporary<uint32_t> file;
    *file = uint32_t(who);
    if (!open_file(name, &*file, 0)) return nullptr;
    const ReaderScope scope("Character"_id, kCharacterScopeTable);
    void* const room = zge::operator_new(sizeof(CharacterEffects));
    return room ? reinterpret_cast<uint8_t*>(static_cast<CharacterEffects*>(room)->create(unknown_1, guest::ptr<const char>(name))) : nullptr;
}
uint32_t read_character(uint32_t, uint32_t node, uint32_t target, uint32_t reader) {
    return port::virtual_call<uint32_t>(readers(), 3, node, target, reader, 1u, 1u);
}

// ---- a new hero, while the readers know his sounds
void create_wolverine(Wolverine* w) {
    const addr object = guest::to_guest(w);
    const ReaderScope scope("WolverineSounds"_id, object + 0xda0, object + 0x48);
    create(w);
    w->unknown_d88 = 1;
    make_wounds(w);
    make_hit_spheres(w);
    void* const room = zge::operator_new(0x10);
    guest::ref<uint32_t>(object + 0x1088) = guest::to_guest(room ? load_critical_times(room, kCriticalTimes) : nullptr);
    w->present_sphere = ~0u;
    port::virtual_call<void>(w, 94);
}
void create_nightcrawler(Nightcrawler* n) {
    const ReaderScope scope("NightcrawlerSounds"_id, guest::to_guest(n) + 0x48, guest::to_guest(n) + 0xda0);
    create_dressed(n);
}
void create_iceman(Iceman* i) {
    constexpr uint32_t kFlies = 0x21;
    const addr object = guest::to_guest(i);
    const ReaderScope scope("IcemanSounds"_id, object + 0xda0, object + 0x48);
    create(i);
    port::virtual_call<void>(i, 87);
    make_layers(i);
    make_ray_phantom(i);
    set_mover_state(i, kFlies);
    guest::ref<uint32_t>(guest::to_guest(i->mover.get()) + 0x1b0) = i->unknown_1504;
    find_projectile(10);
    guest::ref<uint32_t>(object + 0x1280) = 1;
}
}
