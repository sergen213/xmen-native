#include "zge/program_exit.h"
#include "sounds/stream_voices.h"
#include "world/music.h"
#include "zge/original.h"

namespace xmn::world {
namespace {
namespace old = original;
Music& piece(const zge::Link* l) { return guest::ref<Music>(guest::to_guest(l) - offsetof(Music, link)); }
zge::Link& listed() { return old::listed_music(); }
void leave(zge::Link& l) {
    l.next->previous = l.previous;
    l.previous->next = l.next;
    l = {};
}
void enter(zge::Link& l, zge::Link* before) {              // behind `before`
    l.previous = to_ptr(before);
    l.next = before->next;
    before->next->previous = to_ptr(&l);
    before->next = to_ptr(&l);
}
void silence(Music* m) {
    if (!(m->flags & Music::Counts)) return;
    m->flags &= ~Music::Counts;
    VoiceSlot::stop(&m->slot);
    --old::playing_music();
}
bool sounds(const Music* m) { return m->slot.flags & 1; }
void set_volume(Music* m, float v) { VoiceSlot::set_volume(&m->slot, v); }
}
void construct_music() {
    for (uint32_t i = 0; i < old::kMusics; ++i) {
        Music& m = guest::ptr<Music>(old::kMusic)[i];
        NamedSound::construct(&m.sound, 0);
        VoiceSlot::construct(&m.slot);
        const old::MusicDefaults& usual = old::music_defaults();
        m.priority = 0, m.fade_time = 0, m.time = 0, m.state_time = 0;
        m.fade_in = usual.fade_in, m.fade_out = usual.fade_out;
        m.plays = usual.plays, m.rests = usual.rests, m.lasts = usual.lasts, m.plays_at_least = usual.plays_at_least;
        m.state = Music::Silent, m.wanted = Music::Silent, m.name = 0;
        m.flags &= ~(Music::Counts | Music::IsListed);
        m.link.next = m.link.previous = to_ptr(&m.link);
    }
    zge::at_exit(old::kEndMusicTable);
}
void destruct_music() {
    for (uint32_t i = old::kMusics; i--;) {
        Music& m = guest::ptr<Music>(old::kMusic)[i];
        zge::Link& l = m.link;
        if (l.next && l.previous && l.next.get() != &l && l.previous.get() != &l) leave(l);
        VoiceSlot::destruct(&m.slot);
        NamedSound::destruct(&m.sound);
    }
}
void create_music() {
    zge::Link& all = listed();
    zge::Link& free = old::free_music();
    all.next = all.previous = to_ptr(&all);
    free.next = free.previous = to_ptr(&free);
    for (uint32_t i = 0; i < old::kMusics; ++i) enter(guest::ptr<Music>(old::kMusic)[i].link, free.previous.get());
    old::unknown_8d9d68() = 0;
}
void forget_music() {
    for (zge::Link* l = listed().next.get(); l != &listed();) {
        Music& m = piece(l);
        l = l->next.get();
        Music::end(&m, 1);
    }
    for (uint32_t i = 0; i < old::kMusics; ++i) leave(guest::ptr<Music>(old::kMusic)[i].link);
}
Music* Music::take(uint32_t name) {
    zge::Link* const l = old::free_music().next.get();
    if (l == &old::free_music()) return nullptr;
    piece(l).name = name;
    return &piece(l);
}
Music* Music::find(uint32_t name) {
    for (const zge::Link* l = listed().next.get(); l != &listed(); l = l->next.get()) if (piece(l).name == name) return &piece(l);
    return nullptr;
}
void Music::list(Music* m) {
    if (m->sound.kind() == NamedSound::Unknown) return;                    // no sound
    leave(m->link);
    enter(m->link, listed().previous.get());
    m->wanted = Plays;
    m->flags |= IsListed;
    m->time = 0;
}
void Music::play(Music* m) {
    m->flags |= Counts;
    if (sounds(m)) return;
    VoiceSlot::play(&m->slot, &m->sound, nullptr, 0, 0, 0, 0, 1);
    ++old::playing_music();
}
void Music::end(Music* m, uint8_t is_over) {
    if (is_over) {
        leave(m->link);
        enter(m->link, &old::free_music());
    }
    silence(m);
    m->state = m->wanted = Silent;
    m->flags &= ~IsListed;
}
void Music::update(Music* m, float dt, uint32_t may_play) {
    if (m->wanted != m->state) {
        const auto turn_round = [m](float from, float to) { return from == 0 ? x87(0) * to : m->fade_time / x87(from) * to; };
        if (m->wanted == Silent && (m->state_time > m->plays_at_least || !sounds(m))) {
            if (m->state == FadesIn) {
                m->fade_time = turn_round(m->fade_in, m->fade_out);
                m->state = FadesOut;
            } else if (m->state == Plays) {
                m->fade_time = 0;
                m->state = FadesOut;
            }
        } else if (m->wanted == Plays && may_play) {
            if (m->state == Silent) {
                m->fade_time = m->time = 0;
                m->state = FadesIn;
                play(m);
                set_volume(m, 0);
            } else if (m->state == FadesOut) {
                m->time = 0;
                m->fade_time = turn_round(m->fade_out, m->fade_in);
                m->state = FadesIn;
            }
        }
    }
    const auto count = [dt](float& time) { time = dt + x87(time); };
    switch (m->state) {
    case Silent:
        if (!(m->time < m->lasts)) return end(m, 1);
        if (!(m->state_time < m->rests)) m->wanted = Plays;
        count(m->state_time);
        break;
    case FadesOut:
        if (m->fade_time < m->fade_out && sounds(m)) set_volume(m, float(1 - m->fade_time / x87(m->fade_out)));
        else {
            set_volume(m, 0);
            m->state = Silent;
            m->state_time = old::music_returns() ? 0 : m->rests;
            silence(m);
        }
        count(m->fade_time);
        break;
    case FadesIn:
        if (m->fade_time < m->fade_in && sounds(m)) set_volume(m, float(m->fade_time / x87(m->fade_in)));
        else {
            set_volume(m, 1);
            m->state = Plays;
            m->state_time = 0;
        }
        count(m->fade_time);
        break;
    case Plays:
        if (!(m->time < m->lasts)) {
            m->wanted = Silent;
            m->lasts = 0;
        }
        if (!(m->state_time < m->plays) || !sounds(m)) m->wanted = Silent;
        count(m->state_time);
        break;
    default: break;
    }
    if (sounds(m)) VoiceSlot::move(&m->slot, nullptr, 0, &m->sound);
    count(m->time);
}
void update_music(float dt) {
    // The most important first. One that moves goes behind the last one that is more important.
    for (zge::Link* l = listed().next.get(); l != &listed(); l = l->next.get()) {
        zge::Link* before = l->previous.get();
        if (before == &listed() || !(piece(l).priority > piece(before).priority)) continue;
        leave(*l);
        for (before = before->previous.get(); before != &listed() && !(piece(l).priority < piece(before).priority);) before = before->previous.get();
        enter(*l, before);
    }
    uint32_t place = 0;
    for (zge::Link* l = listed().next.get(); l != &listed(); ++place) {
        Music& m = piece(l);
        l = l->next.get();
        const uint32_t most = old::most_music();
        if (place >= most && m.flags & Music::Counts) m.wanted = Music::Silent;
        Music::update(&m, dt, old::music_returns() && old::playing_music() < most && place < most);
    }
}
void stop_music(uint8_t at_once, uint8_t is_over) {
    for (zge::Link* l = listed().next.get(); l != &listed();) {
        Music& m = piece(l);
        l = l->next.get();
        if (at_once) Music::end(&m, is_over);
        else {
            m.wanted = Music::Silent;
            if (is_over) m.lasts = 0;
        }
    }
}
void pause_music(uint8_t on) {
    enum VoiceState : uint32_t { Goes = 1, Rests = 3 };
    for (zge::Link* l = listed().next.get(); l != &listed(); l = l->next.get()) {
        const Music& m = piece(l);
        if (!(m.flags & Music::Counts) || m.sound.kind() != NamedSound::Stream) continue;
        if (m.slot.voice != VoiceSlot::kNone) xmn::sounds::set_stream_state(m.slot.voice, on ? Rests : Goes);
    }
}
bool music_plays() {
    for (const zge::Link* l = listed().next.get(); l != &listed(); l = l->next.get()) if (piece(l).state == Music::Plays || piece(l).wanted == Music::Plays) return true;
    return false;
}
} // namespace xmn::world
