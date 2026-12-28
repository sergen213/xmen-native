#include "sounds/voices.h"
#include "sounds/sequences.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace xmn::sounds {
using namespace original;
namespace {
constexpr uint32_t kVoicesInAll = 256, kMostHeard = 100;
constexpr uint32_t kIsTone = 1, kIsSequence = 2;
constexpr float kLeastRatio = 0.00999999978f, kMostRatio = 3.95000005f, kCentsPerLog = 3986.31372f; // of frequencies
Ears& ears_at(uint32_t n) { return guest::ptr<Ears>(kEars)[uint8_t(n)]; }
Ears* ears_of(Link* l) { return reinterpret_cast<Ears*>(reinterpret_cast<uint8_t*>(l) - offsetof(Ears, link)); }
uint8_t& ears_count() { return ref<uint8_t>(kEarsCount); }
Voice& voice_at(uint32_t n) { return guest::ptr<Voice>(kVoices)[uint16_t(n)]; }
Voice* voice_of(Link* l) { return reinterpret_cast<Voice*>(reinterpret_cast<uint8_t*>(l) - offsetof(Voice, link)); }
Link* playing() { return ring(kPlaying); }
float& now() { return ref<float>(kVoiceClock); }
uint32_t& heard() { return ref<uint32_t>(kSoundingVoices); }
int16_t cents_of(float ratio) { return int16_t(whole(float(logarithm(ratio) * kCentsPerLog))); }

} // namespace
float loudness_at(const Falloff& f, float distance, const Bus* bus) {
    float l = 1;                                            // without a place and between near and full
    if (distance != kFar) {
        if (f.near > distance) {
            const float into = f.near - distance;
            l = (f.near - into) / (f.near_curve * into + f.near);
        } else if (!(f.full >= distance)) {
            if (distance >= f.far) l = 0;
            else {
                const float into = distance - f.full, all = f.far_end - f.full;
                l = (all - into) / (f.far_curve * into + all);
            }
        }
    }
    return bus ? bus->level * l : l;
}
namespace {
} // namespace
void find_pan(const Ears& e, const Place& p, float distance, float side, float front, float* pan, float* front_pan) {
    if (distance == 0) {
        *pan = 0;
        *front_pan = 1;
        return;
    }
    const auto& m = e.axes;
    const float x = (m.row[0].x * p.x + m.row[1].x * p.y) + (m.row[2].x * p.z + m.row[3].x);
    const float y = (m.row[0].y * p.x + m.row[1].y * p.y) + (m.row[2].y * p.z + m.row[3].y);
    const float z = (m.row[0].z * p.x + m.row[1].z * p.y) + (m.row[2].z * p.z + m.row[3].z);
    float to_side = x * side, to_front = z * front;
    if (const float d = fast_distance(to_side, y, to_front); d > 0) {
        const float k = 1 / d;
        to_side *= k;
        to_front *= k;
    }
    const auto limit = [](float v) { return 1 > v ? v > -1 ? v : -1.0f : 1.0f; };
    *pan = limit(ref<float>(kDoppler + 8) * to_side);
    *front_pan = limit(ref<float>(kDoppler + 12) * to_front);
}
namespace {
int16_t doppler_steps(const Ears& e, float distance, const Falloff& f, const Place& p, const Place* velocity, float seconds) {
    const float factor = ref<float>(kDoppler), speed_of_sound = ref<float>(kDoppler + 4);
    if (!velocity || factor == 0 || seconds == 0 || f.doppler == 0 || !e.is_steady) return 0;
    const float x = (p.x - velocity->x * seconds) - (e.place.x - e.velocity.x * seconds);
    const float y = (p.y - velocity->y * seconds) - (e.place.y - e.velocity.y * seconds);
    const float z = (p.z - velocity->z * seconds) - (e.place.z - e.velocity.z * seconds);
    const float speed = (distance - fast_distance(x, y, z)) / seconds * (f.doppler * factor);
    const float ratio = (speed_of_sound - speed) / speed_of_sound;
    return cents_of(kMostRatio > ratio ? ratio > kLeastRatio ? ratio : kLeastRatio : kMostRatio);
}

// ---- one voice
void rank(Voice* v) {
    const float l = v->volume * v->loudness, quiet = v->priority_when_quiet;
    if (l == 0) { v->rank = 1; return; }
    const float r = (1 - v->priority) * (1 - quiet) + (1 - l) * quiet;
    v->rank = 1 > r ? r : 1;
}
void update_voice(Voice* v, float seconds, bool only_loudness, float per_second) {
    const auto* const place = v->flags & Voice::HasNoPlace ? nullptr : reinterpret_cast<const Place*>(&v->place);
    auto* const velocity = reinterpret_cast<Place*>(&v->velocity);
    Heard h{};
    if (only_loudness) h.loudness = &v->loudness;
    else {
        h.steps = &v->doppler;
        if (!is_in_3d()) { h.pan = &v->pan; h.front_pan = &v->front_pan; }
    }
    hear_from(place, &v->settings->falloff, velocity, h.loudness, h.pan, h.front_pan, h.steps, v->side, v->front, v->settings->bus.get(), seconds);
    if (v->flags & Voice::FindsVelocity && seconds != 0 && !only_loudness) {
        velocity->x = v->place.x - v->last_place.x;
        velocity->y = v->place.y - v->last_place.y;
        velocity->z = v->place.z - v->last_place.z;
        velocity->x *= per_second;
        velocity->y *= per_second;
        velocity->z *= per_second;
        std::memcpy(&v->last_place, &v->place, sizeof(Place));
    }
    if (only_loudness) rank(v);
}
void stop_what_plays(Voice* v) {
    if (Bus* const b = v->settings->bus.get()) end_use(b);
    const auto number = uint8_t(v->handle >> 2);
    if ((v->handle & 3) == kIsTone) stop_tone(number);
    else stop_sequence(number);
    v->handle = uint16_t(kNoVoice);
    --heard();
}
} // namespace
void end_voice(Voice* v, uint32_t why) {                   // why: 1: another one needs its place
    const uint32_t number = v->number();
    unlink(&v->link);
    link_after(ring(kFreeVoices), &v->link);
    if (v->handle != kNoVoice) stop_what_plays(v);
    v->flags = 0;
    if (v->ended) plain<void(uint32_t, uint32_t, addr)>(v->ended)(number, why, v->context);
    v->ended = v->context = 0;
    --ref<uint32_t>(kVoiceCount);
}
namespace {
uint32_t why_silent(const Voice& v) { return v.flags & (Voice::StaysAlive | Voice::WaitsWhenSilent) ? 0 : 1; }
bool only_waits(const Voice& v) { return v.flags & Voice::StaysAlive && !(v.flags & Voice::WaitsWhenSilent); }
bool has_ended(uint16_t handle) {
    const auto number = uint8_t(handle >> 2);
    return (handle & 3) == kIsTone ? state_of_tone(number) == Slot::Ended : state_of_sequence(number) == Sequence::Ended;
}
uint16_t start_sound(uint32_t sound) {
    const addr at = sound & ~3u;
    const bool is_tone = (sound & 3) == kIsTone;
    const uint8_t number = is_tone ? new_tone(guest::ptr<const Tone>(at), 0x7f) : new_sequence(guest::ptr<const Cue>(at), 0);
    return number == 0xff ? uint16_t(kNoVoice) : uint16_t(number << 2 | (is_tone ? kIsTone : kIsSequence));
}
void apply(const Voice& v, int16_t wanted_steps) {
    constexpr int16_t kMost = 4800;                        // four octaves
    const int16_t steps = wanted_steps >= kMost ? kMost : wanted_steps <= -kMost ? int16_t(-kMost) : wanted_steps;
    const float volume = v.own_volume * v.volume * v.loudness;
    const auto number = uint8_t(v.handle >> 2);
    if ((v.handle & 3) == kIsTone) {
        if (is_in_3d()) set_place(number, reinterpret_cast<const Place*>(&v.place));
        else set_pan(number, v.pan);
        set_volume(number, volume);
        set_pitch(number, steps);
        return;
    }
    if (is_in_3d()) set_sequence_place(number, volume, &v.place);
    else set_sequence_pan(number, volume, v.pan, v.front_pan);
    set_sequence_steps(number, steps);
    set_sequence_speed(number, 1);
}
void move_forward(Voice* v) {                              // the loudest are first
    Link* at = v->link.previous.get();
    unlink(&v->link);
    for (at = at->previous.get(); at != playing(); at = at->previous.get()) if (v->rank > voice_of(at)->rank) break;
    link_after(at, &v->link);
}
}
float fast_distance(float x, float y, float z) {
    const auto of_two = [](float a, float b) {
        constexpr float kLong = 0.94805944f, kShort = 0.392699093f;
        a = std::fabs(a);
        b = std::fabs(b);
        return a > b ? b * kShort + a * kLong : b * kLong + a * kShort;
    };
    return of_two(of_two(x, y), z);
}
x87 logarithm(float v) {
    constexpr uint32_t kSteps = 80;
    const float* const table = guest::ptr<const float>(kLogarithms);
    const x87 at = x87(v) * 0.25f * float(kSteps) - 1;
    const auto i = uint32_t(whole(float(at)));
    const x87 part = at - x87(int32_t(i));
    return (1 - part) * table[i] + part * table[i < kSteps ? i + 1 : kSteps - 1];
}
uint8_t nearest_ears(const Place* p, bool fast, float* distance) {
    if (!p || !ears_count()) {
        *distance = kFar;
        return kNoEars;
    }
    uint8_t last = 0;                                      // sic: the last ones, not the nearest; the game has one pair
    for (Link* l = ring(kActiveEars)->next.get(); l != ring(kActiveEars); l = l->next.get()) {
        const Ears* const e = ears_of(l);
        const float x = p->x - e->place.x, y = p->y - e->place.y, z = p->z - e->place.z;
        *distance = fast ? fast_distance(x, y, z) : (x * x + y * y) + z * z;
        last = uint8_t(number_of(e, kEars));
    }
    if (!fast && *distance != 0) *distance = float(std::sqrt(x87(std::fabs(*distance))));
    return last;
}
void hear(uint8_t number, float distance, const Falloff* f, const Place* p, const Place* velocity, const Heard& h, float side, float front, const Bus* bus, float seconds) {
    const auto in_front = [&] { if (h.pan && h.front_pan) *h.pan = *h.front_pan = 0; };
    if (!f || number == kNoEars || !p) {
        if (h.loudness) *h.loudness = bus ? bus->level : 1;
        in_front();
        if (h.steps) *h.steps = 0;
        return;
    }
    if (h.loudness && (*h.loudness = loudness_at(*f, distance, bus)) == 0) {
        in_front();
        if (h.steps) *h.steps = 0;
        return;
    }
    const Ears& e = ears_at(number);
    if (h.pan && h.front_pan) find_pan(e, *p, distance, side, front, h.pan, h.front_pan);
    if (h.steps) *h.steps = doppler_steps(e, distance, *f, *p, velocity, seconds);
}
void hear_from(const Place* place, const Falloff* f, const Place* velocity, float* loudness, float* pan, float* front_pan, int16_t* steps, float side, float front, const Bus* bus, float seconds) {
    float distance = 0;
    const uint8_t ears = nearest_ears(place, true, &distance);
    hear(ears, distance, f, place, velocity, {loudness, pan, front_pan, steps}, side, front, bus, seconds);
}

// ---- ears ---------------------------------------------------------------------------------------------------------------------------
void set_doppler_factor(float v) { ref<float>(kDoppler) = v; }
x87 doppler_factor() { return ref<float>(kDoppler); }
void set_distance_factor(float v) { constexpr float kSpeedOfSound = 344; ref<float>(kDoppler + 4) = v * kSpeedOfSound; }
void set_side_pan(float v) { ref<float>(kDoppler + 8) = v; }
void set_front_pan(float v) { ref<float>(kDoppler + 12) = v; }
void place_ears(uint32_t number, const Place* p) {
    Ears& e = ears_at(number);
    std::memcpy(&e.old_place, &e.place, sizeof(Place));
    std::memcpy(&e.place, p, sizeof(Place));
    e.is_steady = ref<float>(kDoppler + 16) > fast_distance(e.place.x - e.old_place.x, e.place.y - e.old_place.y, e.place.z - e.old_place.z);
}
const zge::Vector* place_of_ears(uint32_t n) { return &ears_at(n).place; }
const zge::Vector* velocity_of_ears(uint32_t n) { return &ears_at(n).velocity; }
void turn_ears(uint32_t n, const zge::Matrix* m) { std::memcpy(&ears_at(n).axes, m, sizeof(*m)); }
void set_ears_velocity(uint32_t n, const zge::Vector* v) { std::memcpy(&ears_at(n).velocity, v, sizeof(*v)); }
void switch_ears(uint32_t n, uint32_t on) {
    Ears& e = ears_at(n);
    if (on == e.on) return;
    if (e.on) {
        --ears_count();
        unlink(&e.link);
        e.link = {};
    }
    if (on) {
        e.axes.row[3].x = e.axes.row[3].y = e.axes.row[3].z = 0;
        link_before(ring(kActiveEars), &e.link);
        ++ears_count();
    }
    e.on = uint8_t(on);
}
uint8_t count_ears() { return ears_count(); }

// ---- all voices ---------------------------------------------------------------------------------------------------------------------
int start_voices() {
    constexpr uint32_t kMostEars = 4;
    empty(ring(kActiveEars));
    empty(playing());
    empty(ring(kFreeVoices));
    for (uint32_t i = 0; i < kVoicesInAll; ++i) {
        voice_at(i).flags = 0;
        link_before(ring(kFreeVoices), &voice_at(i).link);
    }
    std::fill_n(&ears_at(0), kMostEars, Ears{});
    ears_count() = 0;
    ref<uint32_t>(kVoicesRun) = 1;
    now() = 0;
    return 0;
}
void end_voices() {
    stop_all_voices(1);
    ref<uint32_t>(kVoicesRun) = 0;
}
void forget_movement() { for (Link* l = playing()->next.get(); l != playing(); l = l->next.get()) std::memcpy(&voice_of(l)->last_place, &voice_of(l)->place, sizeof(Place)); }
void stop_all_voices(uint32_t with_ears) {
    if (!ref<uint32_t>(kVoicesRun)) return;
    while (playing()->next.get() != playing()) end_voice(voice_of(playing()->next.get()), 0);
    if (!with_ears) return;
    ref<uint32_t>(kVoiceCount) = heard() = 0;
    Link* const active = ring(kActiveEars);
    while (active->next.get() != active) switch_ears(number_of(ears_of(active->next.get()), kEars), 0);
}
void update_one_voice(Voice* v, float seconds, uint32_t only_loudness, float per_second) { update_voice(v, seconds, only_loudness != 0, per_second); }
void update_voices(float seconds) {
    const float per_second = seconds == 0 ? 0 : 1 / seconds;
    if (!ref<uint32_t>(kVoicesRun)) return;
    if (is_in_3d()) {
        const Ears& e = ears_at(0);
        place_listener(reinterpret_cast<const Place*>(&e.place), reinterpret_cast<const Place*>(&e.axes.row[2]), reinterpret_cast<const Place*>(&e.axes.row[1]));
    }
    for (Link* l = playing()->next.get(); l != playing(); l = l->next.get()) { // sic: from its new place on, so some come twice
        Voice* const v = voice_of(l);
        Link* const before = l->previous.get();
        update_voice(v, seconds, true, per_second);
        if (before != playing() && voice_of(before)->rank > v->rank) move_forward(v);
    }
    // From the loudest on, each gets something that plays. When there is no more, the quietest lose theirs.
    Link* last = playing()->previous.get();
    bool may_play = true;
    for (Link* l = playing()->next.get(); l != playing();) {
        Voice* const v = voice_of(l);
        const auto steps = int16_t(v->own_steps + v->steps + v->doppler);
        if (l == last) may_play = l->next.get() == playing();
        Link* const at = l;
        l = l->next.get();
        if (v->rank == 1 || !may_play) {
            if (!only_waits(*v)) end_voice(v, why_silent(*v));
            else if (v->handle != kNoVoice) stop_what_plays(v);
            continue;
        }
        if (v->handle != kNoVoice) {
            if (has_ended(v->handle)) { end_voice(v, 0); continue; }
            update_voice(v, seconds, false, per_second);
            apply(*v, steps);                              // sic: with the Doppler steps of the last time
            continue;
        }
        if (heard() < kMostHeard && (v->handle = start_sound(v->sound)) != kNoVoice) {
            if (Bus* const b = v->settings->bus.get()) begin_use(b);
            ++heard();
            update_voice(v, seconds, false, per_second);
            apply(*v, steps);
            const auto number = uint8_t(v->handle >> 2);
            if ((v->handle & 3) == kIsTone) start_tone(number);
            else start_sequence(number);
            continue;
        }
        l = at;                                            // once more, after another has lost its place
        if (last == at) break;
        while (true) {
            Voice* const quiet = voice_of(last);
            Link* const next = last->previous.get();
            if (only_waits(*quiet) && quiet->handle == kNoVoice) {
                last = next;
                if (next == at) break;
                continue;
            }
            last = next;
            if (only_waits(*quiet)) stop_what_plays(quiet);
            else end_voice(quiet, why_silent(*quiet));
            break;
        }
        if (last == at) may_play = false;
    }
    now() += seconds;
}
uint16_t play_cue(uint32_t cue, const Place* p, uint32_t flags, addr ended, addr context) { return play(cue | kIsSequence, p, flags, ended, context); }
uint16_t play_tone(uint32_t tone, const Place* p, uint32_t flags, addr ended, addr context) { return play(tone | kIsTone, p, flags, ended, context); }
uint16_t play(uint32_t sound, const Place* p, uint32_t flags, addr ended, addr context) {
    Settings* const s = (sound & 3) == kIsTone ? nullptr : settings_of(guest::ptr<const Cue>(sound & ~3u));
    float distance = 0;
    nearest_ears(p, true, &distance);
    connect_buses();
    if (!s || s->next_time > now()) return kNoVoice;       // a single tone has no settings: the original reads through address 0 here
    const float l = loudness_at(s->falloff, distance, s->bus.get());
    const float quiet = 1 - l;
    if (l == 0 || !(1 > quiet)) return kNoVoice;
    Voice* v;
    if (Link* const free = ring(kFreeVoices); free->next.get() != free) v = voice_of(free->next.get());
    else {
        Link* const last = playing()->previous.get();
        if (last == playing()) return kNoVoice;
        v = voice_of(last);
        if (!(v->flags & Voice::StaysAlive) || !(v->rank > quiet)) return kNoVoice;
        end_voice(v, 1);
    }
    const auto number = uint16_t(v->number());
    const float pitch_range = std::fabs(s->varies_pitch * 0.5f);
    float low = s->pitch - pitch_range, high = s->pitch + pitch_range;
    if (!(low > kLeastRatio)) low = kLeastRatio;
    if (!(kMostRatio > high)) high = kMostRatio;
    v->sound = sound;
    v->handle = uint16_t(kNoVoice);
    v->settings = keep(s);
    v->steps = 0;
    v->flags = uint16_t(flags | Voice::Used);
    v->own_steps = cents_of(fraction() * (high - low) + low);
    v->volume = 1;
    v->own_volume = between_0_and_1(random_around(s->volume, std::fabs(s->varies_volume * 0.5f)));
    v->side = v->front = 1;
    v->velocity.x = v->velocity.y = v->velocity.z = 0;
    v->unknown_82[0] = 0xff;
    v->unknown_78 = 0;
    constexpr float kUnit = 1.52590219e-05f;               // 1 / 65535
    v->priority = between_0_and_1(float(s->priority) * kUnit);
    const float when_quiet = float(s->priority_when_quiet) * kUnit;
    v->priority_when_quiet = 1 > when_quiet ? when_quiet : 1;
    place_voice(number, p);
    std::memcpy(&v->last_place, &v->place, sizeof(Place));
    v->flags |= Voice::FindsVelocity;
    unlink(&v->link);
    int32_t left = int32_t(++ref<uint32_t>(kVoiceCount)) + 1;
    Link* at = playing()->next.get();
    while (left && at != playing() && !(voice_of(at)->rank >= v->rank)) { // sic: its rank is the one of the voice that was here before
        at = at->next.get();
        --left;
    }
    if (!left) {                                           // the list is broken
        v->link = {};
        stop_all_voices(0);
        return kNoVoice;
    }
    if (at == playing()) link_after(at, &v->link);         // sic: to the front
    else link_before(at, &v->link);
    s->next_time = (fraction() - 0.5f) * s->varies_pause + s->pause + now();
    v->ended = ended;
    v->context = context;
    return number;
}
void on_voice_end(uint32_t n, addr ended, addr context) {
    voice_at(n).ended = ended;
    voice_at(n).context = context;
}
void stop_voice(uint32_t n) { end_voice(&voice_at(n), 0); }
void place_voice(uint32_t n, const Place* p) {
    Voice& v = voice_at(n);
    if (!p) { v.flags |= Voice::HasNoPlace; return; }
    std::memcpy(&v.place, p, sizeof(Place));
    v.flags &= ~Voice::HasNoPlace;
}
void move_voice(uint32_t n, const Place* velocity) {
    Voice& v = voice_at(n);
    if (!velocity) { v.flags |= Voice::FindsVelocity; return; }
    std::memcpy(&v.velocity, velocity, sizeof(Place));
    v.flags &= ~Voice::FindsVelocity;
}
void set_voice_steps(uint32_t n, uint32_t steps) { voice_at(n).steps = int16_t(steps); }
void set_voice_volume(uint32_t n, float v) { voice_at(n).volume = v; }
uint32_t voice_plays(uint32_t n) { return voice_at(n).flags >> 15; }
} // namespace xmn::sounds
