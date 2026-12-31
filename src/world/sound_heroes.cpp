#include "world/sound_heroes.h"
#include "world/original.h"
#include "world/original_sound.h"
#include "world/sound_play.h"
#include "zge/text.h"
#include "zge/xml.h"
#include <cstring>

namespace xmn::world {
namespace {
namespace old = original;
// Hands the elements with a name to a reader until it goes out of sight.
class Scoped {
    port::Temporary<SoundScope> scope_;
public:
    template <class Reader> Scoped(Reader& reader, const char* name, const char* prefix) {
        SoundScope::construct(&*scope_, guest::to_guest(&reader), zge::name_hash(0, name), 1, guest::to_guest(prefix));
    }
    ~Scoped() {
        scope_->table = old::kScopeTable;
        if (scope_->is_open & 1) old::close_scope(old::xml_loader(), &*scope_);
    }
};
uint8_t read_elements(HeroSounds* s, zge::XmlDocument* xml, const char* prefix) {
    if (!port::virtual_call<uint8_t>(guest::ptr(old::xml_loader()), 3, xml, old::kAllElements, 0, 1, 1)) return 0;
    read_sound(xml, "AttackSound", nullptr, &s->attack, prefix);
    return read_cries(s, xml, prefix) != 0;
}
void play_fading(FadingPlayer& p, const FadingSoundSet& set, float dt, const Vec* where, const Vec* velocity, float volume = 1, bool even_if_same = false) {
    FadingPlayer::update(&p, &set, dt, where, velocity, volume, even_if_same, 1, 0, 1);
}
void forget_ends(LoopPlayer& p) { for (VoiceSlot& s : p.ends) VoiceSlot::forget(&s); }
void switch_loop(LoopPlayer& p, const SoundSet& set, uint8_t on, const Vec* where, const Vec* velocity, uint8_t with_ends) {
    if (on) VoiceSlot::forget(&p.start);
    else forget_ends(p);
    LoopPlayer::update(&p, &set, on, where, velocity, 0, with_ends, &p.start, &p.ends[0], &p.ends[1], 0, 1, 0);
}
void construct_cries_plainly(Cries* c, addr table) {
    NamedSound::construct(reinterpret_cast<NamedSound*>(&c->damaged), 0);
    std::memcpy(c->limits, guest::ptr(old::kCryLevels), sizeof c->limits);
    c->table = table;
}
void construct_reader(FadingReader& r, const char* name, const char* kind) {
    FadingSoundSet::construct(&r.set, name, kind);
    r.set.table = old::kFadingSetTable;
    r.table = old::kFadingReaderTable;
}
}
// ---- Nightcrawler
uint8_t NightcrawlerSounds::read(NightcrawlerSounds* s, zge::XmlDocument* xml, const char* prefix) {
    const Scoped teleports(s->teleports, "NightcrawlerBamf", prefix), shadow(s->shadow, "NightcrawlerShadow", prefix);
    const Scoped heals(s->heals, "NightcrawlerHeal", prefix), slides(s->slides, "NightcrawlerSlide", prefix);
    return read_elements(s, xml, prefix);
}
void NightcrawlerPlayer::update(NightcrawlerPlayer* p, const NightcrawlerSounds* s, float dt, const Vec* where, const Vec* velocity) {
    play_fading(p->teleport, s->teleports.set, dt, where, velocity);
    LoopPlayer::move(&p->shadow, &s->shadow.set, dt, where, velocity);
    play_fading(p->heal, s->heals.set, dt, where, velocity);
    LoopPlayer::move(&p->slide, &s->slides.set, dt, where, velocity);
}
void NightcrawlerPlayer::switch_teleport(NightcrawlerPlayer* p, const NightcrawlerSounds* s, uint8_t on, const Vec* where, const Vec* velocity) {
    if (p->flags & InShadow) switch_loop(p->shadow, s->shadow.set, !on, where, velocity, 0);
    p->teleport.flags = uint8_t((p->teleport.flags & ~FadingPlayer::On) | (on & 1));
    play_fading(p->teleport, s->teleports.set, 0, where, velocity, 1, (p->flags & Teleports) != on);
    p->flags = uint8_t((p->flags & ~Teleports) | (on & 1));
}
void NightcrawlerPlayer::switch_shadow(NightcrawlerPlayer* p, const NightcrawlerSounds* s, uint8_t on, const Vec* where, const Vec* velocity) {
    switch_loop(p->shadow, s->shadow.set, on, where, velocity, !(p->flags & Teleports));
    p->flags = uint8_t((p->flags & ~InShadow) | (on & 1 ? InShadow : 0));
}

// ---- Iceman
SlideSounds* SlideSounds::construct(SlideSounds* s, const char* name, const char* kind) {
    FadingSoundSet::construct(s, name, kind);
    construct_cries_plainly(&s->cries, old::kBareSlideCriesTable);
    s->table = old::kBareSlideSetTable;
    NamedSound::construct(&s->breaks, 0);
    NamedSound::construct(&s->cracks, 0);
    s->curve[0] = {6, 0.2f};
    s->curve[1] = {30, 0.7f};
    s->curve[2] = {50, 1};
    return s;
}
void SlideSounds::destruct(SlideSounds* s) {
    NamedSound::destruct(&s->cracks);
    NamedSound::destruct(&s->breaks);
    s->cries.table = old::kCriesTable;
    NamedSound::destruct(reinterpret_cast<NamedSound*>(&s->cries.damaged));
    SoundSet::destruct(s);
}
namespace {
bool is_set(const NamedSound& s) { return reinterpret_cast<const SoundName&>(s).is_set(); }
// The slots of the reader of a set that the loader and these two use: it takes over another reader's set if that is of its kind.
enum ReaderSlot : uint32_t { TakeSlot = 2, InheritSlot = 3 };
template <class Reader> void join(ReaderSlot slot, Reader& to, Reader& from) { port::virtual_call<void>(&to, slot, &from); }
void give(NamedSound& to, const NamedSound& from) { if (is_set(from)) NamedSound::assign(&to, &from); }
void give_missing(NamedSound& to, const NamedSound& from) { if (is_set(from) && !is_set(to)) NamedSound::assign(&to, &from); }
NamedSound* named(SoundName& s) { return reinterpret_cast<NamedSound*>(&s); }
void take_curve(SlideSounds* s, const SlideSounds* from) {
    s->fades_in = from->fades_in;
    s->fades_out = from->fades_out;
    std::memcpy(s->curve, from->curve, sizeof s->curve);
}
}
void HeroSounds::take(HeroSounds* s, const HeroSounds* from) {
    give(s->attack, from->attack);
    take_cries(s, from);
}
void HeroSounds::inherit(HeroSounds* s, const HeroSounds* from) {
    give_missing(s->attack, from->attack);
    inherit_cries(s, from);
}
void NightcrawlerSounds::take(NightcrawlerSounds* s, NightcrawlerSounds* from) {
    join(TakeSlot, s->teleports, from->teleports);
    join(TakeSlot, s->shadow, from->shadow);
    join(TakeSlot, s->heals, from->heals);
    join(TakeSlot, s->slides, from->slides);
    HeroSounds::take(s, from);
}
void NightcrawlerSounds::inherit(NightcrawlerSounds* s, NightcrawlerSounds* from) {
    join(InheritSlot, s->teleports, from->teleports);
    join(InheritSlot, s->shadow, from->shadow);
    join(InheritSlot, s->heals, from->heals);
    join(InheritSlot, s->slides, from->slides);
    HeroSounds::inherit(s, from);
}
// Neither passes on the sounds of the beam's hits nor of falls; the original forgot them.
void IcemanSounds::take(IcemanSounds* s, IcemanSounds* from) {
    join(TakeSlot, s->slides, from->slides);
    join(TakeSlot, s->beam, from->beam);
    join(TakeSlot, s->shield, from->shield);
    join(TakeSlot, s->boosts, from->boosts);
    join(TakeSlot, s->brakes, from->brakes);
    join(TakeSlot, s->stalls, from->stalls);
    join(TakeSlot, s->turns_left, from->turns_left);
    join(TakeSlot, s->turns_right, from->turns_right);
    join(TakeSlot, s->snow, from->snow);
    HeroSounds::take(s, from);
    give(s->skis_left, from->skis_left);
    give(s->skis_right, from->skis_right);
    give(s->flips, from->flips);
    give(s->lands, from->lands);
    s->turn_heard = from->turn_heard;
    s->turn_change = from->turn_change;
}
void IcemanSounds::inherit(IcemanSounds* s, IcemanSounds* from) {
    join(InheritSlot, s->slides, from->slides);
    join(InheritSlot, s->beam, from->beam);
    join(InheritSlot, s->shield, from->shield);
    join(InheritSlot, s->boosts, from->boosts);
    join(InheritSlot, s->brakes, from->brakes);
    join(InheritSlot, s->stalls, from->stalls);
    join(InheritSlot, s->turns_left, from->turns_left);
    join(InheritSlot, s->turns_right, from->turns_right);
    join(InheritSlot, s->snow, from->snow);
    HeroSounds::inherit(s, from);
    give_missing(s->skis_left, from->skis_left);
    give_missing(s->skis_right, from->skis_right);
    give_missing(s->flips, from->flips);
    give_missing(s->lands, from->lands);
    s->turn_heard = from->turn_heard;
    s->turn_change = from->turn_change;
}
void WolverineSounds::take(WolverineSounds* s, WolverineSounds* from) {
    join(TakeSlot, s->fury, from->fury);
    join(TakeSlot, s->block, from->block);
    join(TakeSlot, s->heals, from->heals);
    give(s->claws_out, from->claws_out);
    give(s->claws_in, from->claws_in);
    give(s->fury_hit, from->fury_hit);
    give(s->attack, from->attack);
    take_cries(s, from);
}
void WolverineSounds::inherit(WolverineSounds* s, WolverineSounds* from) {
    join(InheritSlot, s->fury, from->fury);
    join(InheritSlot, s->block, from->block);
    join(InheritSlot, s->heals, from->heals);
    give_missing(s->claws_out, from->claws_out);
    give_missing(s->claws_in, from->claws_in);
    give_missing(s->fury_hit, from->fury_hit);
    HeroSounds::inherit(s, from);
}
void SlideSounds::take(SlideSounds* s, const SlideSounds* from) {
    SoundSet::take(s, from);
    s->fades_in = from->fades_in;
    s->fades_out = from->fades_out;
    if (from->cries.damaged.is_set()) NamedSound::assign(named(s->cries.damaged), reinterpret_cast<const NamedSound*>(&from->cries.damaged));
    std::memcpy(s->cries.limits, from->cries.limits, sizeof s->cries.limits);
    if (is_set(from->breaks)) NamedSound::assign(&s->breaks, &from->breaks);
    if (is_set(from->cracks)) NamedSound::assign(&s->cracks, &from->cracks);
    take_curve(s, from);
}
void SlideSounds::inherit(SlideSounds* s, const SlideSounds* from) {
    SoundSet::inherit(s, from);
    s->fades_in = from->fades_in;
    s->fades_out = from->fades_out;
    inherit_cries(&s->cries, &from->cries);
    if (is_set(from->breaks) && !is_set(s->breaks)) NamedSound::assign(&s->breaks, &from->breaks);
    if (is_set(from->cracks) && !is_set(s->cracks)) NamedSound::assign(&s->cracks, &from->cracks);
    take_curve(s, from);
}
x87 SlideSounds::gain(const SlideSounds* s, float speed) {
    for (int i = 0; i < 3; ++i) {
        const Point& p = s->curve[i];
        const x87 below = x87(p.speed) - speed;
        if (below < 0) continue;
        if (i) {
            const Point& last = s->curve[i - 1];
            const x87 part = below / (x87(p.speed) - last.speed);
            return (1 - part) * p.gain + part * last.gain;
        }
        return below == 0 || p.speed == 0 ? x87(p.gain) : speed / x87(p.speed) * p.gain;
    }
    return s->curve[2].gain;
}
int SlideSounds::read(SlideSounds* s, zge::XmlDocument* xml, const char* prefix) {
    read_sound(xml, "BreakSound", nullptr, &s->breaks, prefix);
    read_sound(xml, "CrackSound", nullptr, &s->cracks, prefix);
    for (uint32_t i = 0; i < 3; ++i) {
        const auto read = [&](addr format, float& to) { to = read_sound_number(xml, old::format_one_name(guest::ptr<const char>(format), guest::to_guest(old::speed_name(i).get())), to, prefix); };
        read(old::kSpeedFormat, s->curve[i].speed);
        read(old::kGainFormat, s->curve[i].gain);
    }
    for (int i = 0; i < 2; ++i) if (!(s->curve[i].speed < s->curve[i + 1].speed)) s->curve[i].speed = s->curve[i + 1].speed;
    return FadingSoundSet::read(s, xml, prefix) && read_cries(&s->cries, xml, prefix);
}
uint8_t read_slide_sounds(SoundReader<SlideSounds>* r, zge::XmlDocument* xml, const char* prefix) { return SlideSounds::read(&r->set, xml, prefix) != 0; }
IcemanSounds* IcemanSounds::construct(IcemanSounds* s, const char* name, const char* kind) {
    construct_cries_plainly(s, old::kIcemanCriesTable);
    for (NamedSound* n : {&s->attack, &s->skis_left, &s->skis_right, &s->flips, &s->lands}) NamedSound::construct(n, 0);
    SlideSounds::construct(&s->slides.set, name, kind);
    s->slides.set.table = old::kSlideSetTable;
    s->slides.set.cries.table = old::kSlideCriesTable;
    s->slides.table = old::kSlideReaderTable;
    for (FadingReader* r : {&s->beam, &s->beam_hits, &s->shield, &s->boosts, &s->brakes}) construct_reader(*r, name, kind);
    for (SetReader* r : {&s->stalls, &s->turns_left, &s->turns_right, &s->falls}) old::make_set_reader(r, name, kind);
    construct_projectile_reader(&s->snow, name, kind);
    s->turn_heard = 0.5f;
    s->turn_change = 0.1f;
    return s;
}
uint8_t IcemanSounds::read(IcemanSounds* s, zge::XmlDocument* xml, const char* prefix) {
    const Scoped slides(s->slides, "IcemanIceslide", prefix), beam(s->beam, "IcemanBeam", prefix), hits(s->beam_hits, "IcemanBeamCollide", prefix);
    const Scoped shield(s->shield, "IcemanShield", prefix), boosts(s->boosts, "IcemanBoost", prefix), brakes(s->brakes, "IcemanBrake", prefix);
    const Scoped stalls(s->stalls, "IcemanStall", prefix), left(s->turns_left, "IcemanTurnLeft", prefix), right(s->turns_right, "IcemanTurnRight", prefix);
    const Scoped falls(s->falls, "IcemanFall", prefix), snow(s->snow, "IcemanSnow", prefix);
    read_sound(xml, "SkiLeftSound", nullptr, &s->skis_left, prefix);
    read_sound(xml, "SkiRightSound", nullptr, &s->skis_right, prefix);
    read_sound(xml, "FlipSound", nullptr, &s->flips, prefix);
    read_sound(xml, "ImpactSound", nullptr, &s->lands, prefix);
    s->turn_heard = read_sound_number(xml, "skiTurnRateMax", s->turn_heard, prefix);
    s->turn_change = read_sound_number(xml, "skiTurnRateDelta", s->turn_change, prefix);
    return read_elements(s, xml, prefix);
}
static void construct_loop(LoopPlayer& p) {
    for (VoiceSlot* s : {&p.loops[0], &p.loops[1], &p.start, &p.ends[0], &p.ends[1]}) VoiceSlot::construct(s);
    p.is_on &= 0xfe;
}
IcemanPlayer* IcemanPlayer::construct(IcemanPlayer* p) {
    for (FadingPlayer* f : {&p->slide, &p->beam, &p->beam_hit, &p->shield, &p->boost, &p->brake}) {
        construct_loop(*f);
        f->time = 0;
        f->flags &= uint8_t(~(FadingPlayer::On | FadingPlayer::WasOn));
    }
    for (LoopPlayer* l : {&p->turn, &p->fall, &p->stall}) construct_loop(*l);
    VoiceSlot::construct(&p->ski);
    p->turning = p->turned = 0;
    p->beam_end = p->ski_at = {};
    return p;
}
static void play_turn(IcemanPlayer* p, const IcemanSounds* s, const Vec* where, const Vec* velocity) {
    if (p->turning == 0) return;
    const bool left = p->turning < 0;
    const SoundSet& set = left ? s->turns_left.set : s->turns_right.set;
    if (!(absolute(p->turning) < s->turn_heard)) {
        switch_loop(p->turn, set, 1, where, velocity, 1);
        return;
    }
    const float change = float(x87(p->turning) - p->turned);
    if (absolute(change) < s->turn_change) return;
    VoiceSlot::play(&p->ski, left ? &s->skis_left : &s->skis_right, where, velocity, 0, 1, 1, -1);
    switch_loop(p->turn, set, 0, where, velocity, 1);
}
void IcemanPlayer::update(IcemanPlayer* p, const IcemanSounds* s, float dt, const Vec* where, const Matrix* turn, const Vec* velocity, float speed) {
    play_fading(p->beam, s->beam.set, dt, where, velocity);
    play_fading(p->beam_hit, s->beam_hits.set, dt, &p->beam_end, nullptr);
    play_fading(p->shield, s->shield.set, dt, where, velocity);
    play_fading(p->boost, s->boosts.set, dt, where, velocity);
    play_fading(p->brake, s->brakes.set, dt, where, velocity);
    LoopPlayer::move(&p->stall, &s->stalls.set, dt, where, velocity);
    LoopPlayer::move(&p->fall, &s->falls.set, dt, where, velocity);
    const bool slides = p->slide.flags & FadingPlayer::On;
    play_fading(p->slide, s->slides.set, dt, where, velocity, slides ? float(SlideSounds::gain(&s->slides.set, speed)) : 1);
    if (!slides) switch_loop(p->stall, s->stalls.set, 0, where, velocity, 1);
    play_turn(p, s, where, velocity);
    if (p->ski.flags & VoiceSlot::Plays) {                 // beside him, on the side of the turn
        const x87 beside = x87(p->turning) + p->turning;
        const float y = float(beside * turn->right.y), z = float(beside * turn->right.z);
        p->ski_at.x = beside * turn->right.x + where->x;
        p->ski_at.y = x87(y) + where->y;
        p->ski_at.z = x87(z) + where->z;
        VoiceSlot::move(&p->ski, &p->ski_at, velocity, nullptr);
    }
    p->turned = p->turning;
}
} // namespace xmn::world
