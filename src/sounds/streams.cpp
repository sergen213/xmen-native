#include "sounds/streams.h"
#include "win32/sound.h"
#include <algorithm>
#include <cstring>

namespace xmn::sounds {
using namespace original;
namespace {
enum BufferSlot : uint32_t { Release = 2, GetPosition = 4, Lock = 11, Play = 12, SetPosition = 13, SetVolume = 15, SetPan = 16, SetFrequency = 17, Stop = 18, Unlock = 19, Restore = 20 };
enum Failure : uint32_t { NoFile = 0x201, NoPlayer, NoMemory = 0x204 };
constexpr uint32_t kPlayers = 16, kOpenFiles = 64, kParts = 64, kAgain = 1;
Player* players() { return guest::ptr<Player>(kStreams); }
OpenFile* files() { return guest::ptr<OpenFile>(kStreamFiles); }
Part* parts() { return guest::ptr<Part>(kStreamQueue); }
bool runs() { return ref<uint32_t>(kStreamsRun) != 0; }
struct Locked {                                            // the thread keeps out, or this one
    Locked() { call_system<void>(kEnterLock, kLock); }
    ~Locked() { call_system<void>(kUnlock, kLock); }
};
uint32_t seek(const OpenFile& f, uint32_t offset) { return call_system<uint32_t>(kSetFilePointer, f.handle, offset, 0u, 0u); }
void forget_decoder(OpenFile* f) {
    f->read = 0;
    std::memset(f->decoder, 0, sizeof(f->decoder));
}
void free_file(OpenFile* f) {
    call_system<uint32_t>(kCloseHandle, f->handle);
    if (f < files() || f >= files() + kOpenFiles) return;
    f->bytes = 0;
    ref<uint32_t>(kNextFile) = uint32_t(f - files());
}
void free_part(Part* p) {                                  // the first one lies in the player
    if (p < parts() || p >= parts() + kParts) return;
    p->repeats = 0;
    ref<uint32_t>(kNextInQueue) = uint32_t(p - parts());
}
void describe(OpenFile* f, const FileInfo& info, const Sample& s) {
    f->offset = info.offset;
    f->bytes = info.bytes;
    f->channels = s.channels;
    f->rate = uint16_t(s.rate);
    f->bits = 16;
    f->flags |= 1;
    forget_decoder(f);
}
Player* take_player() {
    const Locked locked;
    uint32_t& next = ref<uint32_t>(kNextStream);
    const uint32_t first = next;
    uint32_t at = first;
    while (players()[at].flags & Player::Used) {
        at = at + 1 == kPlayers ? 0 : at + 1;
        if (at == first) return nullptr;
    }
    next = at + 1 == kPlayers ? 0 : at + 1;
    players()[at].flags = Player::Used;
    players()[at].state = Player::Stopped;
    return players() + at;
}
void fill_from_start(Player* p) {
    rewind_file(p->part.file.get());
    p->to = 0;
    uint32_t end;
    if (fill_ring(p, p->bytes, &end) < p->bytes) {
        p->flags |= Player::Ends;
        p->end = p->left = end;
    } else p->flags &= ~Player::Ends;
    p->flags |= Player::IsFilled;
}
void note_end(Player* p, uint32_t end, uint32_t now) {
    if (p->flags & Player::Ends) return;
    p->flags |= Player::Ends;
    p->end = end;
    p->left = end > now ? end - now : p->bytes - now + end;
}
void fill_chunk(Player* p, uint32_t now) {
    uint32_t end;
    if (p->to + p->chunk < p->bytes) {
        if (fill_ring(p, p->chunk, &end) < p->chunk) note_end(p, end, now);
        return;
    }
    const uint32_t first = p->bytes - p->to, rest = p->chunk - first;
    if (fill_ring(p, first, &end) < first) {
        note_end(p, end, now);
        p->to = 0;
        fill_ring(p, rest, &end);
        return;
    }
    p->to = 0;
    if (rest && fill_ring(p, rest, &end) < rest) note_end(p, end, now);
}
void fill_player(Player* p) {
    const port::Temporary<uint32_t> playing, writing;
    call_object(p->buffer, GetPosition, &*playing, &*writing);
    const uint32_t now = *playing;
    uint32_t passed = now - p->position;
    if (now < p->position) {
        passed += p->bytes;
        if (passed >= p->chunk) return;                    // it cannot have come so far
    }
    if (p->flags & Player::Ends) {
        if (p->left <= passed) return p->flags & Player::ClosesItself ? close_player(p) : halt_player(p);
        p->left -= passed;
    }
    p->passed += passed;
    while (p->passed >= p->chunk) {
        fill_chunk(p, now);
        p->passed -= p->chunk;
        p->flags &= ~Player::IsFilled;
    }
    p->position = now;
}
}
void rewind_file(OpenFile* f) {
    seek(*f, f->offset);
    forget_decoder(f);
}
OpenFile* open_file(const FileInfo* info, const Sample* s) {
    constexpr uint32_t kRead = 0x80000000, kShared = 1, kExisting = 3, kNormal = 0x80, kInOrder = 0x8000000, kAnywhere = 0x10000000;
    if (!runs()) return nullptr;
    uint32_t& next = ref<uint32_t>(kNextFile);
    const uint32_t first = next;
    uint32_t at = first;
    while (files()[at].bytes) {
        at = at + 1 == kOpenFiles ? 0 : at + 1;
        if (at == first) return nullptr;
    }
    next = at + 1 == kOpenFiles ? 0 : at + 1;
    OpenFile* const f = files() + at;
    f->handle = call_system<addr>(kCreateFile, info->path.value, kRead, kShared, 0u, kExisting, (info->offset ? kAnywhere : kInOrder) | kNormal, 0u);
    if (f->handle != ~0u) {
        if (seek(*f, info->offset) == info->offset) {
            describe(f, *info, *s);
            return f;
        }
        call_system<uint32_t>(kCloseHandle, f->handle);
    }
    next = at ? at - 1 : kOpenFiles - 1;                   // sic: this one is still free, and the one before it is forgotten
    files()[next].bytes = 0;
    return nullptr;
}
// What is missing at the end of the file becomes silence; `end` is where that begins.
uint32_t fill_ring(Player* p, uint32_t bytes, uint32_t* end) {
    if (!bytes) return 0;
    const Locked locked;
    const port::Temporary<addr> memory;
    const port::Temporary<uint32_t> given;
    if (call_object(p->buffer, Lock, p->to, bytes, &*memory, &*given, 0u, 0u, 0u)) {
        call_object(p->buffer, Restore);
        call_object(p->buffer, Lock, p->to, bytes, &*memory, &*given, 0u, 0u, 0u);
    }
    uint8_t* to = guest::ptr<uint8_t>(*memory);
    uint32_t done = 0;
    for (uint32_t left = bytes;;) {
        const uint32_t made = decode(p->part.file.get(), to, left);
        done += made;
        to += made;
        if (made >= left) break;
        left -= made;
        if (p->part.repeats) {
            if (--p->part.repeats) rewind_file(p->part.file.get());
            continue;
        }
        Part* const next = p->part.next.get();
        if (!next) break;
        p->part = *next;
        free_part(next);
    }
    if (done < bytes) {
        std::memset(to, p->part.file->bits == 16 ? 0 : 0x80, bytes - done);
        *end = p->to + done;
    }
    call_object(p->buffer, Unlock, *memory, *given, 0u, 0u);
    p->to += bytes;
    if (p->to >= p->bytes) p->to -= p->bytes;
    return done;
}
void stream_thread() {
    for (;;) {
        fill_streams_in_place();
        call_system<void>(kSleep, 10u);
    }
}
int open_streams() {
    constexpr uint32_t kHighest = 2;
    call_system<void>(kInitializeLock, kLock);
    if (!ref<addr>(kThread)) {
        ref<addr>(kThread) = call_system<addr>(kCreateThread, 0u, 0u, kFillStreams, 0u, 0u, kThreadNumber);
        call_system<uint32_t>(kSetThreadPriority, ref<addr>(kThread), kHighest);
    }
    {
        const Locked locked;
        std::fill_n(players(), kPlayers, Player{});
        ref<uint32_t>(kNextStream) = 0;
        std::fill_n(parts(), kParts, Part{});
        ref<uint32_t>(kNextInQueue) = 0;
        ref<uint32_t>(kStreamCounter) = 0;
    }
    ref<uint32_t>(kStreamsRun) = 1;
    return 0;
}
void close_streams() {
    if (ref<addr>(kThread)) {
        call_system<uint32_t>(kTerminateThread, ref<addr>(kThread), 0u);
        call_system<uint32_t>(kCloseHandle, ref<addr>(kThread));
        ref<addr>(kThread) = 0;
    }
    call_system<void>(kDeleteLock, kLock);
    for (uint32_t i = 0; i < kPlayers; ++i) if (players()[i].flags & Player::Used) close_player(players() + i);
    ref<uint32_t>(kStreamsRun) = 0;
}
void update_streams() {
    if (!runs()) return;
    for (uint32_t i = 0; i < kPlayers; ++i) {
        Player& p = players()[i];
        if (p.flags & Player::Used && p.state == Player::Stopped && p.flags & Player::ClosesItself) close_player(&p);
    }
}
void fill_streams() {
    if (!runs()) return;
    const Locked locked;
    for (uint32_t i = 0; i < kPlayers; ++i) if (players()[i].flags & Player::Used && players()[i].state == Player::Playing) fill_player(players() + i);
}
uint32_t open_player(addr* player, const FileInfo* info, uint32_t bytes, uint32_t flags, const Sample* sample) {
    struct Format { uint16_t tag, channels; uint32_t rate, bytes_per_second; uint16_t block, bits; uint32_t rest; };
    struct Description { uint32_t size, flags, bytes, reserved; Ptr<Format> format; uint32_t algorithm[4]; };
    enum : uint32_t { CreateBuffer = 3, StaysEmpty = 1, kFlat = 0xe0, kUsual = 0x10000 };
    if (!runs()) return 0;
    OpenFile* const f = open_file(info, sample);
    *player = 0;
    if (!f) return NoFile;
    Player* const p = take_player();
    if (!p) { free_file(f); return NoPlayer; }
    p->info = keep(info);
    p->part = {1, keep(f), {}};
    p->unknown_28 = 0;
    p->unknown_40 = 0x7f;
    p->unknown_41 = 0;
    p->bytes = bytes ? bytes & ~3u : uint32_t(kUsual);
    if (!p->bytes) { free_file(f); return NoMemory; }
    p->chunk = p->bytes * 50 / 100 & ~3u;
    p->flags = uint16_t((p->flags & ~Player::ClosesItself) | (flags & Player::ClosesItself));
    {
        const port::Temporary<Format> format;
        const port::Temporary<Description> d;
        format->tag = 1;
        format->channels = f->channels;
        format->rate = f->rate;
        format->block = uint16_t(f->bits * f->channels / 8);
        format->bytes_per_second = format->block * format->rate;
        format->bits = f->bits;
        d->size = sizeof(Description);
        d->flags = kFlat;
        d->bytes = p->bytes;
        d->format = keep(&*format);
        const win32::MakingStreamBuffers stream; // music and speech have volumes of their own
        call_object(ref<addr>(kDirectSound), CreateBuffer, &*d, &p->buffer, 0u);
    }
    p->notify = 0;
    rewind_file(f);
    p->to = 0;
    if (flags & StaysEmpty) p->flags &= ~(Player::Ends | Player::IsFilled);
    else {
        uint32_t end;
        if (fill_ring(p, p->bytes, &end) < p->bytes) p->end = p->left = end; // sic: does not note that it ends
        else p->flags &= ~Player::Ends;
        p->flags |= Player::IsFilled;
    }
    p->passed = p->position = 0;
    p->state = Player::Stopped;
    *player = guest::to_guest(p);
    return 0;
}
void close_player(Player* p) {
    const Locked locked;
    for (addr* const object : {&p->notify, &p->buffer}) {
        if (!*object) continue;
        call_object(*object, Release);
        *object = 0;
    }
    for (Part* part = &p->part; part;) {
        Part* const next = part->next.get();
        free_file(part->file.get());
        free_part(part);
        part = next;
    }
    p->flags = 0;
    ref<uint32_t>(kNextStream) = uint32_t(p - players());
}
uint32_t change_file(Player* p, const FileInfo* info, uint32_t flags, const Sample* s) {
    if (p->info.get() != info) {                           // cannot happen, all share one
        close_player(p);
        const port::Temporary<addr> other;
        return open_player(&*other, info, 0, flags, s);
    }
    const Locked locked;
    if (p->state == Player::Playing) call_object(p->buffer, Stop);
    call_object(p->buffer, SetPosition, 0u);
    p->flags &= ~Player::IsFilled;
    if (OpenFile* const f = p->part.file.get(); seek(*f, info->offset) == info->offset) describe(f, *info, *s);
    fill_from_start(p);
    p->position = p->passed = 0;
    call_object(p->buffer, SetFrequency, s->rate);
    if (p->state == Player::Playing) call_object(p->buffer, Play, 0u, 0u, kAgain);
    else p->state = Player::Ready;
    return 0;
}
void set_repeats(Player* p, int32_t repeats) {
    if (!repeats) return;
    p->part.repeats = repeats;
    if (!(p->flags & Player::Ends)) return;
    p->part.repeats = --repeats;
    if (!repeats) return;
    const Locked locked;                                   // the silence at the end is wrong now
    p->to = p->end;
    uint32_t end;
    const uint32_t made = fill_ring(p, p->bytes - p->end, &end);
    if (made < p->bytes - p->end) {
        p->flags |= Player::Ends;
        p->end = p->left = end;
    } else p->flags &= ~Player::Ends;
    p->passed = 0;
}
void start_player(Player* p) {
    ++ref<uint32_t>(kRestarts);
    if (p->state < Player::Stopped || p->state > Player::Ready) return;
    if (p->state == Player::Paused) p->pauses = 0;
    else {
        if (p->state == Player::Playing) {
            call_object(p->buffer, Stop);
            p->flags &= ~Player::IsFilled;
        }
        call_object(p->buffer, SetPosition, 0u);
        if (!(p->flags & Player::IsFilled)) fill_from_start(p);
        else if (p->flags & Player::Ends) p->left = p->end;
        p->position = p->passed = 0;
    }
    p->state = Player::Playing;
    call_object(p->buffer, Play, 0u, 0u, kAgain);
}
void halt_player(Player* p) {
    p->state = Player::Stopped;
    p->unknown_28 &= ~1u;
    call_object(p->buffer, Stop);
}
void set_loudness(Player* p, float volume, float pan) {
    call_object(p->buffer, SetVolume, decibels(volume));
    call_object(p->buffer, SetPan, whole(pan * 10000));
    p->unknown_41 = 0;
}
void pause_player(Player* p) {
    if (p->pauses) return;
    p->pauses = 1;
    p->state = Player::Paused;
    call_object(p->buffer, Stop);
}
void go_on(Player* p) { if (p->pauses-- == 0) start_player(p); }
} // namespace xmn::sounds
