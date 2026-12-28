#include "sounds/sequences.h"
#include <algorithm>
#include <cstring>

namespace xmn::sounds {
using namespace original;
namespace {
constexpr uint32_t kAllSequences = 128, kAllNotes = 256, kNone = ~0u;
constexpr float kByteUnit = 0.00787401572f;                // 1 / 127
enum Operation : uint32_t {
    PlayNote, PlaySameNote, SetValue, Mark, SetRegister, Nothing5, Jump, Nothing7, Nothing8, WaitMore, SkipSome, LimitCount, SetRange, SetSide, Repeat, SetContinue, PlayCue, StopNotes, Nothing12, SetPriority, SkipByChance,
    kOperations, Long = 0x1f,                              // Long: the operation follows in a byte of its own, with four values of various kinds
};
struct Busy {
    Busy() { ++ref<uint32_t>(kSequencesInUse); }
    ~Busy() { --ref<uint32_t>(kSequencesInUse); }
};
Sequence* sequences() { return guest::ptr<Sequence>(kSequences); }
Note* notes() { return guest::ptr<Note>(kNotes); }
uint32_t dword(const uint8_t* p) { uint32_t v; std::memcpy(&v, p, 4); return v; }
int16_t word(const uint8_t* p) { int16_t v; std::memcpy(&v, p, 2); return v; }
uint32_t time_at(const uint8_t* p) {                       // of a command, without reading more of it
    const uint32_t kind = *p++ & 7;
    return kind < 3 ? 0 : kind < 6 ? *p : dword(p);
}
void forget_note(Note* n) {
    if (!(n->flags & Note::Silent)) stop_tone(n->number);
    n->flags = 0;
}
void forget_notes(Sequence* s) { for (Note* n = s->notes.get(); n; n = n->next.get()) forget_note(n); }
int32_t random_between(int32_t low, int32_t high) { return low > high ? low : int32_t(zge::next_random() % uint32_t(high - low + 1)) + low; }

const uint8_t* read_time(const uint8_t* p, uint32_t kind, uint32_t* time) {
    static constexpr uint8_t kLength[] = {0, 1, 4, 1, 2, 5, 4, 8};
    switch (kind) {
    case 1: *time = p[0]; break;
    case 2: *time = dword(p); break;
    case 4: *time = p[1]; break;
    case 5: *time = dword(p + 1); break;
    case 7: *time = dword(p + 4); break;
    default: *time = 0;
    }
    return p + kLength[kind];
}
const uint8_t* read_value(const uint8_t* p, uint32_t kind, const Sequence& s, uint16_t* value) {
    enum { Byte = 1, Random, Register, Word };
    switch (kind) {
    case Byte: *value = *p; return p + 1;
    case Random: *value = uint16_t(random_between(word(p), word(p + 2))); return p + 4;
    case Register: if (*p < 4) *value = uint8_t(s.registers[*p]); return p + 1;
    case Word: *value = uint16_t(word(p)); return p + 2;
    default: return p;
    }
}
Command read_command(Sequence* s) {                        // and goes on to the next one
    Command c{};
    const uint8_t* p = s->at.get();
    const uint8_t first = *p++;
    p = read_time(p, first & 7, &c.time);
    uint32_t operation = first >> 3;
    const bool is_long = operation == Long;
    uint16_t v[4]{};
    if (is_long) {
        const uint8_t whole_operation = *p++;
        uint8_t kinds = *p++;
        for (uint16_t& value : v) { p = read_value(p, kinds & 7, *s, &value); kinds >>= 3; }
        operation = whole_operation & 7 ? uint32_t(kNone) : whole_operation >> 3;
    } else if (operation != SkipByChance) v[0] = p[0], v[1] = p[1];
    uint32_t length = 0;
    c.operation = operation;
    c.a = v[0];
    c.b = v[1];
    switch (operation) {
    case PlayNote: c.volume = float(v[1]) * kByteUnit; length = 2; break;
    case PlaySameNote: c.operation = PlayNote; c.volume = s->note_volume; length = 1; break;
    case SetValue: case Mark: case SetRegister: case SkipSome: case LimitCount: case SetRange: case PlayCue: length = 2; break;
    case WaitMore: case SetSide: case SetPriority: case Nothing12: length = 1; break;
    case Jump: case SetContinue: c.offset = dword(p); length = 4; break;
    case Repeat: c.offset = s->at.value - s->start.value; break;
    case SkipByChance:
        c.b = p[0];
        length = uint8_t(p[1] + 2);
        c.a = uint16_t(length - 2);
        c.weights = p + 2;
        break;
    default: break;
    }
    if (!is_long) p += length;
    s->at = keep(p);
    return c;
}
void skip_commands(Sequence* s, uint32_t times, uint8_t commands) { for (uint32_t i = 0; i < times; ++i) for (uint32_t k = 0; k < commands; ++k) read_command(s); }

// The list says of every note how long it lasts after the one before it.
void insert_note(Sequence* s, Note* n) {
    Note *before = nullptr, *after = s->notes.get();
    uint32_t passed = 0;
    for (; after; after = after->next.get()) {
        const uint32_t end = after->time + passed;
        if (end > n->time) break;
        before = after;
        passed = end;
    }
    if (before) {
        before->next = keep(n);
        if (n->time != kForever) n->time -= passed;
    } else s->notes = keep(n);
    n->next = keep(after);
    if (after && after->time != kForever) after->time -= n->time;
}
const Tone* tone_in(const ToneMap& m, uint8_t note, int16_t* steps) {
    if (note < m.first || note >= m.first + m.count) return nullptr;
    const auto& t = m.tones[note - m.first];
    if (t.tone == 0xff) return nullptr;
    *steps = int16_t(t.note * 100);
    return tables_of(m.bank).tones.get() + t.tone;
}
void set_pan_of(const Sequence& s, const Note& n) {
    const float pan = n.pan + s.pan;
    set_pan(n.number, 1 > pan ? pan > -1 ? pan : -1 : 1);
}
void set_steps_of(const Sequence& s, const Note& n) { set_pitch(n.number, int16_t(s.bend + n.steps + s.steps)); }
void play_note(Sequence* s, const Command& c) {
    constexpr int32_t kMiddle = 60;                        // this note plays a tone as it was recorded
    s->note_volume = c.volume;
    const Tone* t = s->tone.get();
    const auto height = uint8_t(c.a);
    int16_t steps = int16_t((height - kMiddle) * 100);
    if (!t) {
        if (!s->map) return;
        t = tone_in(*s->map, height, &steps);
    }
    if (!t) return;
    uint32_t& next = ref<uint32_t>(kNextNote);
    uint32_t at = next;
    while (notes()[at].flags & Note::Used) {
        at = at + 1 == kAllNotes ? 0 : at + 1;
        if (at == next) return;
    }
    Note* const n = notes() + at;
    next = at + 1 == kAllNotes ? 0 : at + 1;
    n->flags = Note::Used;
    n->next = {};
    n->tone = keep(t);
    n->volume = c.volume;
    n->steps = steps;
    n->lowest = int16_t(steps - s->lowest * 100);
    n->highest = int16_t(steps + s->highest * 100);
    n->pan = s->side;
    n->front_pan = s->front;
    n->priority = s->priority;
    n->time = c.time ? std::max(s->beat * c.time >> 12, 1u) : kForever;
    if (s->flags & Sequence::IsSilent || (ref<uint32_t>(kNoNotes) && s->flags & Sequence::SilentAtTimes)) n->flags |= Note::Silent;
    else {
        n->number = new_tone(t, n->priority);
        if (n->number == kNoTone) {
            n->flags = 0;
            next = next ? next - 1 : kAllNotes - 1;
            return;
        }
        set_volume(n->number, s->own_volume * s->volume * n->volume);
        if (is_in_3d()) set_place(n->number, reinterpret_cast<const Place*>(&s->place));
        else set_pan_of(*s, *n);
        set_steps_of(*s, *n);
        start_tone(n->number);
    }
    insert_note(s, n);
}
template <class F> void for_audible(const Sequence* s, F&& f) { for (const Note* n = s->notes.get(); n; n = n->next.get()) if (!(n->flags & Note::Silent)) f(*n); }
void set_value(Sequence* s, const Command& c) {
    enum { Volume, Pan, Bend, Nothing, ToneNumber, MapNumber };
    switch (uint8_t(c.a)) {
    case Volume:
        s->own_volume = uint8_t(c.b);                      // sic: from 0 to 127, when a cue begins with 0 to 1
        for_audible(s, [&](const Note& n) { set_volume(n.number, n.volume * s->volume * s->own_volume); });
        break;
    case Pan:
        s->pan = int8_t(c.b);
        for_audible(s, [&](const Note& n) { set_pan_of(*s, n); });
        break;
    case Bend:
        s->bend = int8_t(c.b);
        for_audible(s, [&](const Note& n) { set_steps_of(*s, n); });
        break;
    case ToneNumber: s->tone = c.b == 0xffff ? Ptr<const Tone>{} : keep<const Tone>(tables_of(s->bank).tones.get() + c.b); break;
    case MapNumber: s->map = c.b == 0xff ? Ptr<const ToneMap>{} : Ptr<const ToneMap>{tables_of(s->bank).maps.get()[c.b].value}; break;
    default: break;
    }
}
void mark(Sequence* s, const Command& c) {
    const auto kind = uint8_t(c.a);
    if (kind == 1) {                                       // the end
        s->at = s->start;
        if (s->flags & Sequence::Repeats) s->notes = {};
        else s->state = Sequence::Ended;
    }
    if (s->on_mark) plain<void(addr, uint32_t, uint32_t)>(s->on_mark)(s->context, kind, uint8_t(c.b));
}
void end_or_continue(Sequence* s) {
    const Busy busy;
    const uint32_t mode = s->flags & Sequence::Mode;
    if (mode) {
        s->state = Sequence::Ended;
        if (mode != 1) s->flags |= Sequence::RunsOn;
        return;
    }
    forget_notes(s);
    s->notes = {};
    if (!s->continue_at) { s->state = Sequence::Ended; return; }
    s->at = s->continue_at;
    s->wait += time_at(s->at.get()) << 12;
    s->continue_at = {};
}
void limit_count(Sequence* s, const Command& c) {          // of sequences that play the same track
    enum { Oldest, Quietest, Itself };
    uint32_t count = 0, least = ~0u;
    int32_t found = -1;
    for (uint32_t i = 0; i < kAllSequences; ++i) {
        const Sequence& o = sequences()[i];
        if (!(o.flags & Sequence::Used) || o.start.value != s->start.value || o.flags & Sequence::WasCut) continue;
        ++count;
        if (c.b == Oldest) {
            if (o.order >= least) continue;
            least = o.order;
        } else if (c.b == Quietest) {
            if (!(x87(least) > x87(o.volume))) continue;   // sic: 0 to 127 against 0 to 1
            least = uint32_t(whole(float(x87(o.volume) * 127)));
        } else if (c.b != Itself || &o != s) continue;
        found = int32_t(i);
    }
    if (count <= c.a) return;
    Sequence* const one = sequences() + found;
    if (one == s) s->state = Sequence::Ended;
    else end_or_continue(one);
    one->flags |= Sequence::WasCut;
}
void play_cue(const Sequence& s, const Command& c) {
    const Cue* const cue = tables_of(s.bank).cues.get() + c.a;
    const float volume = uint8_t(c.b);
    const uint8_t number = new_sequence(cue, Sequence::ForgetsItself);
    if (number == kNoSequence) return;
    if (is_in_3d()) set_sequence_place(number, volume, &s.place);
    else set_sequence_pan(number, volume, s.side, s.front);
    set_sequence_steps(number, 0);
    start_sequence(number);
}
void run(Sequence* s, const Command& c) {
    switch (c.operation) {
    case PlayNote: play_note(s, c); break;
    case SetValue: set_value(s, c); break;
    case Mark: mark(s, c); break;
    case SetRegister: s->registers[uint8_t(c.a)] = uint8_t(c.b); break;
    case Jump: s->at.value = s->start.value + c.offset; break;
    case SetContinue: s->continue_at.value = s->start.value + c.offset; break;
    case WaitMore: s->wait += uint32_t(c.a) << 12; break;
    case SkipSome: skip_commands(s, uint8_t(zge::next_random() % c.a), uint8_t(c.b)); break;
    case LimitCount: limit_count(s, c); break;
    case SetRange: s->lowest = uint8_t(c.a); s->highest = uint8_t(c.b); break;
    case SetSide: s->side = int8_t(int32_t(c.a) * 255 / 127); break;
    case Repeat:                                           // this command again, until all notes have ended
        if (!s->notes) break;
        s->wait += s->tick;
        s->at.value = s->start.value + c.offset;
        break;
    case PlayCue: play_cue(*s, c); break;
    case StopNotes: forget_notes(s); s->notes = {}; break;
    case SetPriority: s->priority = uint8_t(c.a); break;
    case SkipByChance: {
        const auto chance = uint8_t(zge::next_random());
        uint32_t times = 0;
        while (times < uint8_t(c.a) && chance > c.weights[times]) ++times;
        skip_commands(s, times, uint8_t(c.b));
        break;
    }
    default: break;
    }
}
bool still_sounds(const Note& n) { return n.time && state_of_tone(n.number) == Slot::Playing && guest::ptr<const uint8_t>(kSlotOfTone)[n.number * 2 + 1] != kNoTone; }
void update_sequence(Sequence* s) {
    if (Note* const n = s->notes.get(); n && n->time != kForever) --n->time;
    if (s->state != Sequence::Paused) {
        for (Ptr<Note>* at = &s->notes; *at;) {
            Note* const n = at->get();
            if (still_sounds(*n)) { at = &n->next; continue; }
            forget_note(n);
            *at = n->next;
        }
    }
    const auto runs = [&] { return s->state == Sequence::Playing || s->flags & Sequence::RunsOn; };
    if (runs()) {
        uint32_t passed = s->tick;
        while (passed >= s->wait) {
            passed -= s->wait;
            const Command c = read_command(s);
            if (c.operation != kNone) run(s, c);
            if (!runs()) break;
            s->wait += time_at(s->at.get()) << 12;         // sic: on top of the time that is over
        }
        s->wait = runs() ? s->wait - passed : 0;
    }
    if (s->state == Sequence::Ended && !(s->flags & Sequence::RunsOn) && !s->notes && s->flags & Sequence::ForgetsItself) stop_sequence(uint8_t(s - sequences()));
}
}
int start_mixer() {
    std::fill_n(sequences(), kAllSequences, Sequence{});
    std::fill_n(notes(), kAllNotes, Note{});
    ref<uint32_t>(kSequenceCount) = ref<uint32_t>(kNextSequence) = ref<uint32_t>(kNextNote) = ref<uint32_t>(kNoNotes) = 0;
    return 0;
}
void end_mixer() { for (uint32_t i = 0; i < kAllSequences; ++i) if (sequences()[i].flags & Sequence::Used) stop_sequence(uint8_t(i)); }
void update_mixer() {
    if (ref<uint32_t>(kSequencesInUse)) return;
    uint32_t left = ref<uint32_t>(kSequenceCount);
    for (uint32_t i = 0; left && i < kAllSequences; ++i) {
        if (!(sequences()[i].flags & Sequence::Used)) continue;
        update_sequence(sequences() + i);
        --left;
    }
}
uint8_t new_sequence(const Cue* cue, uint32_t flags) {
    const Busy busy;
    uint32_t& next = ref<uint32_t>(kNextSequence);
    const uint32_t first = next;
    uint32_t at = first;
    while (sequences()[at].flags & Sequence::Used) {
        at = at + 1 == kAllSequences ? 0 : at + 1;
        if (at == first) return kNoSequence;
    }
    Sequence& s = sequences()[at];
    next = at + 1 == kAllSequences ? 0 : at + 1;
    s.flags = uint16_t(Sequence::Used | (flags & 0x3fc));
    s.state = Sequence::Ended;
    s.start = s.at = {cue->track.value + 4};
    const uint32_t rate = steps_per_second();
    s.note_volume = s.volume = 1;
    s.notes = {};
    s.tick = 1000 * 4096 / rate;
    s.beat = (rate << 12) / 1000;
    s.own_volume = float(cue->volume) * kByteUnit;
    s.pan = float(cue->pan) * kByteUnit;
    s.order = ref<uint32_t>(kSequencesStarted)++;
    s.front_pan = 0;
    s.bend = 0;
    s.steps = 0;
    s.cue = keep(cue);
    constexpr uint8_t kWholeRange = 0xb0;
    s.lowest = s.highest = kWholeRange;
    s.side = s.front = 0;
    s.priority = 0x7f;
    s.continue_at = {};
    s.place.x = s.place.y = s.place.z = 0;
    const Tables* const t = cue->tone != 0xff || cue->map != 0xff ? &tables_of(s.bank) : nullptr; // sic: the bank of the cue that had this place before
    s.tone = cue->tone != 0xff ? keep<const Tone>(t->tones.get() + cue->tone) : Ptr<const Tone>{};
    s.map = cue->map != 0xff ? Ptr<const ToneMap>{t->maps.get()[cue->map].value} : Ptr<const ToneMap>{};
    s.bank = cue->bank;
    ++ref<uint32_t>(kSequenceCount);
    return uint8_t(at);
}
void start_sequence(uint8_t number) {
    const Busy busy;
    Sequence* const s = sequences() + number;
    if (s->state == Sequence::Paused) for_audible(s, [](const Note& n) { start_tone(n.number); });
    else {
        forget_notes(s);
        s->at = s->start;
        s->notes = {};
        s->wait = time_at(s->at.get()) << 12;
    }
    s->flags &= ~Sequence::WasCut;
    s->state = Sequence::Playing;
}
void stop_sequence(uint8_t number) {
    const Busy busy;
    Sequence* const s = sequences() + number;
    forget_notes(s);
    --ref<uint32_t>(kSequenceCount);
    s->flags = 0;
    s->notes = {};
    ref<uint32_t>(kNextSequence) = number;
}
uint8_t state_of_sequence(uint8_t number) { const Sequence& s = sequences()[number]; return s.flags & Sequence::RunsOn ? uint8_t(Sequence::Playing) : s.state; }
void set_sequence_speed(uint8_t number, float factor) {
    Sequence& s = sequences()[number];
    const x87 rate = steps_per_second();
    s.tick = uint32_t(whole(float(x87(factor) * 4096000 / rate)));
    s.beat = uint32_t(whole(float(rate * factor * 4.09600019f)));
}
void set_sequence_steps(uint8_t number, int16_t steps) {
    Sequence* const s = sequences() + number;
    s->steps = steps;
    for_audible(s, [&](const Note& n) { set_steps_of(*s, n); });
}
void set_sequence_place(uint8_t number, float volume, const zge::Vector* place) {
    Sequence* const s = sequences() + number;
    s->volume = volume;
    std::memcpy(&s->place, place, sizeof(s->place));
    for_audible(s, [&](const Note& n) {
        set_volume(n.number, s->own_volume * n.volume * s->volume);
        set_place(n.number, reinterpret_cast<const Place*>(place));
    });
}
void set_sequence_pan(uint8_t number, float volume, float pan, float front_pan) {
    Sequence* const s = sequences() + number;
    s->volume = volume;
    s->pan = pan;
    s->front_pan = front_pan;
    for_audible(s, [&](const Note& n) {
        set_volume(n.number, s->own_volume * n.volume * s->volume);
        set_pan_of(*s, n);
    });
}
} // namespace xmn::sounds
