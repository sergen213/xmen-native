#include "zge/program_exit.h"
#include "sounds/voices.h"
#include "sounds/stream_voices.h"
#include "world/sound_slot.h"
#include "world/sound_files.h"
#include "world/sound_program.h"
#include "world/sound_props.h"
#include "zge/containers.h"
#include "zge/entity.h"
#include "zge/original.h"
#include "zge/random.h"
#include "zge/text.h"

namespace xmn::world {
namespace {
namespace old = original;
constexpr uint32_t kNoName = zge::name_hash(0, "NULL");
uint32_t usable(uint32_t name) { return name == kNoName ? 0 : name; }
void stop_waiting(NamedSound* s) {
    if (!(s->flags & NamedSound::Waits) || !old::waiting_sounds()) return;
    zge::remove(old::waiting_sounds().get(), s);
    s->flags &= ~NamedSound::Waits;
    --old::waiting_sound_count();
}
void leave(zge::Link& l) {
    l.next->previous = l.previous;
    l.previous->next = l.next;
}
void append(zge::Link& list, zge::Link& l) {
    l = {to_ptr(&list), list.previous};
    list.previous->next = to_ptr(&l);
    list.previous = to_ptr(&l);
}
void clear(zge::Link& list) { list.next = list.previous = to_ptr(&list); }
// Links that point to themselves are in no list.
void leave_if_listed(zge::Link& l) {
    if (!l.next || !l.previous || l.next.get() == &l || l.previous.get() == &l) return;
    leave(l);
    clear(l);
}
}
// ---- names
NamedSound* NamedSound::construct(NamedSound* s, int) {
    s->flags = Unknown;
    s->value = 0;
    return s;
}
void NamedSound::destruct(NamedSound* s) {
    stop_waiting(s);
    look_up(s, 0, old::all_sounds_wait(), 1, 1);
}
uint32_t NamedSound::name(const NamedSound* s) { return s->kind() == Unknown ? s->value : 0; }
uint8_t NamedSound::is_settled(const NamedSound* s, uint32_t, uint32_t) { return s->kind() != Unknown || !s->value; }
uint32_t NamedSound::length_place(const NamedSound* s) {
    constexpr uint32_t kOfStream = 0x1c;
    switch (s->kind()) {
    case Sample: return old::sound_in_bank(s->value | 1);
    case Cue: return old::sound_in_bank(s->value | 2);
    case Stream: return s->value + kOfStream;
    default: return 0;
    }
}
void wait_for_files(NamedSound* s) {
    if (!old::waiting_sounds() || s->flags & NamedSound::Waits) return;
    ++old::waiting_sound_count();
    s->flags |= NamedSound::Waits;
    zge::append(old::waiting_sounds().get(), s);
}
uint8_t NamedSound::settle(NamedSound* s, uint32_t value, Kind kind, uint8_t stops_waiting) {
    if (stops_waiting) stop_waiting(s);
    s->value = value;
    s->flags = uint8_t((s->flags & ~KindMask) | (value ? kind : Unknown));
    return value != 0;
}
void NamedSound::look_up(NamedSound* s, uint32_t name, uint8_t waits, uint8_t loaded_only, uint8_t stops) {
    s->value = 0;
    if (stops) stop_waiting(s);
    if (name) {
        const auto found = [&](uint32_t value, Kind kind) { return settle(s, value, kind, s->flags & Waits && stops) != 0; };
        if (loaded_only && found(old::sound_for_material(name, zge::name_hash(0, "global")), Table)) return;
        const addr end = guest::to_guest(&old::sound_files());
        for (addr at = old::sound_files().next.value; at != end; at = guest::ref<addr>(at)) {
            const uint32_t bank = guest::ref<uint16_t>(at - offsetof(SoundFile, next));
            if (found(loaded_only ? old::loaded_cue(bank, name) : old::any_cue(bank, name), Cue)) return;
            if (found(loaded_only ? old::loaded_sample(bank, name) : old::any_sample(bank, name), Sample)) return;
            if (found(loaded_only ? old::loaded_stream(bank, name) : old::any_stream(bank, name), Stream)) return;
        }
    }
    if (!loaded_only) return;
    s->value = name;
    s->flags = uint8_t((s->flags & ~KindMask) | Unknown);
    if (name && waits) wait_for_files(s);
}
void NamedSound::set(NamedSound* s, uint32_t name, uint8_t waits, uint8_t stops) { look_up(s, usable(name), old::all_sounds_wait() | waits, 1, stops); }
void NamedSound::set_by_text(NamedSound* s, const char* name, uint8_t waits, uint8_t stops) { set(s, name ? zge::name_hash(0, name) : 0, waits, stops); }
NamedSound* NamedSound::assign(NamedSound* s, const NamedSound* other) {
    if (const Kind kind = other->kind(); kind == Unknown) look_up(s, usable(other->value), uint8_t((other->flags & Waits) != 0) | old::all_sounds_wait(), 1, 1);
    else if (kind > Unknown && kind <= Stream) {
        s->flags = other->flags;
        s->value = other->value;
    }
    is_same(s, other);
    return s;
}
uint32_t NamedSound::is_same(NamedSound* s, const NamedSound* other) { // it waits afterwards if the other one does
    if ((s->flags ^ other->flags) & Waits) {
        if (other->flags & Waits) wait_for_files(s);
        else stop_waiting(s);
    }
    return s->kind() == other->kind() && s->value == other->value;
}
uint8_t create_named_sounds() {
    constexpr uint32_t kSources = 0x302, kMost = 0x400;    // kind of memory
    const addr memory = old::allocate_named(sizeof(zge::PointerArray) + kMost * 4, kSources, guest::ptr<const char>(old::kSetupLabel));
    old::waiting_sounds() = {memory};
    if (!memory) return 0;
    old::waiting_sounds() = to_ptr(zge::create_array_in(kMost, guest::ptr<zge::PointerArray>(memory), guest::ptr(memory + sizeof(zge::PointerArray))));
    old::waiting_sound_count() = 0;
    return 1;
}
int look_up_again(NamedSound* s, void*) {
    if (s->kind() == NamedSound::Unknown && s->value) NamedSound::look_up(s, usable(s->value), old::all_sounds_wait(), 1, 0);
    return 1;
}
void finish_named_sounds() {
    old::visit_waiting_sounds(old::waiting_sounds().get(), old::kLookUpAgain, 0);
    old::waiting_sound_count() = 0;
    old::release_memory(old::waiting_sounds().get());
    old::waiting_sounds() = {};
}
void set_all_wait(uint8_t on) { old::all_sounds_wait() = on; }

// ---- slots
VoiceSlot* VoiceSlot::construct(VoiceSlot* s) {
    s->flags &= ~(Plays | Once | Flag4);
    s->voice = kNone;
    s->kind = 0;
    return s;
}
void VoiceSlot::destruct(VoiceSlot* s) { if (s->flags & Plays) stop(s); }
uint8_t VoiceSlot::is_playing(const VoiceSlot* s) { return s->has_voice(); }
void VoiceSlot::forget(VoiceSlot* s) {
    if (s->has_voice()) {
        if (s->kind == NamedSound::Stream) old::on_stream_end(s->voice, 0, nullptr);
        else old::on_sample_end(s->voice, 0, nullptr);
    }
    s->voice = kNone;
    s->kind = 0;
    s->flags &= ~Plays;
}
void VoiceSlot::stop(VoiceSlot* s) {
    if (s->has_voice()) {
        if (s->kind == NamedSound::Stream) {
            if (xmn::sounds::stream_plays(s->voice) && !old::streams_are_held()) xmn::sounds::stop_stream(s->voice);
            forget(s);
        } else if (xmn::sounds::voice_plays(s->voice)) xmn::sounds::stop_voice(s->voice);
    }
    forget(s);
}
void VoiceSlot::set_volume(VoiceSlot* s, float v) {
    if (!s->has_voice()) return;
    if (s->kind == NamedSound::Stream) xmn::sounds::set_stream_volume(s->voice, v);
    else xmn::sounds::set_voice_volume(s->voice, v);
}
void VoiceSlot::set_pitch(VoiceSlot* s, float v) {
    constexpr float kStepsPerOctave = 3986.31372f;
    if (!s->has_voice() || s->kind == NamedSound::Stream) return;
    xmn::sounds::set_voice_steps(s->voice, int32_t(float(xmn::sounds::logarithm(v) * kStepsPerOctave)));
}
void voice_ended(uint32_t, uint32_t goes_on, VoiceSlot* s) {
    VoiceSlot::forget(s);
    if (goes_on) s->flags |= VoiceSlot::Plays;
}
uint32_t VoiceSlot::play(VoiceSlot* s, const NamedSound* sound, const Vec* where, const Vec* velocity, uint32_t choice, uint8_t once, uint8_t flag_4, int32_t held) {
    for (;;) {
        if (s->flags & Plays) stop(s);
        s->kind = sound->kind();
        s->flags = (s->flags & ~(Once | Flag4)) | (once & 1 ? Once : 0u) | (flag_4 & 1 ? Flag4 : 0u);
        if (s->kind != NamedSound::Table) break;
        sound = static_cast<const NamedSound*>(guest::ptr(old::voice_in_table(guest::ptr(sound->value), choice, zge::name_hash(0, "Default"))));
        if (!sound) return s->flags & Plays;
        held = -1;
        flag_4 = 1;
        choice = 0;
    }
    switch (s->kind) {
    case NamedSound::Sample: s->voice = uint16_t(old::play_sample(sound->value, where, once ? 2 : 0, old::kVoiceEnded, s)); break;
    case NamedSound::Cue: s->voice = uint16_t(old::play_cue(sound->value, where, (once ? 2 : 0) | (flag_4 ? 0 : 1), old::kVoiceEnded, s)); break;
    case NamedSound::Stream: {
        constexpr float kFade = 4;
        constexpr uint32_t kHeld = 3;
        if (!sound_runs()) return s->flags & Plays;
        const uint32_t is_held = held == -1 ? !once : held != 0;
        s->voice = uint16_t(old::play_stream(sound->value, where, velocity, !once || flag_4, is_held, 0, old::kVoiceEnded, s));
        if (s->voice != kNone && where && once) {
            xmn::sounds::stop_stream_in(s->voice, kFade);
            xmn::sounds::set_stream_state(s->voice, kHeld);
        }
        break;
    }
    default: return s->flags & Plays;
    }
    s->flags |= Plays;
    return s->flags & Plays;
}
uint8_t VoiceSlot::move(VoiceSlot* s, const Vec* where, const Vec* velocity, const NamedSound* again) {
    if (!(s->flags & Plays)) return 0;
    if (!s->has_voice()) {
        if (again && !(s->flags & Once)) play(s, again, where, velocity, 0, s->flags >> 1 & 1, s->flags >> 2 & 1, -1);
        else stop(s);
    } else if (s->kind == NamedSound::Stream) {
        xmn::sounds::place_stream(s->voice, reinterpret_cast<const sounds::Place*>(where));
        xmn::sounds::move_stream(s->voice, reinterpret_cast<const sounds::Place*>(velocity));
    } else {
        xmn::sounds::place_voice(s->voice, reinterpret_cast<const sounds::Place*>(where));
        old::set_sample_speed(s->voice, velocity);
    }
    return 1;
}
uint8_t play_once(const NamedSound* sound, const Vec* where, const Vec* velocity, uint32_t choice, float volume) {
    Local<VoiceSlot> slot;
    VoiceSlot::construct(&*slot);
    const uint32_t plays = VoiceSlot::play(&*slot, sound, where, velocity, choice, 1, 1, -1);
    VoiceSlot::set_volume(&*slot, volume);
    VoiceSlot::forget(&*slot);
    return uint8_t(plays);
}

// ---- sounds that entities take along
AttachedSource* AttachedSource::construct(AttachedSource* s) {
    VoiceSlot::construct(&s->slot);
    s->table = old::kAttachedSourceTable;
    s->entity = {};
    NamedSound::construct(&s->sound, 0);
    clear(s->link);
    return s;
}
static void detach(AttachedSource* s) {
    if (s->entity) old::remove_component(s->entity.get(), s);
    s->entity = {};
    leave_if_listed(s->link);
    VoiceSlot::stop(&s->slot);
}
void AttachedSource::destruct(AttachedSource* s) {
    s->table = old::kAttachedSourceTable;
    detach(s);
    NamedSound::destruct(&s->sound);
    s->table = old::kNoComponentTable;
    VoiceSlot::destruct(&s->slot);
}
AttachedSource* AttachedSource::destroy(AttachedSource* s, uint32_t with_memory) {
    destruct(s);
    if (with_memory & 1) release_sound(s);
    return s;
}
void AttachedSource::owner_goes(AttachedSource* s, Entity*) {
    detach(s);
    leave_if_listed(s->link);                             // the original does both a second time
    VoiceSlot::stop(&s->slot);
}
static uint8_t follow(AttachedSource* s) {
    const Vec* const place = port::virtual_call<const Vec*>(s->entity.get(), 13);
    return VoiceSlot::move(&s->slot, place, nullptr, &s->sound);
}
void AttachedSource::attach(AttachedSource* s, Entity* entity) {
    if (s->entity) old::remove_component(s->entity.get(), s);
    s->entity = to_ptr(entity);
    if (entity) {
        old::add_component(entity, s);
        follow(s);
        return;
    }
    leave_if_listed(s->link);
    VoiceSlot::stop(&s->slot);
}
static AttachedSource* attached_at(const zge::Link* l) { return guest::ptr<AttachedSource>(guest::to_guest(l) - offsetof(AttachedSource, link)); }
void create_attached_sources() { clear(old::attached_sources()); }
void forget_attached_sources() {
    zge::Link& all = old::attached_sources();
    while (all.next.get() != &all) detach(attached_at(all.next.get()));
}
uint8_t update_attached_sources() {
    zge::Link& all = old::attached_sources();
    for (const zge::Link* l = all.next.get(); l != &all;) {
        AttachedSource* const s = attached_at(l);
        l = l->next.get();
        if (!s->entity || !follow(s)) detach(s);
    }
    return 1;
}

// ---- sounds at places
void create_source_lists() {
    clear(old::playing_sources());
    clear(old::resting_sources());
    old::current_source() = 0;
}
void forget_sources() {
    for (zge::Link* const list : {&old::playing_sources(), &old::resting_sources()})
        while (list->next.get() != list) {
            Source* const s = guest::ptr<Source>(list->next.value - offsetof(Source, link));
            leave(s->link);
            if (!(s->flags & Source::Repeats)) {
                clear(s->link);
                continue;
            }
            s->link = {};
            NamedSound::destruct(&s->sound);
            VoiceSlot::destruct(&s->slot);
            release_sound(s);
        }
    old::current_source() = 0;
}
void update_sources(float) {
    constexpr uint32_t kMost = 30;                         // in one step; the next one goes on behind them
    zge::Link& all = old::playing_sources();
    const addr end = guest::to_guest(&all);
    addr& at = old::current_source();
    if (!at || at == end) at = all.next.value;
    for (uint32_t i = 0; i < kMost; ++i) {
        if (at == end) {
            at = all.next.value;
            if (at == end) return;
        }
        Source* const s = guest::ptr<Source>(at - offsetof(Source, link));
        const addr next = s->link.next.value;
        if (s->slot.flags & 1) VoiceSlot::move(&s->slot, &s->place, nullptr, &s->sound);
        else if (s->flags & Source::Wanted) Source::start(s, nullptr, nullptr, 0, 1);
        else Source::stop(s);
        at = next;
    }
}

// ---- speech
static Speech* speech_at(const zge::Link* l) { return guest::ptr<Speech>(guest::to_guest(l) - offsetof(Speech, link)); }
void construct_speech_slots() {
    for (uint32_t i = 0; i < old::kSpeeches; ++i) VoiceSlot::construct(&guest::ptr<Speech>(old::kSpeechMemory)[i].slot);
    zge::at_exit(old::kEndSpeechSlots);
}
void destruct_speech_slots() {
    for (uint32_t i = old::kSpeeches; i--;) VoiceSlot::destruct(&guest::ptr<Speech>(old::kSpeechMemory)[i].slot);
}
void create_speeches() {
    for (uint32_t i = 0; i < old::kSpeeches; ++i) {
        Speech* const s = guest::ptr<Speech>(old::kSpeechMemory) + i;
        append(old::free_speeches(), s->link);
        VoiceSlot::construct(&s->slot);
    }
}
void forget_speeches() {
    clear(old::speeches());
    clear(old::free_speeches());
}
void Speech::begin(Speech* s, uint32_t speaker, float lasts) {
    constexpr float kPart = 4.65661287e-10f;               // 1 / 2^31
    s->speaker = speaker;
    s->variant = uint8_t(int32_t(float((int32_t(zge::next_random() & 0x7fffffff) * x87(kPart)) * 2)));
    s->lasts = lasts;
    s->time = 0;
    leave(s->link);
    append(old::speeches(), s->link);
    uint8_t& count = old::noted_variant_count();
    if (old::notes_variants()) old::noted_variants()[count++] = s->variant;
    else if (count) s->variant = old::noted_variants()[--count];
}
void Speech::end(Speech* s) {
    VoiceSlot::forget(&s->slot);
    leave(s->link);
    zge::Link& free = old::free_speeches();
    s->link = {free.next, to_ptr(&free)};
    free.next->previous = to_ptr(&s->link);
    free.next = to_ptr(&s->link);
}
Speech* Speech::of(uint32_t speaker, float lasts) {
    zge::Link& all = old::speeches();
    if (speaker)
        for (const zge::Link* l = all.next.get(); l != &all; l = l->next.get()) if (speech_at(l)->speaker == speaker) return speech_at(l);
    zge::Link& free = old::free_speeches();
    if (free.next.get() == &free) return nullptr;
    Speech* const s = speech_at(free.next.get());
    begin(s, speaker, lasts);
    return s;
}
void Speech::say(Speech* s, uint32_t name, const Vec* where, const Vec* velocity, uint32_t choice) {
    constexpr uint8_t kVariants = 3;
    if (!name) return;
    const auto find = [name](NamedSound* to, uint8_t variant) {
        const char ending[] = {'_', char('a' + variant), 0};
        NamedSound::construct(to, 0);
        NamedSound::set(to, zge::name_hash(name, ending), 0, 1);
    };
    Local<NamedSound> sound;
    find(&*sound, s->variant);
    if (sound->kind() == NamedSound::Unknown) NamedSound::set(&*sound, name, 0, 1);
    else if (sound->kind() == NamedSound::Stream && sound->value)
        for (uint8_t i = 0; i < kVariants; ++i) {
            if (i == s->variant) continue;
            Local<NamedSound> other;
            find(&*other, i);
            const bool is_heard = other->kind() == NamedSound::Stream && other->value && !old::stream_is_silent(other->value);
            NamedSound::destruct(&*other);
            if (!is_heard) continue;
            NamedSound::destruct(&*sound);
            return;
        }
    VoiceSlot::play(&s->slot, &*sound, where, velocity, choice, 1, 1, -1);
    s->time = 0;
    NamedSound::destruct(&*sound);
}
void update_speeches(float dt) {
    zge::Link& all = old::speeches();
    for (const zge::Link* l = all.next.get(); l != &all;) {
        Speech* const s = speech_at(l);
        l = l->next.get();
        const x87 time = dt + x87(s->time);
        s->time = time;
        if (time > s->lasts) Speech::end(s);
    }
}
VoiceSlot* create_speech(uint32_t speaker) { return &Speech::of(speaker, 3.4028234663852886e38f)->slot; }
VoiceSlot* Speech::speak(uint32_t speaker, uint32_t name, const Vec* where, const Vec* velocity, float lasts, uint32_t choice, VoiceSlot* slot) {
    Speech* const s = slot ? reinterpret_cast<Speech*>(reinterpret_cast<uint8_t*>(slot) - offsetof(Speech, slot)) : of(speaker, lasts);
    if (s) {
        say(s, name, where, velocity, choice);
        return &s->slot;
    }
    // All 256 are taken: it is said by one on the stack, which is ended at once. The original leaves that one in the list of the free ones when it
    // returns, so that a later speech would be written into its dead stack; ours takes it out again.
    Local<Speech> lone;
    VoiceSlot::construct(&lone->slot);
    append(old::free_speeches(), lone->link);
    VoiceSlot::construct(&lone->slot);
    begin(&*lone, speaker, 3.4028234663852886e38f);
    say(&*lone, name, where, velocity, choice);
    end(&*lone);
    leave(lone->link);
    VoiceSlot::destruct(&lone->slot);
    return nullptr;
}
void delete_speech(VoiceSlot* slot) { if (slot) Speech::end(guest::ptr<Speech>(guest::to_guest(slot) - offsetof(Speech, slot))); }
void start_noting_variants() { old::notes_variants() = 1; }
void end_noting_variants() { old::notes_variants() = 0; }
namespace {
void leave_ring(zge::Link& node) {
    zge::Link* const next = node.next.get();
    zge::Link* const previous = node.previous.get();
    if (!next || !previous || next == &node || previous == &node) return;
    next->previous = node.previous;
    previous->next = node.next;
    node.next = node.previous = {guest::to_guest(&node)};
}
}
void end_source(addr source) {
    leave_ring(guest::ref<zge::Link>(source + 0x10));
    VoiceSlot::stop(guest::ptr<VoiceSlot>(source + 4));
}
void stop_point_sound(addr sound) {
    leave_ring(guest::ref<zge::Link>(sound + 0x40));
    VoiceSlot::stop(guest::ptr<VoiceSlot>(sound + 0x34));
    guest::ref<uint8_t>(sound + 0x5c) &= ~2;
}
} // namespace xmn::world
