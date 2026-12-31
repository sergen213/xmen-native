#include "world/sound_play.h"
#include "world/anim_object.h"
#include "world/geometry.h"
#include "world/sound_ears.h"
#include "world/sound_program.h"
#include "zge/text.h"
#include "zge/xml.h"

namespace xmn::world {
namespace {
namespace old = original;
const NamedSound* named(const SoundName& s) { return reinterpret_cast<const NamedSound*>(&s); }
NamedSound* named(SoundName& s) { return reinterpret_cast<NamedSound*>(&s); }
constexpr uint32_t kCries = 2;
void stop_if_playing(VoiceSlot& s) { if (s.flags & VoiceSlot::Plays) VoiceSlot::stop(&s); }
void stop_ends(LoopPlayer* p) { for (VoiceSlot& s : p->ends) VoiceSlot::stop(&s); }
void forget_ends(LoopPlayer* p) { for (VoiceSlot& s : p->ends) VoiceSlot::forget(&s); }
void leave_if_listed(zge::Link& l) {
    if (!l.next || !l.previous || l.next.get() == &l || l.previous.get() == &l) return;
    l.next->previous = l.previous;
    l.previous->next = l.next;
    l.next = l.previous = to_ptr(&l);
}
class Key {                                                // name of an attribute
    zge::TemporaryString text_;
public:
    Key(const char* prefix, const char* name) { prefixed(&*text_, prefix, name); }
    operator const char*() const { return text_->text.get(); }
};
bool gives(const SoundName& s) { return named(s)->kind() != NamedSound::Unknown || (s.kind & SoundName::InSlot && NamedSound::name(named(s))); }
}
// ---- loops
void LoopPlayer::play_loops(LoopPlayer* p, const SoundSet* set, uint8_t on, const Vec* where, const Vec* velocity, uint32_t choice, uint8_t once) {
    if (!on) {
        for (VoiceSlot& s : p->loops) stop_if_playing(s);
        return;
    }
    VoiceSlot::play(&p->loops[0], named(set->goes_on), where, velocity, choice, once, 1, -1);
    VoiceSlot::play(&p->loops[1], named(set->goes_on_too), where, velocity, choice, once, 1, -1);
}
void LoopPlayer::update(LoopPlayer* p, const SoundSet* set, uint8_t on, const Vec* where, const Vec* velocity, uint8_t even_if_same, uint8_t with_ends,
    VoiceSlot* start, VoiceSlot* end, VoiceSlot* end_too, uint32_t choice, uint8_t with_loops, uint8_t once) {
    if (even_if_same || on != (p->is_on & 1)) {
        const auto play = [&](VoiceSlot* slot, const SoundName& sound) {
            if (slot) VoiceSlot::play(slot, named(sound), where, velocity, choice, 1, 1, -1);
            else play_once(named(sound), where, velocity, choice, 1);
        };
        if (with_ends) {
            if (on) play(start, set->starts);
            else {
                play(end, set->ends);
                play(end_too, set->ends_too);
            }
        }
        if (with_loops) {
            for (VoiceSlot& s : p->loops) stop_if_playing(s);
            play_loops(p, set, on, where, velocity, choice, once);
        }
        p->is_on = uint8_t((p->is_on & 0xfe) | (on & 1));
    }
    if (p->is_on & 1) {
        if (p->loops[0].flags & VoiceSlot::Plays) VoiceSlot::move(&p->loops[0], where, velocity, named(set->goes_on));
        if (p->loops[1].flags & VoiceSlot::Plays) VoiceSlot::move(&p->loops[1], where, velocity, named(set->goes_on_too));
    } else for (VoiceSlot& s : p->loops) VoiceSlot::stop(&s);
}
void LoopPlayer::move(LoopPlayer* p, const SoundSet* set, float dt, const Vec* where, const Vec* velocity) {
    if (p->start.flags & VoiceSlot::Plays) VoiceSlot::move(&p->start, where, velocity, named(set->starts));
    if (p->ends[0].flags & VoiceSlot::Plays) VoiceSlot::move(&p->ends[0], where, velocity, named(set->ends));
    if (p->ends[1].flags & VoiceSlot::Plays) VoiceSlot::move(&p->ends[1], where, velocity, named(set->ends_too));
    old::update_loops(p, set, dt, where, velocity);
}
void FadingPlayer::update(FadingPlayer* p, const FadingSoundSet* set, float dt, const Vec* where, const Vec* velocity, float volume, uint8_t even_if_same, uint8_t with_ends, uint32_t choice, uint8_t with_loops) {
    const float in = set->fades_in, out = set->fades_out;
    const bool on = p->flags & On;
    if (on != ((p->flags & WasOn) != 0) || even_if_same) {
        const float most = on ? out : in;
        p->time = p->time < most ? p->time : most;
        const x87 part = most != 0 && p->time != 0 ? p->time / x87(most) : x87(0);
        if (on) {
            p->time = part;
            VoiceSlot::forget(&p->start);
            LoopPlayer::update(p, set, 1, where, velocity, 0, with_ends, &p->start, &p->ends[0], &p->ends[1], choice, with_loops, 0);
        } else p->time = most != 0 && p->time != 0 ? 1 - part : x87(0);
        p->flags = uint8_t((p->flags & ~WasOn) | (p->flags & On ? WasOn : 0));
    }
    const uint8_t plays = p->is_on & 1;
    if (!(p->flags & WasOn) && !(plays && p->time < out)) {
        if ((p->flags & On) == plays) return;
        forget_ends(p);
        LoopPlayer::update(p, set, 0, where, velocity, even_if_same, with_ends, &p->start, &p->ends[0], &p->ends[1], choice, with_loops, 0);
        p->time = 0;
        return;
    }
    const auto part_of = [p](float most) { return p->time < most ? p->time / x87(most) : most / x87(most); };
    const x87 loudness = p->flags & On ? (in != 0 ? part_of(in) : x87(1)) : (out != 0 ? 1 - part_of(out) : x87(0));
    const float v = loudness * volume;
    LoopPlayer::move(p, set, dt, where, velocity);
    for (VoiceSlot& s : p->loops) if (s.flags & VoiceSlot::Plays) VoiceSlot::set_volume(&s, v);
    p->time = dt + x87(p->time);
}

// ---- what flies
void PassingPlayer::move_start(PassingPlayer* p, const PlacedSoundSet* set, const Vec* where, const Vec* velocity) { VoiceSlot::move(&p->LoopPlayer::start, where, velocity, named(set->starts)); }
void PassingPlayer::note_start(PassingPlayer* p, const PlacedSoundSet* set, const Vec* where) {
    if (!(set->flags & PlacedSoundSet::AtClosestPoint)) return;
    nearest_ears(where, &p->distance);
    p->start = *where;
}
void PassingPlayer::play_passing(PassingPlayer* p, const PlacedSoundSet* set, const Vec* where, const Vec* velocity, uint8_t once) {
    VoiceSlot::play(&p->loops[0], named(set->goes_on), where, velocity, 0, once, 1, -1);
    VoiceSlot::play(&p->loops[1], named(set->goes_on_too), where, velocity, 0, once, 1, -1);
    p->passing |= Passes;
}
void PassingPlayer::stop_passing(PassingPlayer* p) {
    for (VoiceSlot& s : p->loops) stop_if_playing(s);
    p->passing &= uint8_t(~Passes);
}
void PassingPlayer::begin(PassingPlayer* p, const PlacedSoundSet* set, const Vec* where, const Vec* velocity) {
    if (p->passing & Flies) return;
    p->set = to_ptr(set);
    p->passing = uint8_t((p->passing & ~Passes) | (set->flags & PlacedSoundSet::StartsAtClosestPoint ? 0 : Passes));
    p->flags |= On;
    FadingPlayer::update(p, set, 0, where, velocity, 1, 1, 1, 0, p->passing & Passes);
    if (!(set->flags & PlacedSoundSet::StartsAttached)) VoiceSlot::forget(&p->LoopPlayer::start);
    if (set->flags & PlacedSoundSet::AtClosestPoint) {
        nearest_ears(where, &p->distance);
        p->start = *where;
        p->distance = 3.4028234663852886e38f;
    }
    zge::Link& l = p->link;
    if (!l.next || !l.previous || l.next.get() == &l || l.previous.get() == &l) {
        zge::Link& all = old::ending_sounds();
        l = {to_ptr(&all), all.previous};
        all.previous->next = to_ptr(&l);
        all.previous = to_ptr(&l);
    }
    p->passing |= Flies;
    p->material = 0;
}
void PassingPlayer::fly(PassingPlayer* p, const PlacedSoundSet* set, float dt, const Vec* where, uint8_t updates) {
    if (!set) set = p->set.get();
    p->set = to_ptr(set);
    if (!set) return;
    if (p->passing & Flies && dt != 0 && where) {
        if (set->flags & PlacedSoundSet::StartsAttached && p->LoopPlayer::start.flags & VoiceSlot::Plays) move_start(p, set, where, nullptr);
        if (p->set->flags & PlacedSoundSet::AtClosestPoint) {
            port::Temporary<float> unused;
            const Vec* const ears = old::place_of_ears(nearest_ears(where, &*unused)->number);
            const float near = p->set->trigger_distance;
            const bool has_limit = near >= 0;
            Local<Vec> closest;
            old::closest_on_segment(&*closest, &p->start, where, ears);
            const x87 length = about_length(float(about_length(float(x87(ears->x) - closest->x), float(x87(ears->y) - closest->y))), float(x87(ears->z) - closest->z));
            const float distance = length;
            const bool passes = p->passing & Passes;
            // It comes nearer: wait. It is as near as it will be, or near enough: now.
            const bool waits = !passes && !(distance > p->distance) && !(has_limit && distance < near);
            if (waits) {
                if (has_limit && distance > near) stop_passing(p);
                p->distance = distance;
                p->start = *where;
            } else {
                p->start = *closest;
                where = &p->start;
                if (!passes && p->set->flags & PlacedSoundSet::StartsAtClosestPoint) play_passing(p, p->set.get(), where, nullptr, 1);
            }
        }
        p->heard_at = *where;
    }
    if (!updates) return;
    const uint8_t flies = p->passing >> 1 & 1;
    if (!flies && !(p->is_on & 1)) return;
    FadingPlayer::update(p, p->set.get(), dt, &p->heard_at, nullptr, 1, 0, 0, 0, flies ^ 1);
    if (!(p->is_on & 1)) leave_if_listed(p->link);
}
void PassingPlayer::end(PassingPlayer* p, const PlacedSoundSet* set, const Vec* where, const Vec* velocity, uint32_t material, uint8_t is_over, uint8_t sounds) {
    if (!(p->passing & Flies)) return;
    p->set = to_ptr(set);
    const auto play = [&](uint8_t once) {
        VoiceSlot::play(&p->ends[0], named(set->ends), where, velocity, material, once, 1, -1);
        VoiceSlot::play(&p->ends[1], named(set->ends_too), where, velocity, material, once, 1, -1);
    };
    if (set->flags & PlacedSoundSet::EndsOneShot) {
        forget_ends(p);
        play(1);
    } else {
        if (material != p->material) {
            stop_ends(p);
            p->material = material;
        }
        if (!sounds) stop_ends(p);
        else if ((p->ends[0].flags | p->ends[1].flags) & VoiceSlot::Plays) {
            VoiceSlot::move(&p->ends[0], where, velocity, named(set->ends));
            VoiceSlot::move(&p->ends[1], where, velocity, named(set->ends_too));
        } else play(0);
    }
    if (!is_over) return;
    if (!(set->flags & PlacedSoundSet::EndsOneShot)) stop_ends(p);
    p->flags &= uint8_t(~On);
    p->passing &= uint8_t(~(Passes | Flies));
}
void create_ending_sounds() { old::ending_sounds() = {to_ptr(&old::ending_sounds()), to_ptr(&old::ending_sounds())}; }
void update_ending_sounds(float dt) {
    zge::Link& all = old::ending_sounds();
    for (const zge::Link* l = all.next.get(); l != &all;) {
        auto* const p = guest::ptr<PassingPlayer>(guest::to_guest(l) - offsetof(PassingPlayer, link));
        l = l->next.get();
        PassingPlayer::fly(p, nullptr, dt, nullptr, 1);
    }
}

// ---- blows
void play_collision(float* since, const CollisionSounds* set, const Vec* where, const Vec* velocity, float speed, uint32_t material) {
    const float least = set->silent_speed, range = set->loud_speed;
    const bool always = least == range;
    if (named(set->sound)->kind() == NamedSound::Unknown || (*since != -1 && *since < set->gate_time)) return;
    float volume = 1;
    if (!always) {
        if (speed < least) return;
        const x87 above = x87(speed) - least;
        const x87 part = (above < range ? above : x87(range)) / range;
        volume = part;
        if (!(part < 1)) volume = 1;
    }
    if (play_once(named(set->sound), where, velocity, material, volume)) *since = 0;
}
void play_contact(float* since, const CollisionSounds* set, const void* body, const Contact* contact, float speed, uint32_t usual, uint8_t on_nothing_too) {
    struct Shape { addr object; uint32_t part; uint32_t unknown_08; Ptr<const Shape> parent; };
    Local<Vec> place, velocity;
    place->x = contact->place.x, place->y = contact->place.y, place->z = contact->place.z;
    const float v = absolute(speed);
    const Shape* shape = static_cast<const Shape*>(body);
    const uint32_t part = shape->part;
    while (shape->parent) shape = shape->parent.get();
    uint32_t material = material_of_ground(shape->object, part);
    if (!material || material == material_of_kind(0)) material = usual;
    if (!on_nothing_too && !material) return;
    velocity->x = x87(contact->normal.x) * v, velocity->y = x87(contact->normal.y) * v, velocity->z = x87(contact->normal.z) * v;
    play_collision(since, set, &*place, &*velocity, v, material);
}
Cries* construct_cries(Cries* c, const char*, const char*) {
    c->table = old::kCriesTable;
    NamedSound::construct(named(c->damaged), 0);
    for (uint32_t i = 0; i < kCries; ++i) c->limits[i] = old::cry_limits()[i];
    return c;
}
void inherit_cries(Cries* c, const Cries* from) {
    if (gives(from->damaged) && !gives(c->damaged)) NamedSound::assign(named(c->damaged), named(from->damaged));
    for (uint32_t i = 0; i < kCries; ++i) c->limits[i] = from->limits[i];
}
void take_cries(Cries* c, const Cries* from) {
    if (gives(from->damaged)) NamedSound::assign(named(c->damaged), named(from->damaged));
    for (uint32_t i = 0; i < kCries; ++i) c->limits[i] = from->limits[i];
}
void play_cry(const Cries* c, float part, const Vec* where, const Vec* velocity) {
    uint32_t i = 0;                                        // the original looks at a third limit, which is another number; it makes no difference
    while (i < kCries && part > c->limits[i]) ++i;
    play_once(named(c->damaged), where, velocity, old::cry_names()[i].hash, 1);
}
uint8_t read_cries(Cries* c, zge::XmlDocument* xml, const char* prefix) {
    read_sound(xml, "DamagedSound", nullptr, named(c->damaged), prefix);
    for (uint32_t i = 0; i < kCries; ++i) {
        const char* const name = old::format_one_name(guest::ptr<const char>(old::kMostFormat), guest::to_guest(old::cry_names()[i].text.get()));
        const x87 limit = read_sound_number(xml, name, old::cry_limits()[i], prefix);
        c->limits[i] = limit;
        if (i && limit < c->limits[i - 1]) c->limits[i] = c->limits[i - 1];
    }
    return 1;
}

// ---- attributes
zge::String* prefixed(zge::String* to, const char* prefix, const char* name) {
    const char first = prefix && name[0] >= 'a' ? char(name[0] - 0x20) : name[0];
    const zge::TemporaryString before(prefix ? prefix : ""), rest(name + 1); // the game's own function reads them
    const char* const text = old::format_name(guest::ptr<const char>(old::kPrefixFormat), before->text.get(), first, rest->text.get());
    zge::TemporaryString whole(text);
    to->create(*whole);
    return to;
}
int read_sound(zge::XmlDocument* xml, const char* name, const char* otherwise, NamedSound* to, const char* prefix) {
    if (to->kind() != NamedSound::Unknown) return 0;
    const Key key(prefix, name);
    zge::TemporaryString value;
    xml->attribute(&*value, key);
    if (value->length) {
        NamedSound::set_by_text(to, value->text.get(), 0, 1);
        return NamedSound::is_settled(to, 0, 0);
    }
    if (!NamedSound::name(to) || !(to->flags & NamedSound::Waits)) NamedSound::set_by_text(to, otherwise, 0, 1);
    return 0;
}
uint32_t read_sound_name(zge::XmlDocument* xml, const char* name, uint32_t otherwise, zge::String* text, const char* prefix) {
    const Key key(prefix, name);
    if (text) {
        zge::TemporaryString value;
        xml->attribute(&*value, key);
        text->assign(*value);
    }
    port::Temporary<uint32_t> hash;
    *hash = otherwise;
    zge::read_name(xml, key, otherwise, &*hash, nullptr);
    return *hash;
}
uint8_t read_sound_flag(zge::XmlDocument* xml, const char* name, uint8_t otherwise, const char* prefix) {
    const Key key(prefix, name);
    port::Temporary<int32_t> v;
    *v = otherwise != 0;
    zge::read_number(xml, key, otherwise != 0, &*v);
    return *v != 0;
}
x87 read_sound_number(zge::XmlDocument* xml, const char* name, float otherwise, const char* prefix) {
    const Key key(prefix, name);
    port::Temporary<float> v;
    *v = otherwise;
    zge::read_range(xml, key, otherwise, &*v, nullptr);
    return *v;
}
void read_sound_plainly(zge::XmlDocument* xml, const char* name, const char* otherwise, NamedSound* to) { read_sound(xml, name, otherwise, to, nullptr); }
uint8_t read_mobile_sounds(MobileSoundSet* s, zge::XmlDocument* xml, const char* prefix) {
    uint8_t good = SoundSet::read(s, xml, prefix) & 1;
    good &= read_cries(&s->cries, xml, prefix);
    good &= PlacedSoundSet::read(&s->near, xml, Key(prefix, "Proximity"));
    good &= SoundSet::read(&s->seeks, xml, Key(prefix, "Seek"));
    return good;
}
void inherit_mobile_sounds(MobileSoundSet* s, const MobileSoundSet* from) {
    SoundSet::inherit(s, from);
    inherit_cries(&s->cries, &from->cries);
    SoundSet::inherit(&s->seeks, &from->seeks);
    PlacedSoundSet::inherit(&s->near, &from->near);
}
uint8_t read_projectile_sounds(ProjectileSounds* s, zge::XmlDocument* xml, const char* prefix) {
    uint8_t good = PlacedSoundSet::read(&s->flies, xml, Key(prefix, "Projectile")) & 1;
    good &= SoundSet::read(&s->moves, xml, Key(prefix, "Movement"));
    const Key weapon(prefix, "Weapon");
    read_sound(xml, "FireEmptySound", nullptr, named(s->empty), weapon);
    s->gate_time = read_sound_number(xml, "fireGateTime", s->gate_time, weapon);
    good &= SoundSet::read(s, xml, weapon);
    return good;
}
} // namespace xmn::world
