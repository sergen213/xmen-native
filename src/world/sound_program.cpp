#include "sounds/banks.h"
#include "sounds/stream_voices.h"
#include "sounds/streams.h"
#include "sounds/voices.h"
#include "sounds/sequences.h"
#include "sounds/channels.h"
#include "world/sound_program.h"
#include "world/loaders.h"
#include "world/music.h"
#include "world/sound_ears.h"
#include "world/sound_events.h"
#include "world/sound_files.h"
#include "world/sound_matrix.h"
#include "world/sound_play.h"
#include "world/sound_props.h"
#include "world/sound_tasks.h"
#include "world/sound_slot.h"
#include "zge/string.h"
#include "zge/text.h"
#include <cstring>

namespace xmn::world {
namespace {
namespace old = original;
using old::Bus;
constexpr uint32_t kSoundKind = 0x301;                     // of memory
struct BusSet { Ptr<BusScope> scope; uint32_t count, name_count; };
enum Group { MusicBuses, VoiceBuses, EffectBuses, GameBuses, SpeechBuses, SceneSpeechBuses, MovieBus, kGroups };
struct GroupPlace { addr buses, names; uint32_t room; addr element, short_name, audition, lets_hear; };
constexpr GroupPlace kPlaces[kGroups] = {
    {0x8d9c30, 0x8d9c50, 8, 0x7cfc74, 0x7cfc6c, 0x8d9ce0, 0x8d9c2c}, {0x8d9bec, 0x8d9c0c, 8, 0x7cfc60, 0x7cfc58, 0x8d9ce8, 0x8d9be8},
    {0x8d9ae8, 0x8d9b68, 0x20, 0x7cfc50, 0x7cfc4c, 0x8d9cf0, 0x8d9ae4}, {0x8d9aa4, 0x8d9ac4, 8, 0x7cfc40, 0x7aebc8, 0x8d9cf8, 0},
    {0x8d9a80, 0x8d9a90, 4, 0x7cfc38, 0x7cfc34, 0x8d9d00, 0}, {0x8d9a5c, 0x8d9a6c, 4, 0x7cfc28, 0x7cfc20, 0x8d9d08, 0}, {0x8d9a50, 0x8d9a54, 1, 0x7cfc14, 0x7abfc8, 0x8d9d10, 0},
};
BusSet& set_of(Group g) { return guest::ref<BusSet>(0x8d9c80 + g * sizeof(BusSet)); }
Ptr<Bus>* buses_of(Group g) { return guest::ptr<Ptr<Bus>>(kPlaces[g].buses); }
float& chosen_volume(Group g) { return guest::ref<float>(0x82fd08 + g * 4); } // of the first three
uint8_t& lets_hear(Group g) { return guest::ref<uint8_t>(kPlaces[g].lets_hear); }

void clear(addr at, uint32_t bytes) { std::memset(guest::ptr(at), 0, bytes); }
template <class T> void delete_object(Ptr<T>& object) {
    if (object) port::virtual_call<void>(object.get(), 0, 1);
    object = {};
}
void fade_group(Group g, float to, int stays, float seconds) {
    if (seconds < 0) seconds = 0.25f;
    fade_buses(set_of(g).count, buses_of(g), to, seconds);
    old::sounds_were_faded_in() = to > 0;
    if (to > 0) return;
    if (stays) resume_files(1);
    else stop_files(1, 1, 0);
}
bool group_fades(Group g) {
    const Ptr<Bus>* const buses = buses_of(g);
    for (uint32_t i = 0; i < set_of(g).count; ++i) if (buses[i]->fade_time < buses[i]->fade_seconds) return true;
    return false;
}
}
void add_scope(zge::XmlScope* s, uint32_t tag, addr table) {
    s->table = old::kScopeTable;
    s->tag = tag;
    s->flags &= ~Loader::IsKnown;
    guest::ptr<zge::XmlScopes>(old::xml_loader_place())->add(s);
    s->table = table;
}

// ---- memory
void create_sound_memory() {
    constexpr uint32_t kBytes = 0x25800;
    if (old::sound_memory()) return;
    const addr memory = guest::to_guest(old::allocate_with_line(kBytes, kSoundKind, guest::ptr<const char>(old::kAudioHeap)));
    old::sound_memory() = memory;
    old::create_heap(old::kSoundHeap, memory, memory + kBytes, old::kAudioHeap, 0xfffc, 3);
}
void end_sound_memory() { old::end_heap(old::kSoundHeap); }
addr allocate_sound(uint32_t bytes) { return old::allocate_in_heap(old::kSoundHeap, bytes, kSoundKind, old::kSoundNew, 0, 0); }
void* allocate_for_sounds(uint32_t bytes) { return guest::ptr(old::allocate_in_heap(old::kSoundHeap, bytes, kSoundKind, old::kSoundAlloc, 0, 0)); }
void release_sound(void* sound) { old::release_in_heap(old::kSoundHeap, sound); }
void* allocate_voice() { return allocate_for_sounds(12); }
void release_voice(void* voice) { release_sound(voice); }

// ---- buses
uint32_t find_buses(Ptr<Bus>* to, const uint32_t* names, uint32_t count) {
    uint32_t found = 0;
    for (uint32_t i = 0; i < count; ++i)
        if (Bus* const bus = old::find_bus(names[i], old::master_bus())) to[found++] = to_ptr(bus);
    return found;
}
void fade_buses(uint32_t count, Ptr<Bus>* buses, float to, float seconds) {
    for (uint32_t i = 0; i < count; ++i) {
        Bus* const b = buses[i].get();
        b->fade_from = old::level_during_fade(&b->fade_from);
        b->fade_to = to;
        b->fade_seconds = seconds;
        b->fade_time = 0;
    }
}
void set_level_of_buses(Ptr<Bus>* buses, int32_t count, float level, const void* audition, uint8_t* hear) {
    constexpr float kDelay = 0.1f;                         // the player may still be changing it
    bool changed = false;
    for (int32_t i = 0; i < count; ++i) {
        changed |= buses[i]->level != level;
        buses[i]->level = level;
    }
    if (changed && *hear) {
        if (!NamedSound::is_same(guest::ptr<NamedSound>(old::kAuditionSound), static_cast<const NamedSound*>(audition))) xmn::world::VoiceSlot::stop(guest::ptr<world::VoiceSlot>(old::kAuditionSlot));
        old::audition_time() = old::sound_time() + x87(kDelay);
        xmn::world::NamedSound::assign(guest::ptr<world::NamedSound>(old::kAuditionSound), static_cast<const world::NamedSound*>(audition));
        old::audition_volume() = level;
    }
    *hear = 0;
}
uint8_t BusScope::read(BusScope* s, zge::XmlDocument* xml, void*, void*) {
    if (*s->count == s->room) return 1;
    zge::TemporaryString name, sound;
    xml->attribute(&*name, "name");
    if (name->length) s->names.get()[(*s->count)++] = zge::name_hash(0, name->text.get());
    xml->attribute(&*sound, "auditionSound");
    if (sound->length) xmn::world::NamedSound::set_by_text(static_cast<world::NamedSound*>(guest::ptr(s->audition)), sound->text.get(), 0, 1);
    return 1;
}

// ---- volumes
void set_music_volume(float v) {
    if (v < 0) return;
    chosen_volume(MusicBuses) = v;
    old::volumes_changed() = 1;
    lets_hear(MusicBuses) = 0;
}
static void choose_volume(Group g, float v, uint8_t hear) {
    if (v < 0) return;
    chosen_volume(g) = v;
    old::volumes_changed() = 1;
    lets_hear(g) = hear && old::plays_auditions();
}
void set_voice_volume(float v, uint8_t hear) { choose_volume(VoiceBuses, v, hear); }
void set_effect_volume(float v, uint8_t hear) { choose_volume(EffectBuses, v, hear); }
void set_auditions(uint8_t on) { old::plays_auditions() = on; }
void fade_effects(float to, int stays, float seconds) { fade_group(EffectBuses, to, stays, seconds); }
void fade_speech(float to, int stays, float seconds) { fade_group(SpeechBuses, to, stays, seconds); }
void fade_scene_speech(float to, int stays, float seconds) { fade_group(SceneSpeechBuses, to, stays, seconds); }
bool effects_fade() { return group_fades(EffectBuses); }
bool game_sounds_fade() { return group_fades(GameBuses); }
bool scene_speech_fades() { return group_fades(SceneSpeechBuses); }
void end_fade_of_menu_sounds() {
    constexpr uint32_t kMenuBus = 0x599;                   // a hash, name lost
    Bus* const b = old::find_bus(kMenuBus, old::master_bus());
    b->fade_from = old::level_during_fade(&b->fade_from);
    b->fade_to = 1;
    b->fade_seconds = b->fade_time = 0;
    xmn::sounds::update_buses(0.00999999978f);
}
x87 film_volume() { return x87(chosen_volume(EffectBuses)) * old::movie_level(); }
void fade_game_sounds(float to, int stays, float seconds) { fade_group(GameBuses, to, stays, seconds); }
x87 level_of_buses(Ptr<Bus>* buses, uint32_t count) {
    if (!count) return 0;
    x87 sum = 0;
    for (uint32_t i = 0; i < count; ++i) sum += buses[i]->heard;
    return sum / int32_t(count);
}
uint8_t play_back() {
    end_fade_of_menu_sounds();
    return play_once(guest::ptr<NamedSound>(old::kBackSound), nullptr, nullptr, 0, 1);
}
uint8_t play_third_menu_sound() {
    end_fade_of_menu_sounds();
    return play_once(guest::ptr<NamedSound>(old::kThirdSound), nullptr, nullptr, 0, 1);
}
void stop_audition() {
    old::audition_time() = 3.4028234663852886e38f;         // never
    xmn::world::VoiceSlot::stop(guest::ptr<world::VoiceSlot>(old::kAuditionSlot));
}
uint8_t play_accept() {
    end_fade_of_menu_sounds();
    return uint8_t(old::play_sound(guest::ptr(old::kAcceptSound), nullptr, 0, 0, 1));
}

// ---- ears
void start_ears() {
    zge::Link& all = old::all_ears();
    all.next = all.previous = to_ptr(&all);
    old::phase_of_ears() = old::steps_of_ears() = 0;
    old::doppler_before_jump() = xmn::sounds::doppler_factor();
    old::ears_fade_effects() = 0;
}
static Ptr<Ears>& ears_at(uint8_t pad) { return guest::ref<Ptr<Ears>>(0x8d9c70 + pad * 4u); }
Ears* new_ears_of_pad(uint8_t pad) {
    if (Ears* const e = ears_at(pad).get()) return e;
    auto* const e = guest::ptr<Ears>(allocate_sound(sizeof(Ears)));
    if (e) {
        e->objects[0] = e->objects[1] = e->objects[2] = 0;
        e->number = e->flags = 0;
        zge::Link& all = old::all_ears();
        e->link = {to_ptr(&all), all.previous};
        all.previous->next = to_ptr(&e->link);
        all.previous = to_ptr(&e->link);
    }
    ears_at(pad) = to_ptr(e);
    return e;
}
Ears* ears_of_pad(uint8_t pad) { return ears_at(pad).get(); }
void end_ears() {
    zge::Link& all = old::all_ears();
    for (zge::Link* l = all.next.get(); l != &all; l = l->next.get()) guest::ref<uint8_t>(guest::to_guest(l) + offsetof(Ears, flags) - offsetof(Ears, link)) &= 0xfd;
}
uint32_t material_of_kind(uint8_t kind) { return old::material_name(kind); }
uint32_t sound_runs() { return old::sound_time() > 0; }

// ---- start and end
uint8_t start_sounds() {
    struct Settings { uint32_t words[3]; };
    Local<Settings> settings;
    *settings = {};
    if (!xmn::sounds::open_sound_library(reinterpret_cast<guest::addr*>(&*settings)) && !xmn::sounds::start_mixer() && !xmn::sounds::start_voices()) {
        xmn::sounds::open_streams();
        old::has_sound_library() = 1;
    }
    start_sound_files();
    start_ears();
    create_sound_memory();
    create_task_names();
    old::movie_level() = 1;
    return 1;
}
void end_sound_program() {
    forget_task_names();
    end_ears();
    xmn::sounds::close_streams();
    xmn::sounds::end_voices();
    xmn::sounds::end_mixer();
    xmn::sounds::close_sound_library();
}
void load_sounds_of_mode() {
    create_sound_memory();
    create_sound_loaders();
    create_matrices();
    create_named_sounds();
    create_props();
    create_attached_sources();
    create_source_lists();
    create_speeches();
    create_event_sounds();
    create_music();
    create_ending_sounds();
    if (old::has_sound_library()) xmn::sounds::start_stream_voices(old::kAllocateVoice, old::kReleaseVoice);
    auto* const all = guest::ptr<zge::XmlScope>(allocate_scope(sizeof(zge::XmlScope)));
    if (all) add_scope(all, zge::name_hash(0, "SOUNDS"), old::kSoundsScopeTable);
    old::sounds_scope() = to_ptr(all);
    for (int i = 0; i < kGroups; ++i) {
        const GroupPlace& p = kPlaces[i];
        BusSet& set = set_of(Group(i));
        auto* const s = guest::ptr<BusScope>(allocate_scope(sizeof(BusScope)));
        if (s) {
            add_scope(s, zge::name_hash(0, guest::ptr<const char>(p.element)), old::kBusScopeTable);
            s->count = to_ptr(&set.name_count);
            s->names = {p.names};
            s->room = p.room;
            guest::ref<addr>(guest::to_guest(s->short_name)) = p.short_name;
            s->audition = p.audition;
        }
        set.scope = to_ptr(s);
    }
    old::volumes_changed() = 1;
    old::sound_time() = 0;
}
void finish_sounds_of_mode() {
    delete_sound_loaders();
    finish_named_sounds();
    delete_matrix_loader();
    finish_props();
    delete_object(old::sounds_scope());
    for (int i = 0; i < kGroups; ++i) delete_object(set_of(Group(i)).scope);
    xmn::sounds::connect_buses();
    for (int i = 0; i < kGroups; ++i) {
        BusSet& set = set_of(Group(i));
        set.count = find_buses(buses_of(Group(i)), guest::ptr<uint32_t>(kPlaces[i].names), set.name_count);
    }
    constexpr uint32_t kAccept = 0x35723a4, kBack = 0x3767e6c, kThird = 0x1a61df4; // hashes, names lost
    old::name_sound(guest::ptr(old::kAcceptSound), kAccept, 0, 1);
    old::name_sound(guest::ptr(old::kBackSound), kBack, 0, 1);
    old::name_sound(guest::ptr(old::kThirdSound), kThird, 0, 1);
    xmn::sounds::update_buses(0.00100000005f);
    const Bus* const movie = buses_of(MovieBus)->get();
    old::movie_level() = movie ? guest::ref<float>(guest::to_guest(movie) + 4) : 1;
}
void forget_sounds_of_mode() {
    if (Ears* const e = ears_at(0).get()) {
        e->link.next->previous = e->link.previous;
        e->link.previous->next = e->link.next;
        e->link = {};
        release_sound(e);
        ears_at(0) = {};
    }
    forget_music();
    forget_attached_sources();
    forget_sources();
    forget_speeches();
    forget_matrices();
    if (old::has_sound_library()) {
        xmn::sounds::end_stream_voices();
        xmn::sounds::stop_all_voices(1);
        xmn::sounds::end_mixer();
        xmn::sounds::close_streams();
        xmn::sounds::open_streams();
        xmn::sounds::reset_sound_library();
    }
    xmn::sounds::forget_buses();
    close_sound_files();
    end_sound_memory();
    for (const Group g : {MusicBuses, VoiceBuses, EffectBuses, GameBuses, SpeechBuses, SceneSpeechBuses}) {
        const GroupPlace& p = kPlaces[g];
        set_of(g).count = set_of(g).name_count = 0;
        clear(p.names, p.room);                            // counts words as bytes: most of them stay
        clear(p.buses, p.room);
        old::name_sound(guest::ptr(p.audition), 0, 0, 1);
    }
}
void update_sounds(float dt) {
    constexpr float kNever = 3.4028234663852886e38f;
    const auto audition_plays = [] { return guest::ref<uint8_t>(old::kAuditionSlot + 4) & 1; };
    if (old::sound_time() == 0) start_cues();
    if (old::volumes_changed()) {
        for (const Group g : {MusicBuses, VoiceBuses, EffectBuses}) set_level_of_buses(buses_of(g), int32_t(set_of(g).count), chosen_volume(g), guest::ptr(kPlaces[g].audition), &lets_hear(g));
        old::volumes_changed() = 0;
    }
    if (old::sound_time() >= old::audition_time()) {
        if (!audition_plays()) old::play_in_slot(old::kAuditionSlot, old::kAuditionSound, nullptr, 0, 0, 0, 1, -1);
        xmn::world::VoiceSlot::set_volume(guest::ptr<world::VoiceSlot>(old::kAuditionSlot), old::audition_volume());
        old::audition_time() = kNever;
    }
    if (audition_plays()) xmn::world::VoiceSlot::set_volume(guest::ptr<world::VoiceSlot>(old::kAuditionSlot), old::audition_volume());
    const bool in_level = !old::program_mode();
    if (in_level) update_all_ears(dt);
    if (old::sound_is_active() || !in_level) {
        xmn::sounds::update_buses(dt);
        xmn::sounds::update_voices(dt);
        xmn::sounds::update_stream_voices(dt);
        xmn::sounds::update_streams();
        xmn::sounds::update_mixer();
        xmn::sounds::update_sound_library();
        update_attached_sources();
        update_sources(dt);
        update_speeches(dt);
        update_music(dt);
        update_ending_sounds(dt);
        if (old::sounds_were_faded_in() && game_sounds_fade() && level_of_buses(buses_of(GameBuses), set_of(GameBuses).count) > 0) {
            resume_files(0);
            old::sounds_were_faded_in() = 0;
        }
    }
    old::sound_time() = old::sound_time() + x87(dt);
}
} // namespace xmn::world
