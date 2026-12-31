#include "sounds/stream_voices.h"
#include <cmath>
#include <cstring>

namespace xmn::sounds {
using namespace original;
namespace {
constexpr uint32_t kVoiceCountInAll = 32, kFileCount = 8, kSlotCount = 16;
StreamVoice& voice_at(uint32_t n) { return guest::ptr<StreamVoice>(kStreamVoices)[uint16_t(n)]; }
StreamFile& file_at(uint32_t n) { return guest::ptr<StreamFile>(kFiles)[uint16_t(n)]; }
template <class T> T* of_link(Link* l) { return reinterpret_cast<T*>(reinterpret_cast<uint8_t*>(l) - offsetof(T, link)); }
StreamVoice* voice_of(Link* l) { return of_link<StreamVoice>(l); }
bool runs() { return ref<uint32_t>(kStreamVoicesRun) != 0; }
float& now() { return ref<float>(kStreamClock); }
Player* player_of(const StreamSlot& s) { return guest::ptr<Player>(s.player); }
void tell(const StreamFile& f, uint32_t voice, const Element* e, StreamFile::Change what) {
    if (f.on_change) plain<void(uint32_t, uint32_t, const Element*, uint32_t)>(f.on_change)(f.number(), voice, e, what);
}

} // namespace
void halt_stream(StreamVoice* v) {
    if (!runs() || !(v->flags & StreamVoice::Sounds)) return;
    halt_player(player_of(*v->slot));
    if (Bus* const b = v->stream->bus.get()) end_use(b);
    v->flags &= ~StreamVoice::Sounds;
}
bool take_player(StreamVoice* v) {
    if (!runs()) return true;
    Link* const free = &v->file->slots;
    if (free->next.get() == free) return false;
    StreamSlot* const s = of_link<StreamSlot>(free->next.get());
    v->slot = keep(s);
    unlink(&s->link);
    link_before(&v->file->slots_in_use, &s->link);
    return true;
}
bool give_player_back(StreamVoice* v, bool for_same_stream, bool in_any_case) {
    if (!v->slot) return false;
    if (!in_any_case && !(v->flags & StreamVoice::GivesBack) && v->rank == 1) return false;
    if (!for_same_stream || v->flags & StreamVoice::StopsAtOnce) halt_stream(v);
    StreamSlot* const s = v->slot.get();
    tell(*v->file, v->number(), s->element.get(), StreamFile::HasEnded);
    unlink(&s->link);
    link_before(&v->file->slots, &s->link);
    v->slot = {};
    if (!(v->flags & StreamVoice::Stays)) stop_stream(v->number());
    v->flags &= ~StreamVoice::Sounds;
    return true;
}
Element* choose_element(StreamVoice* v) {
    Stream& s = *v->stream;
    Element* const all = s.elements.get();
    if (s.order != Stream::ByChance && s.order != Stream::LeastUsed) {
        int32_t i = s.last;
        if (i == -1 && s.order != Stream::InOrder) i = whole(float(x87(int32_t(zge::next_random() & 0x7fffffff)) * 0x1p-31f * x87(int32_t(s.count))));
        for (uint32_t k = 0; k < s.count; ++k) {
            if (uint32_t(++i) == s.count) i = 0;
            if (!(now() >= all[i].next_time)) continue;
            s.last = i;
            return all + i;
        }
        return nullptr;
    }
    const uint32_t chance = zge::next_random() >> 1;
    uint32_t most = 0, ties = s.count;
    if (s.order == Stream::LeastUsed) {
        ties = 0;
        for (uint32_t i = 0; i < s.count; ++i) {
            if (all[i].used > most) { most = all[i].used; ties = 0; }
            ties += all[i].used == most;
        }
    }
    for (uint32_t i = 0; i < s.count; ++i) if (all[i].chance >= chance && now() >= all[i].next_time && (ties == s.count || all[i].used < most)) return all + i;
    if (s.order == Stream::LeastUsed) {
        for (uint32_t i = 0; i < s.count; ++i) if (all[i].used < most && now() >= all[i].next_time) return all + i;
        return nullptr;
    }
    Element* const last = s.count ? all + s.count - 1 : nullptr;
    return last && now() >= last->next_time ? last : nullptr;
}
Element* next_element(StreamVoice* v) {
    Element* const e = choose_element(v);
    if (!e) return nullptr;
    e->next_time = (fraction() - 0.5f) * e->varies_pause + e->pause + now();
    ++e->used;
    return e;
}
float random_volume(const Stream& s) { return between_0_and_1(s.varies_volume == 0 ? s.volume : random_around(s.volume, s.varies_volume * 0.5f)); }
int32_t random_steps(const Stream& s) {
    constexpr float kLeast = 9.99999975e-05f, kMost = 4, kOctavesPerLog = 3.32192802f, kCents = 1200;
    float p = s.varies_pitch == 0 ? s.pitch : random_around(s.pitch, s.varies_pitch * 0.5f);
    p = kMost > p ? p > kLeast ? p : kLeast : kMost;
    return int16_t(whole(float(logarithm(p) * kOctavesPerLog * kCents)));
}
bool wants_to_play(Stream* s) {
    if (!(now() >= s->next_time) || s->chance < zge::next_random()) return false;
    s->next_time = (fraction() * 2 - 1) * s->varies_pause + s->pause + now();
    return true;
}
namespace {

// ---- files --------------------------------------------------------------------------------------------------------------------------
} // namespace
uint32_t file_of_bank(uint16_t bank) {
    Link* const active = ring(kActiveFiles);
    for (Link* l = active->next.get(); l != active; l = l->next.get()) if (of_link<StreamFile>(l)->bank == bank) return of_link<StreamFile>(l)->number();
    return kNoVoice;
}
StreamSlot* open_slot(uint32_t bank, uint32_t number, uint32_t stays_empty, uint32_t bytes, Link* to) {
    Link* const free = ring(kFreeStreamSlots);
    if (free->next.get() == free) return nullptr;
    StreamSlot* const s = of_link<StreamSlot>(free->next.get());
    s->element = {};
    const Sample& sample = tables_of(uint16_t(bank)).samples.get()[number];
    s->sample = keep(&sample);
    const FileInfo* const info = file_info(sample.file, uint16_t(bank));
    s->info = keep(info);
    if (open_player(&s->player, info, bytes, stays_empty == 0, &sample) || !s->player) return nullptr;
    unlink(&s->link);
    link_before(to, &s->link);
    return s;
}
void close_slot(StreamSlot* s) {
    unlink(&s->link);
    link_before(ring(kFreeStreamSlots), &s->link);
    close_player(player_of(*s));
    s->player = 0;
    s->sample_number = 0;
    s->sample = {};
    s->info = {};
    s->element = {};
}
uint32_t load_element(StreamSlot* s, uint16_t bank, uint32_t number, Element* e, uint32_t stays_empty, StreamVoice* v) {
    if (s->sample_number != number) {
        const Sample& sample = tables_of(bank).samples.get()[number];
        const FileInfo* const info = file_info(sample.file, bank);
        if (player_of(*s)->state != Player::Stopped) halt_stream(v);
        if (change_file(player_of(*s), info, stays_empty == 0, &sample)) return 0;
        s->sample = keep(&sample);
        s->sample_number = number;
        s->info = keep(info);
    }
    s->element = keep(e);
    return 1;
}
void close_file(StreamFile* f) {
    while (f->voices.next.get() != &f->voices) stop_stream(voice_of(f->voices.next.get())->number());
    close_slot(of_link<StreamSlot>(f->slots.next.get()));
    if (f->slots.next.get() != &f->slots) return;          // sic: with more players it stays open; close_all comes again
    f->bank = uint16_t(kNoVoice);
    unlink(&f->link);
    link_before(ring(kFreeFiles), &f->link);
}
namespace {

// ---- what happens at every update ---------------------------------------------------------------------------------------------------
} // namespace
void apply_volume(const StreamVoice& v) {
    if (const StreamSlot* const s = v.slot.get()) set_loudness(player_of(*s), v.loudness * v.volume * v.own_volume, s->sample->channels > 1 ? 0 : v.pan);
}
namespace {
uint8_t find_closest_point(StreamVoice* v, float* distance, Place* where) {
    float best = kFar;
    uint8_t ears = kNoEars;
    for (zge::RingLink* l = v->zones.next.get(); l != reinterpret_cast<zge::RingLink*>(&v->zones); l = l->next.get()) {
        Zone z = *static_cast<const Zone*>(l->value.get());
        zge::Vector& centre = z.axes.row[3];
        centre.x += v->place.x;
        centre.y += v->place.y;
        centre.z += v->place.z;
        const uint8_t n = nearest_ears(reinterpret_cast<const Place*>(&centre), true, distance);
        if (n == kNoEars) break;
        const zge::Vector& e = *place_of_ears(n);
        Place p{e.x, e.y, e.z};
        z.closest(&p);
        const float d = fast_distance(p.x - e.x, p.y - e.y, p.z - e.z);
        if (!(best > d)) continue;
        best = d;
        ears = n;
        *where = p;
    }
    *distance = best;
    return ears;
}
} // namespace
void hear_stream(StreamVoice* v, float seconds) {
    const Place* place = nullptr;
    Place closest;
    float distance = 0;
    uint8_t ears = kNoEars;
    if (v->flags & StreamVoice::HasPlace) {
        if (v->flags & StreamVoice::HasZones) {
            ears = find_closest_point(v, &distance, &closest);
            place = &closest;
        } else {
            place = reinterpret_cast<const Place*>(&v->place);
            ears = nearest_ears(place, true, &distance);
        }
    }
    const auto* const velocity = v->flags & StreamVoice::HasVelocity ? reinterpret_cast<const Place*>(&v->velocity) : nullptr;
    hear(ears, distance, &v->stream->falloff, place, velocity, {&v->loudness, &v->pan, &v->front_pan, &v->doppler}, v->side, v->front, v->stream->bus.get(), seconds);
    const float l = v->volume * v->own_volume * v->loudness, quiet = v->priority_when_quiet;
    if (l == 0) { v->rank = 1; return; }
    const float r = (1 - v->priority) * (1 - quiet) + (1 - l) * quiet;
    v->rank = 1 > r ? r : 1;
}
namespace {
void move_forward(StreamVoice* v, Link* head) {
    Link* at = v->link.previous.get();
    unlink(&v->link);
    for (at = at->previous.get(); at != head; at = at->previous.get()) if (v->rank > voice_of(at)->rank) break;
    link_after(at, &v->link);
}
bool is_over(const Player& p) { return p.state == Player::Stopped || p.state == Player::Ready; }
void update_silent(StreamVoice* v) {                       // it is not among those that play, or is held
    if (v->slot) {
        Player* const p = player_of(*v->slot);
        if (p->state == Player::Playing) {
            apply_volume(*v);
            if (v->flags & StreamVoice::Held) return pause_player(p);
        }
    }
    if (now() >= v->until) return stop_stream(v->number());
    if (!(v->flags & (StreamVoice::Wanted | StreamVoice::Held)) && is_muted(*v)) return stop_stream(v->number());
    if (v->flags & StreamVoice::Wanted) give_player_back(v, false, false);
}
void update_playing(StreamVoice* v) {
    Player* const p = player_of(*v->slot);
    if (p->state == Player::Paused) return go_on(p);
    if (is_over(*p)) return stop_stream(v->number());
    apply_volume(*v);
}
void begin(StreamVoice* v) {
    Element* const e = next_element(v);
    if (!e) { give_player_back(v, false, false); return; }
    load_element(v->slot.get(), v->file->bank, e->sample, e, 0, v);
    set_repeats(player_of(*v->slot), e->repeats ? -1 : 0);
    apply_volume(*v);
    tell(*v->file, v->number(), e, StreamFile::HasBegun);
    if (!runs() || v->flags & StreamVoice::Sounds) return;
    start_player(player_of(*v->slot));
    if (Bus* const b = v->stream->bus.get()) begin_use(b);
    v->flags |= StreamVoice::Sounds;
}
} // namespace
void update_file(StreamFile* f, float seconds) {
    if (!runs()) return;
    Link* const head = &f->voices;
    for (Link* l = head->next.get(); l != head; l = l->next.get()) { // sic: from its new place on, so some come twice
        StreamVoice* const v = voice_of(l);
        Link* const before = l->previous.get();
        hear_stream(v, seconds);
        if (before != head && voice_of(before)->rank > v->rank) move_forward(v, head);
    }
    Link* last = head->previous.get();
    bool may_play = true;
    for (Link* l = head->next.get(); l != head;) {
        Link* const at = l;
        StreamVoice* const v = voice_of(at);
        if (at == last) may_play = at->next.get() == head;
        l = at->next.get();
        if (v->rank == 1 || !may_play) { update_silent(v); continue; }
        if (v->slot) { update_playing(v); continue; }
        if (now() >= v->until) { stop_stream(v->number()); continue; }
        if (take_player(v)) { begin(v); continue; }
        l = at;                                            // once more, after the least important one has given its player back
        if (last == at) return;
        while (true) {
            StreamVoice* const quiet = voice_of(last);
            last = last->previous.get();
            if (quiet->rank == v->rank) {
                last = at;
                may_play = false;
                break;
            }
            const bool given = give_player_back(quiet, quiet->stream.get() == v->stream.get(), false);
            if (last == at) may_play = false;
            if (given || last == at) break;
        }
    }
}
void start_stream_voices(addr take, addr give) {
    ref<addr>(kTakeZoneLink) = take;
    ref<addr>(kGiveZoneLink) = give;
    for (const addr head : {addr(kActiveFiles), addr(kFreeStreamVoices), addr(kFreeFiles), addr(kFreeStreamSlots)}) empty(ring(head));
    for (uint32_t i = 0; i < kSlotCount; ++i) link_before(ring(kFreeStreamSlots), &guest::ptr<StreamSlot>(kStreamSlots)[i].link);
    for (uint32_t i = 0; i < kVoiceCountInAll; ++i) link_before(ring(kFreeStreamVoices), &voice_at(i).link);
    for (uint32_t i = 0; i < kFileCount; ++i) link_before(ring(kFreeFiles), &file_at(i).link);
    ref<uint32_t>(kStreamVoicesRun) = 1;
}
void close_all_files() {
    Link* const active = ring(kActiveFiles);
    while (active->next.get() != active) close_file(of_link<StreamFile>(active->next.get()));
}
bool is_muted(const StreamVoice& v) { const Bus* const b = v.stream->bus.get(); return b && b->level == 0; }
void end_stream_voices() {
    close_all_files();
    ref<addr>(kTakeZoneLink) = ref<addr>(kGiveZoneLink) = 0;
}
void update_stream_voices(float seconds) {
    if (!runs()) return;
    Link* const active = ring(kActiveFiles);
    for (Link* l = active->next.get(); l != active; l = l->next.get()) update_file(of_link<StreamFile>(l), seconds);
    now() += seconds;
}
uint16_t open_stream_file(uint32_t bank, uint32_t sample, uint32_t stays_empty, uint32_t name, uint32_t bytes) {
    const uint32_t known = file_of_bank(uint16_t(bank));
    if (known != kNoVoice) return open_slot(bank, sample, stays_empty, bytes, &file_at(known).slots) ? uint16_t(known) : kNoVoice;
    Link* const free = ring(kFreeFiles);
    if (free->next.get() == free) return kNoVoice;
    StreamFile* const f = of_link<StreamFile>(free->next.get());
    empty(&f->slots);
    if (!open_slot(bank, sample, stays_empty, bytes, &f->slots)) return kNoVoice;
    unlink(&f->link);
    link_before(ring(kActiveFiles), &f->link);
    empty(&f->voices);
    empty(&f->slots_in_use);
    f->bank = uint16_t(bank);
    f->name = name;
    f->on_change = f->context = 0;
    return uint16_t(f->number());
}
void on_file_change(uint32_t n, addr call, addr context) {
    if (!runs()) return;
    file_at(n).on_change = call;
    file_at(n).context = context;
}
void visit_voices(uint32_t n, addr visit, uint32_t argument) {
    Link* const head = &file_at(n).voices;
    for (Link* l = head->next.get(); l != head;) {
        const uint32_t number = voice_of(l)->number();
        l = l->next.get();
        if (!plain<int(uint32_t, uint32_t)>(visit)(number, argument)) return;
    }
}
uint16_t bank_of_file(uint32_t n) { return file_at(n).bank; }

// ---- one voice ----------------------------------------------------------------------------------------------------------------------
uint16_t play_stream(Stream* s, const Place* p, const Place* velocity, uint32_t gives_back, uint32_t stays, uint32_t stops_at_once, addr ended, addr context) {
    if (!wants_to_play(s)) return kNoVoice;
    Link* const free = ring(kFreeStreamVoices);
    if (free->next.get() == free) return kNoVoice;
    StreamVoice* const v = voice_of(free->next.get());
    const auto number = uint16_t(v->number());
    StreamFile* const f = &file_at(file_of_bank(s->bank));
    v->pan = v->front_pan = v->loudness = v->rank = 0;
    v->stream = keep(s);
    v->flags = StreamVoice::Used;
    v->slot = {};
    v->file = keep(f);
    v->doppler = 0;
    v->until = kFar;
    v->own_volume = random_volume(*s);
    const addr take = ref<addr>(kTakeZoneLink), give = ref<addr>(kGiveZoneLink);
    zge::create(&v->zones, take ? take : kAllocateLink, give ? give : kReleaseLink);
    v->ended = ended;
    v->context = context;
    v->own_steps = int16_t(random_steps(*s));
    v->volume = 1;
    place_stream(number, p);
    move_stream(number, velocity);
    v->side = v->front = 1;
    v->flags |= uint16_t(StreamVoice::Wanted | (gives_back ? StreamVoice::GivesBack : 0) | (stays ? StreamVoice::Stays : 0) | (stops_at_once ? StreamVoice::StopsAtOnce : 0));
    constexpr float kUnit = 1.52590219e-05f;               // 1 / 65535
    v->priority = between_0_and_1(float(s->priority) * kUnit);
    const float when_quiet = float(s->priority_when_quiet) * kUnit;
    v->priority_when_quiet = 1 > when_quiet ? when_quiet : 1;
    v->ends_with_scene = 0;
    unlink(&v->link);
    link_before(&f->voices, &v->link);
    if (f->on_change && is_muted(*v)) {                    // nobody would hear it: over at once
        if (Element* const e = next_element(v)) {
            tell(*f, number, e, StreamFile::HasBegun);
            tell(*v->file, number, e, StreamFile::HasEnded);
        }
        stop_stream(number);
    }
    return number;
}
void on_stream_end(uint32_t n, addr ended, addr context) {
    voice_at(n).ended = ended;
    voice_at(n).context = context;
}
void set_stream_state(uint32_t n, uint32_t state) {
    uint16_t& flags = voice_at(n).flags;
    flags &= ~(StreamVoice::Wanted | StreamVoice::Held);
    if (state == 1) flags |= StreamVoice::Wanted;
    if (state == 2) flags |= StreamVoice::Held;
}
uint32_t stream_plays(uint32_t n) { return voice_at(n).flags & StreamVoice::Used; }
uint32_t stream_sounds(uint32_t n) { const StreamSlot* const s = voice_at(n).slot.get(); return s && player_of(*s)->state == Player::Playing; }
uint32_t stream_stays(uint32_t n) { return voice_at(n).flags & StreamVoice::Stays; }
void stop_stream(uint32_t n) {
    StreamVoice* const v = &voice_at(n);
    give_player_back(v, false, true);
    unlink(&v->link);
    link_before(ring(kFreeStreamVoices), &v->link);
    v->file = {};
    v->flags = 0;
    zge::clear(&v->zones);
    if (v->ended) plain<void(uint32_t, uint32_t, addr)>(v->ended)(n, 0, v->context);
    v->ended = v->context = 0;
}
void place_stream(uint32_t n, const Place* p) {
    StreamVoice& v = voice_at(n);
    if (!p) { v.flags &= ~StreamVoice::HasPlace; return; }
    std::memcpy(&v.place, p, sizeof(Place));
    v.flags |= StreamVoice::HasPlace;
}
const zge::Vector* place_of_stream(uint32_t n) { return voice_at(n).flags & StreamVoice::HasPlace ? &voice_at(n).place : nullptr; }
void move_stream(uint32_t n, const Place* velocity) {
    StreamVoice& v = voice_at(n);
    if (!velocity) { v.flags &= ~StreamVoice::HasVelocity; return; }
    std::memcpy(&v.velocity, velocity, sizeof(Place));
    v.flags |= StreamVoice::HasVelocity;
}
void add_zone(uint32_t n, const Zone* z) {
    StreamVoice& v = voice_at(n);
    zge::append(&v.zones, const_cast<Zone*>(z));
    v.flags |= StreamVoice::HasZones;
}
namespace {
zge::RingLink* find_zone(StreamVoice& v, const Zone* z) {
    for (zge::RingLink* l = v.zones.next.get(); l != reinterpret_cast<zge::RingLink*>(&v.zones); l = l->next.get()) if (l->value.get() == z) return l;
    return nullptr;
}
}
uint32_t has_zone(uint32_t n, const Zone* z) { return find_zone(voice_at(n), z) != nullptr; }
void remove_zone(uint32_t n, const Zone* z) {              // it must be there
    StreamVoice& v = voice_at(n);
    zge::RingLink* const l = find_zone(v, z);
    l->next->previous = l->previous;
    l->previous->next = l->next;
    l->next = l->previous = {};
    v.zones.release(l);
    if (!has_any_zone(n)) v.flags &= ~StreamVoice::HasZones;
}
uint32_t has_any_zone(uint32_t n) { StreamVoice& v = voice_at(n); return v.zones.next.get() != reinterpret_cast<zge::RingLink*>(&v.zones); }
void set_stream_volume(uint32_t n, float volume) { voice_at(n).volume = volume; }
void stop_stream_in(uint32_t n, float seconds) { voice_at(n).until = seconds == kFar ? kFar : now() + seconds; }
uint16_t voice_of_stream(const Stream* s) {
    Link* const active = ring(kActiveFiles);
    for (Link* l = active->next.get(); l != active; l = l->next.get()) {
        Link* const head = &of_link<StreamFile>(l)->voices;
        for (Link* k = head->next.get(); k != head; k = k->next.get()) if (voice_of(k)->stream.get() == s) return uint16_t(voice_of(k)->number());
    }
    return kNoVoice;
}
void end_with_scene(uint32_t n, uint32_t on) { voice_at(n).ends_with_scene = on; }
uint32_t ends_with_scene(uint32_t n) { return voice_at(n).ends_with_scene; }
uint32_t may_start(const Stream* s) { return now() >= s->next_time; }
} // namespace xmn::sounds
