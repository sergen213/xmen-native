#include "sounds/channels.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace xmn::sounds {
using namespace original;
namespace {
enum DeviceSlot : uint32_t { Release = 2, CreateBuffer = 3, SetLevel = 6 };
enum BufferSlot : uint32_t { Query = 0, GetPosition = 4, GetStatus = 9, Lock = 11, Play = 12, SetPosition = 13, SetFormat = 14, SetVolume = 15, SetPan = 16, SetFrequency = 17, Stop = 18, Unlock = 19 };
enum Buffer3dSlot : uint32_t { SetMaximum = 16, SetMinimum = 17, SetPlace = 19 };
enum ListenerSlot : uint32_t { GetAll = 3, SetAll = 10, SetTurn = 13, SetListenerPlace = 14, Commit = 17 };
constexpr uint32_t kSlotCount = 24, kTones = 254, kCachedCount = 256, kIsPlaying = 1, kIsLooping = 4;
constexpr uint32_t kDeferred = 1;                          // counts with the next Commit
struct Format { uint16_t tag, channels; uint32_t rate, bytes_per_second; uint16_t block, bits; uint32_t rest; };
struct Description { uint32_t size, flags, bytes, reserved; Ptr<Format> format; uint32_t algorithm[4]; };
struct ToneSlot { uint8_t is_used, slot; };                // slot 0xff: none

Slot* slots() { return guest::ptr<Slot>(kSlots); }
ToneSlot& tone(uint8_t number) { return guest::ptr<ToneSlot>(kSlotOfTone)[number]; }
Cached* cached() { return guest::ptr<Cached>(kCached); }
bool runs() { return ref<uint32_t>(kLibraryRuns) != 0; }
uint32_t& in_3d() { return ref<uint32_t>(kIn3d); }
Slot* slot_of(uint8_t number) { return tone(number).slot == 0xff ? nullptr : slots() + tone(number).slot; }
// While one of these exists the update keeps out.
struct InUse {
    InUse() { ++ref<uint32_t>(kInUse); }
    ~InUse() { --ref<uint32_t>(kInUse); }
};
void drop(addr& object) {
    if (!object) return;
    call_object(object, Release);
    object = 0;
}
uint32_t status(addr buffer, uint32_t* failed = nullptr) {
    const port::Temporary<uint32_t> s;
    const int32_t result = call_object(buffer, GetStatus, &*s);
    if (failed) *failed = uint32_t(result);
    return *s;
}
uint32_t frequency(uint32_t rate, uint32_t pitch) { return uint32_t(std::clamp(int32_t(rate * pitch >> 12), 100, 200000)); }
// The base ten logarithm as the original computes it (fldlg2, fyl2x); the C library takes another way near 1.
x87 log10_of(x87 v) {
    x87 two, result;
    asm("fldlg2" : "=t"(two));
    asm("fyl2x" : "=t"(result) : "0"(v), "u"(two) : "st(1)");
    return result;
}
void describe(Description* d, Format* f, const Sample& s, bool as_3d) {
    f->tag = 1;
    f->channels = s.channels;
    f->rate = s.rate;
    f->bits = s.flags & Sample::Bytes8 ? 8 : 16;
    f->block = s.flags & Sample::Bytes8 && s.channels ? 1 : 2; // sic: right for one channel only
    f->bytes_per_second = f->block * s.rate;
    d->size = sizeof(Description);
    d->bytes = s.data->bytes;
    d->format = keep(f);
    constexpr uint32_t kSpatial = 0xb0, kFlat = 0xe0;      // can be placed, or panned; both with volume and frequency
    d->flags = as_3d ? kSpatial : kFlat;
    if (as_3d) std::memcpy(d->algorithm, guest::ptr(kNoVirtualization), 16);
}
// Makes the buffer and fills it. The memory of a buffer belongs to the slot, too: a failure takes it away again.
bool fill_buffer(addr* buffer, addr* buffer_3d, const Sample& s) {
    const bool as_3d = s.channels == 1 && in_3d();
    const port::Temporary<Description> d;
    const port::Temporary<Format> f;
    const port::Temporary<addr> memory;
    const port::Temporary<uint32_t> bytes;
    describe(&*d, &*f, s, as_3d);
    if (call_object(ref<addr>(kDirectSound), CreateBuffer, &*d, buffer, 0u)) return false;
    if (call_object(*buffer, Lock, 0u, s.data->bytes, &*memory, &*bytes, 0u, 0u, 0u)) return false;
    std::memcpy(guest::ptr(*memory), guest::ptr(s.data->memory), s.data->bytes);
    call_object(*buffer, Unlock, *memory, s.data->bytes, 0u, 0u);
    *buffer_3d = 0;
    if (as_3d) call_object(*buffer, Query, addr(kBuffer3dName), buffer_3d);
    return true;
}
void set_first_values(addr buffer, const Tone& t, const Sample& s, int32_t volume, int32_t pan) {
    call_object(buffer, SetFrequency, frequency(s.rate, t.pitch));
    call_object(buffer, SetVolume, volume);
    if (s.channels == 1 && !in_3d()) call_object(buffer, SetPan, pan);
}
constexpr int32_t kPanStep = 78;                           // hundredths of a decibel; 127 of them are nearly 10000
void stop_all_tones() { for (uint32_t i = 0; i < kTones; ++i) if (tone(uint8_t(i)).is_used) stop_tone(uint8_t(i)); }
}
Cached* idle_buffer_of(const Sample* s) {
    Cached* const all = cached();
    Cached* const c = std::find_if(all, all + kCachedCount, [&](const Cached& e) { return e.sample.get() == s && !e.is_used && e.buffer; });
    return c == all + kCachedCount ? nullptr : c;
}
bool give_buffer(Slot* slot, const Tone* t, const Sample* s) {
    Cached* const all = cached();
    if (Cached* const c = idle_buffer_of(s)) {
        slot->cached = keep(c);
        slot->buffer = c->buffer;
        slot->buffer_3d = c->buffer_3d;
        call_object(slot->buffer, SetPosition, 0u);
        set_first_values(slot->buffer, *t, *s, 0, t->pan * kPanStep);
        c->is_used = 1;
        return true;
    }
    Cached* const c = std::find_if(all, all + kCachedCount, [](const Cached& e) { return !e.buffer; }); // there is always one: 24 slots, and the rest goes after ten seconds
    slot->cached = keep(c);
    if (!fill_buffer(&slot->buffer, &slot->buffer_3d, *s)) {
        drop(slot->buffer);
        c->buffer = 0;
        slot->buffer_3d = 0;
        c->is_used = 0;
        return false;
    }
    if (slot->buffer_3d) {
        call_object(slot->buffer_3d, SetMinimum, 0.0f, 0u);
        call_object(slot->buffer_3d, SetMaximum, 0.0f, 0u);
    }
    set_first_values(slot->buffer, *t, *s, 0, t->pan * kPanStep);
    c->sample = keep(s);
    c->is_used = 1;
    c->buffer = slot->buffer;
    c->buffer_3d = slot->buffer_3d;
    return true;
}
void clear_slot(Slot* s) {
    s->state = Slot::Free;
    if (s->buffer) {
        const port::Temporary<uint32_t> now;
        // sic: what the call answers is looked at, not the status it writes, so this never waits
        while (call_object(s->buffer, GetStatus, &*now) & kIsPlaying) call_system<void>(kSleep, 1u);
        s->buffer = s->buffer_3d = 0;
        s->cached->is_used = 0;
    }
    tone(s->tone_number).slot = 0xff;
    if (s->flags & Slot::FreesTone) tone(s->tone_number).is_used = 0;
}
void count_slots() {
    uint32_t n = 0;
    for (uint32_t i = 0; i < kSlotCount; ++i) n += slots()[i].buffer != 0;
    ref<uint32_t>(kSoundingSlots) = n;
}
void forget_old_buffers() {
    constexpr uint32_t kKept = 10000;                      // milliseconds
    for (uint32_t i = 0; i < kCachedCount; ++i) {
        Cached& c = cached()[i];
        if (!c.buffer || c.is_used || milliseconds() - c.last_used <= kKept) continue;
        drop(c.buffer_3d);
        drop(c.buffer);
    }
}
bool is_in_3d() { return in_3d() != 0; }
int32_t decibels(float volume) {
    static const float kSilent = 9.99999975e-06f, kHundredths = 2000;
    if (volume < kSilent) return -10000;
    const auto v = int16_t(int64_t(log10_of(volume) * kHundredths));
    return v > 0 ? 0 : v;
}
addr find_listener() {
    const port::Temporary<Description> d;
    const port::Temporary<addr> buffer, listener;
    constexpr uint32_t kPrimary = 1, k3d = 0x10;
    d->size = sizeof(Description);
    d->flags = kPrimary | k3d;
    if (call_object(ref<addr>(kDirectSound), CreateBuffer, &*d, &*buffer, 0u)) return 0;
    const int32_t result = call_object(*buffer, Query, addr(kListenerName), &*listener);
    if (*buffer) call_object(*buffer, Release);
    return result < 0 ? 0 : *listener;
}
void flatten_listener(const addr* listener) {
    struct All { uint32_t size; float place[3], velocity[3], front[3], top[3], metres, rolloff, doppler; };
    static_assert(sizeof(All) == 0x40);
    const port::Temporary<All> all;
    all->size = sizeof(All);                               // the original sets it after the first call, which then depends on what lies on the stack
    call_object(*listener, GetAll, &*all);
    all->doppler = all->rolloff = 0;
    std::ranges::fill(all->velocity, 0.0f);
    call_object(*listener, SetAll, &*all, 0u);
}
void reset_tones_and_slots() {
    for (uint32_t i = 0; i < kTones + 1; ++i) guest::ptr<ToneSlot>(kSlotOfTone)[i] = {0, 0xff};
    for (uint32_t i = 0; i < kSlotCount; ++i) {
        Slot& s = slots()[i];
        s.state = Slot::Free;
        s.cached = {};
        s.buffer = s.buffer_3d = 0;
    }
}

// ---- the library --------------------------------------------------------------------------------------------------------------------
int open_sound_library(addr* settings) {
    enum : int { NoFormat = 0x104, NoWindow, NoPrimary, NoDevice };
    constexpr uint32_t kPriorityLevel = 2, kRate = 44100;
    addr& device = ref<addr>(kDirectSound);
    addr& primary = ref<addr>(kPrimaryBuffer);
    if (create_direct_sound(0, &device, 0)) return NoDevice;
    settings[0] = window();
    int failure = call_object(device, SetLevel, settings[0], kPriorityLevel) ? NoWindow : 0;
    if (!failure) {
        const port::Temporary<Description> d;
        d->size = sizeof(Description);
        d->flags = 1;                                      // the primary buffer
        if (call_object(device, CreateBuffer, &*d, &primary, 0u)) failure = NoPrimary;
    }
    if (!failure) {
        const port::Temporary<Format> f;
        f->tag = 1;
        f->channels = settings[1] & 2 ? 1 : 2;
        f->bits = settings[1] & 1 ? 8 : 16;
        f->rate = kRate;
        f->block = uint16_t(f->bits / 8 * f->channels);
        f->bytes_per_second = f->block * kRate;
        if (call_object(primary, SetFormat, &*f)) {
            failure = NoFormat;
            call_object(primary, Release);
        }
    }
    if (failure) {
        drop(device);
        return failure;
    }
    drop(primary);
    if (in_3d()) {
        ref<addr>(kListener) = find_listener();
        flatten_listener(&ref<addr>(kListener));
    }
    reset_tones_and_slots();
    for (uint32_t i = 0; i < kCachedCount; ++i) {
        Cached& c = cached()[i];
        c.sample = {};
        c.is_used = 0;
        c.last_used = c.buffer = c.buffer_3d = 0;
    }
    if (in_3d()) flatten_listener(&ref<addr>(kListener));
    ref<uint32_t>(kLibraryRuns) = 1;
    return 0;
}
void close_sound_library() {
    stop_all_tones();
    drop(ref<addr>(kListener));
    drop(ref<addr>(kDirectSound));
    ref<uint32_t>(kLibraryRuns) = 0;
}
void reset_sound_library() {
    stop_all_tones();
    if (tone(kTones).is_used) stop_tone(kTones);
    ref<uint32_t>(kNextSlot) = 0;
}
void update_sound_library() {
    if (!runs() || ref<uint32_t>(kInUse)) return;
    ++ref<uint32_t>(kUpdates);
    for (uint32_t i = 0; i < kSlotCount; ++i) {
        Slot& s = slots()[i];
        if (s.state != Slot::Playing || !s.buffer) continue;
        uint32_t failed;
        const uint32_t now = status(s.buffer, &failed);
        if (failed) continue;
        s.cached->last_used = milliseconds();
        if ((now & ~kIsLooping) == kIsPlaying) continue;
        if (s.flags & Slot::FreesTone) {
            s.buffer = s.buffer_3d = 0;
            s.cached->is_used = 0;
            tone(s.tone_number).slot = 0xff;
            s.state = Slot::Free;
            tone(s.tone_number).is_used = 0;
        } else s.state = Slot::Ended;
    }
    count_slots();
    forget_old_buffers();
}
void release_cached() {
    for (uint32_t i = 0; i < kCachedCount; ++i) {
        Cached& c = cached()[i];
        c.sample = {};
        c.is_used = 0;
        c.last_used = 0;
        drop(c.buffer_3d);
        drop(c.buffer);
    }
}
void set_in_3d(uint32_t on) {                              // every buffer that is in use is made again
    if (!runs() || !ref<addr>(kDirectSound) || in_3d() == on) return;
    in_3d() = on;
    if (!on) drop(ref<addr>(kListener));
    else if ((ref<addr>(kListener) = find_listener())) flatten_listener(&ref<addr>(kListener));
    for (uint32_t i = 0; i < kSlotCount; ++i) {
        Slot& s = slots()[i];
        if (!s.buffer || !s.state) continue;
        const port::Temporary<uint32_t> position;
        uint32_t failed;
        const uint32_t now = status(s.buffer, &failed);
        const bool plays = !failed && (now & ~kIsLooping) == kIsPlaying;
        if (plays) {
            call_object(s.buffer, Stop);
            call_object(s.buffer, GetPosition, &*position, 0u);
        }
        drop(s.buffer_3d);
        drop(s.buffer);
        const Tone* const t = s.tone.get();
        if (!t) continue;
        const Sample& sample = tables_of(t->bank).samples.get()[t->sample];
        if (!fill_buffer(&s.buffer, &s.buffer_3d, sample)) continue;
        constexpr uint32_t kFirstQuiet = 0x80;
        set_first_values(s.buffer, *t, sample, t->volume < kFirstQuiet ? guest::ptr<const int16_t>(kLoudnessOfVolume)[t->volume] : 0, 0);
        if (Cached* const c = s.cached.get()) {
            c->is_used = 1;
            c->buffer = s.buffer;
            c->buffer_3d = s.buffer_3d;
        }
        call_object(s.buffer, SetPosition, *position);
        if (plays) call_object(s.buffer, Play, 0u, 0u, uint32_t(sample.flags & Sample::Loops));
    }
}

// ---- tones --------------------------------------------------------------------------------------------------------------------------
uint8_t new_tone(const Tone* t, uint8_t priority) {
    if (!runs()) return 0;                                 // sic: the number of the first tone
    if (t) {
        const Sample* const s = sample_of(*t);
        if (!s || s->file == 0xffff) return kNoTone;
        file_info(s->file, t->bank);
    }
    const InUse use;
    uint32_t& next = ref<uint32_t>(kNextTone);
    while (tone(uint8_t(next)).is_used) next = next + 1 == kTones ? 0 : next + 1; // forever when all are taken
    const auto number = uint8_t(next);
    tone(number) = {1, 0xff};
    next = next + 1 == kTones ? 0 : next + 1;

    uint32_t& next_slot = ref<uint32_t>(kNextSlot);
    uint32_t at = next_slot, least = at;
    uint8_t lowest = 0xff;
    const auto one_on = [](uint32_t i) { return i + 1 == kSlotCount ? 0 : i + 1; };
    bool found = false;
    do {
        if (slots()[at].state == Slot::Free) { found = true; break; }
        if (slots()[at].priority <= lowest) { lowest = slots()[at].priority; least = at; }
        at = one_on(at);
    } while (at != next_slot);
    if (!found) {
        if (priority < lowest) {
            tone(number).is_used = 0;
            return kNoTone;
        }
        at = least;
        if (slots()[at].buffer) call_object(slots()[at].buffer, Stop);
        clear_slot(slots() + at);
    }
    next_slot = one_on(at);
    Slot& s = slots()[at];
    s.state = Slot::Ended;
    s.priority = priority;
    s.flags = 0;
    s.tone_number = number;
    s.tone = keep(t);
    if (t && !give_buffer(&s, t, tables_of(t->bank).samples.get() + t->sample)) {
        tone(number).is_used = 0;
        return kNoTone;
    }
    tone(number).slot = uint8_t(at);
    return number;
}
void start_tone(uint8_t number) {
    if (!runs()) return;
    const InUse use;
    Slot* const s = slot_of(number);
    if (!s) return;
    const Sample& sample = tables_of(s->tone->bank).samples.get()[s->tone->sample];
    call_object(s->buffer, SetPosition, 0u);
    call_object(s->buffer, Play, 0u, 0u, uint32_t(sample.flags & Sample::Loops));
    s->state = Slot::Playing;
}
void stop_tone(uint8_t number) {
    const InUse use;
    if (Slot* const s = slot_of(number)) {
        call_object(s->buffer, Stop);
        s->state = Slot::Ended;
        clear_slot(s);
        tone(s->tone_number).is_used = 0;
    } else tone(number).is_used = 0;
}
void stop_slots_of(const Tone* t) {
    const InUse use;
    for (uint32_t i = 0; i < kSlotCount; ++i) if (slots()[i].state && slots()[i].tone.get() == t) stop_tone(slots()[i].tone_number);
}
uint8_t state_of_tone(uint8_t number) { const Slot* const s = slot_of(number); return s ? s->state : uint8_t(Slot::Playing); }
uint32_t set_volume(uint8_t number, float volume) {
    static const float kUnit = 0.00787401572f;             // 1 / 127
    if (!runs()) return 0;
    const InUse use;
    if (const Slot* const s = slot_of(number)) call_object(s->buffer, SetVolume, decibels(float(s->tone->volume) * kUnit * volume));
    return 0;
}
void set_pan(uint8_t number, float pan) {
    static const float kUnit = 0.00787401572f;
    const Slot* const s = slot_of(number);
    if (!s) return;
    const float p = std::clamp(float(s->tone->pan) * kUnit + pan, -1.0f, 1.0f);
    if (!s->buffer_3d && s->buffer) call_object(s->buffer, SetPan, whole(p * 10000));
}
void set_pitch(uint8_t number, int16_t cents) {
    if (!runs()) return;
    const InUse use;
    const Slot* const s = slot_of(number);
    if (!s) return;
    const Tone& t = *s->tone;
    uint32_t f = tables_of(t.bank).samples.get()[t.sample].rate * t.pitch >> 12;
    if (cents) {
        int32_t steps = cents / 100, rest = cents % 100;
        if (rest < 0) { --steps; rest += 100; }
        steps = std::clamp(steps, -36, 36);
        f = uint32_t(guest::ptr<const uint16_t>(kPitchOfOctave)[steps] * f);
        f = uint32_t(int32_t(f) >> 12) * guest::ptr<const uint16_t>(kPitchOfCent)[rest];
        f = uint32_t(std::clamp(int32_t(f) >> 12, 100, 200000));
    }
    if (s->buffer) call_object(s->buffer, SetFrequency, f);
}
uint32_t set_place(uint8_t number, const Place* p) {
    if (!runs() || !in_3d()) return 0;
    const InUse use;
    const Slot* const s = slot_of(number);
    if (s && s->buffer_3d) call_object(s->buffer_3d, SetPlace, p->x, p->y, p->z, kDeferred);
    return 0;
}
void place_listener(const Place* where, const Place* front, const Place* top) {
    if (!runs()) return;
    const addr listener = ref<addr>(kListener);
    if (where) call_object(listener, SetListenerPlace, where->x, where->y, where->z, kDeferred);
    if (front && top) call_object(listener, SetTurn, front->x * -1.0f, front->y * -1.0f, front->z * -1.0f, top->x, top->y, top->z, kDeferred);
    call_object(listener, Commit);
}
} // namespace xmn::sounds
