// DirectSound 8 as on a Windows machine whose sound card has no mixing hardware: every buffer is mixed in software, and
// there is no EAX. docs/audio.md lists what the game uses.
#include "win32/internal.h"
#include "win32/sound.h"
#include "audio/notifier.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <format>
#include <memory>
#include <mutex>
#include <set>
#include <utility>
#include <vector>

namespace xmn::win32 {
namespace {
using audio::Listener3D;
using audio::Mode3D;
using audio::Source3D;
using audio::Vec;

enum : uint32_t {
    DS_OK = 0, E_NOINTERFACE_ = 0x80004002, DSERR_INVALIDPARAM = 0x80070057, DSERR_OUTOFMEMORY = 0x8007000e, DSERR_NOAGGREGATION = 0x80040110,
    DSERR_UNSUPPORTED = 0x80004001, DSERR_CONTROLUNAVAIL = 0x8878001e, DSERR_INVALIDCALL = 0x88780032, DSERR_PRIOLEVELNEEDED = 0x88780046,
    DSERR_BADFORMAT = 0x88780064, DSERR_NODRIVER = 0x88780078, DSERR_ALREADYINITIALIZED = 0x88780082, DSERR_BUFFERTOOSMALL = 0x887800b4,
    DSERR_FXUNAVAILABLE = 0x887800dc, DSERR_OBJECTNOTFOUND = 0x88781161, E_PROP_SET_UNSUPPORTED = 0x80070492,
};
enum : uint32_t { // DSBCAPS_*
    PRIMARY = 1, LOCHARDWARE = 4, LOCSOFTWARE = 8, CTRL3D = 0x10, CTRLFREQUENCY = 0x20, CTRLPAN = 0x40, CTRLVOLUME = 0x80, CTRLNOTIFY = 0x100,
    CTRLFX = 0x200, STICKYFOCUS = 0x4000, GLOBALFOCUS = 0x8000, MUTE3DATMAX = 0x20000, LOCDEFER = 0x40000,
};
constexpr uint32_t kMaxBytes = 0x0fffffff, kPrimaryBytes = 32768;

struct Guid {
    uint32_t a; uint16_t b, c; uint8_t d[8];
    bool operator==(const Guid&) const = default;
};
constexpr uint8_t kDsTail[8] = {0xa5, 0x21, 0, 0x20, 0xaf, 0x0b, 0xe5, 0x60};
constexpr Guid ds_guid(uint32_t a) { return {a, 0x4981, 0x11ce, {kDsTail[0], kDsTail[1], kDsTail[2], kDsTail[3], kDsTail[4], kDsTail[5], kDsTail[6], kDsTail[7]}}; }
constexpr Guid IID_Unknown{0, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};
constexpr Guid IID_DirectSound = ds_guid(0x279afa83), IID_Listener = ds_guid(0x279afa84), IID_Buffer = ds_guid(0x279afa85), IID_Buffer3D = ds_guid(0x279afa86);
constexpr Guid IID_DirectSound8{0xc50a7e93, 0xf395, 0x4834, {0x9e, 0xf6, 0x7f, 0xa9, 0x9d, 0xe5, 0x09, 0x66}};
constexpr Guid IID_Buffer8{0x6825a449, 0x7524, 0x4d82, {0x92, 0x0f, 0x50, 0xe3, 0x6a, 0xb3, 0xab, 0x1e}};
constexpr Guid IID_Notify{0xb0210783, 0x89cd, 0x11d0, {0xaf, 0x08, 0, 0xa0, 0xc9, 0x25, 0xcd, 0x16}};
constexpr Guid IID_PropertySet{0x31efac30, 0x515c, 0x11d0, {0xa9, 0xaa, 0, 0xaa, 0, 0x61, 0xbe, 0x93}};
constexpr Guid kDefaultPlayback{0xdef00000, 0x9c6d, 0x47ed, {0xaa, 0xf1, 0x4d, 0xda, 0x8f, 0x2b, 0x5c, 0x03}};
constexpr Guid kDefaultVoice{0xdef00002, 0x9c6d, 0x47ed, {0xaa, 0xf1, 0x4d, 0xda, 0x8f, 0x2b, 0x5c, 0x03}};
constexpr Guid kDevice{0x584d4e31, 0x5344, 0x4c33, {0x8a, 0x10, 0x61, 0x75, 0x64, 0x69, 0x6f, 0x30}}; // ours; stands for "the sound card"
constexpr Guid kNoVirtualization{0xc241333f, 0x1c1b, 0x11d2, {0x94, 0xf5, 0, 0xc0, 0x4f, 0xc2, 0x8a, 0xca}};
constexpr Guid kHrtfFull{0xc2413340, 0x1c1b, 0x11d2, {0x94, 0xf5, 0, 0xc0, 0x4f, 0xc2, 0x8a, 0xca}};
constexpr Guid kHrtfLight{0xc2413342, 0x1c1b, 0x11d2, {0x94, 0xf5, 0, 0xc0, 0x4f, 0xc2, 0x8a, 0xca}};
constexpr Guid kSubtypePcm{1, 0, 0x10, {0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71}}, kSubtypeFloat{3, 0, 0x10, {0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71}};

#pragma pack(push, 1)
struct WaveFormat { uint16_t tag, channels; uint32_t rate, bytes_per_second; uint16_t align, bits, extra; };
struct WaveFormatExtensible { WaveFormat f; uint16_t valid_bits; uint32_t speakers; Guid subtype; };
#pragma pack(pop)
static_assert(sizeof(WaveFormat) == 18 && sizeof(WaveFormatExtensible) == 40);
struct BufferDesc { uint32_t size, flags, bytes, reserved; addr format; Guid algorithm; }; // without the last one up to DirectX 7
static_assert(sizeof(BufferDesc) == 36);
struct Params3D { uint32_t size; Vec position, velocity; uint32_t inside, outside; Vec cone; int32_t cone_volume; float min, max; uint32_t mode; };
struct ParamsListener { uint32_t size; Vec position, velocity, front, top; float distance, rolloff, doppler; };
static_assert(sizeof(Params3D) == 64 && sizeof(ParamsListener) == 64);
struct PositionNotify { uint32_t offset, event; };

struct Memory {                                     // shared by duplicated buffers
    addr data; uint32_t bytes;
    ~Memory() { guest::free(data); }
};
struct Buffer;
struct Device {
    bool version8 = true, open = true;              // open: the DirectSound object itself has not been released
    uint32_t level = 0, speakers = 0;
    Listener3D listener{}, pending{};               // pending: with the deferred settings
    std::set<Buffer*> buffers{};
    Buffer* primary = nullptr;
};
enum Kind { Sound, Spatial, Listening, Notifying, Properties, kKinds };
struct Buffer {
    Device* device;
    uint32_t flags;
    addr objects[kKinds]{};                         // made on demand; each counts its own references, like in Windows
    int alive = 0;                                  // objects with references
    std::array<uint8_t, sizeof(WaveFormatExtensible)> format{};
    uint32_t format_bytes = sizeof(WaveFormat);
    int32_t volume = 0, pan = 0;
    uint32_t frequency = 0;
    Source3D source{}, pending{};
    bool primary_playing = false;
    std::shared_ptr<Memory> memory{};               // like the voice, not for primary buffers
    std::unique_ptr<audio::Voice> voice{};
    const WaveFormat& wave() const { return *reinterpret_cast<const WaveFormat*>(format.data()); }
};

std::mutex g_mutex;                                 // devices, buffers and reference counts; never held while guest code runs
addr g_device_vt = 0, g_vt[kKinds]{};
std::vector<Device*> g_devices;                     // all that live, for describe_sounds()

struct Output {
    audio::Mixer mixer;
    audio::Notifier notifier{mixer, [](uint32_t event) { if (auto e = handles().as<EventObject>(event)) e->set(); }};
    std::mutex mutex;                               // what follows
    std::string device;
    int channels = 0;
    bool started = false;
    std::atomic<bool> offline = false;
    int64_t offline_start = 0, offline_frames = 0;
};
Output& output() { static Output& o = *new Output; return o; } // never destroyed: guest threads may outlive main()
audio::Mixer& mixer() { return output().mixer; }

void start_output() {
    Output& o = output();
    std::lock_guard l(o.mutex);
    if (std::exchange(o.started, true)) return;
    o.mixer.set_volumes({g_options.master_volume, g_options.music_volume, g_options.effects_volume, g_options.voice_volume, 100});
    if (o.offline) { o.offline_start = clock_ns(); return; }
    if (o.device.empty()) o.device = g_options.audio_device;
    std::string error;
    if (o.mixer.open(o.device, error, o.channels)) return;
    log::error(Cat::Audio, "no sound output: {}", error);
    o.mixer.open_silent();
}

// Offline, the sound is as far as the guest's clock whenever the game looks at it or changes it.
void follow_clock() { // g_mutex not held
    Output& o = output();
    if (!o.offline.load(std::memory_order_relaxed)) return;
    std::lock_guard l(o.mutex);
    const int64_t us = (clock_ns() - o.offline_start) / 1000, frames = us / 1000 * (audio::Mixer::kRate / 1000) + us % 1000 * (audio::Mixer::kRate / 1000) / 1000;
    if (frames > o.offline_frames) o.mixer.render(int(std::min<int64_t>(frames - o.offline_frames, INT32_MAX)));
    o.offline_frames = std::max(frames, o.offline_frames);
}

Buffer& buffer(const ComObject* o) { return *reinterpret_cast<Buffer*>(o->host); }
Device& device(const ComObject* o) { return *reinterpret_cast<Device*>(o->host); }

void apply(Buffer& b) { // g_mutex held
    if (!b.voice) return;
    const auto pan = [](int32_t v, bool right) { return (v > 0) == right || !v ? 1.f : audio::amplitude(-std::abs(v)); };
    audio::Gain g;
    g.volume = audio::amplitude(b.volume);
    g.left = pan(b.pan, false); g.right = pan(b.pan, true);
    double hz = b.frequency;
    if (b.flags & CTRL3D) {
        const audio::Heard h = audio::hear(b.source, b.device->listener);
        g.volume *= h.gain; g.spatial = h.spatial; g.direction = h.direction;
        hz *= h.pitch;
    }
    if (const Buffer* p = b.device->primary) { g.volume *= audio::amplitude(p->volume); g.left *= pan(p->pan, false); g.right *= pan(p->pan, true); }
    mixer().set_gain(*b.voice, g);
    mixer().set_rate(*b.voice, hz);
}
void apply_all(Device& d) { for (Buffer* b : d.buffers) apply(*b); }

void drop_device(Device* d) { // g_mutex held
    if (d->open || !d->buffers.empty()) return;
    std::erase(g_devices, d);
    delete d;
}
void destroy(Buffer* b) { // g_mutex held
    Device* d = b->device;
    if (b->voice) {
        output().notifier.stop(*b->voice);
        output().notifier.clear(*b->voice);
        mixer().remove(*b->voice);
    }
    d->buffers.erase(b);
    if (d->primary == b) { d->primary = nullptr; if (b->volume || b->pan) apply_all(*d); }
    for (const addr o : b->objects) guest::free(o);
    delete b;
    drop_device(d);
}
addr interface_of(Buffer& b, Kind k) { // g_mutex held; adds a reference
    if (!b.objects[k]) { b.objects[k] = make_com_object(g_vt[k], &b); ++b.alive; }
    else if (!ref<ComObject>(b.objects[k]).refs++) ++b.alive;
    return b.objects[k];
}

// ---- formats ---------------------------------------------------------------------------------------------
uint32_t read_format(const WaveFormat* w, audio::Format& f) {
    f = {int(w->rate), w->channels, w->bits, false, 0};
    if (!w->channels || w->channels > audio::kMaxChannels || w->rate < uint32_t(audio::kMinRate) || w->rate > uint32_t(audio::kMaxRate)) return DSERR_INVALIDPARAM;
    if (w->tag == 0xfffe) {
        if (w->extra < 22) return DSERR_INVALIDPARAM;
        const auto& e = *reinterpret_cast<const WaveFormatExtensible*>(w);
        f.speakers = e.speakers;
        f.is_float = e.subtype == kSubtypeFloat;
        if (!f.is_float && e.subtype != kSubtypePcm) return DSERR_BADFORMAT;
    } else if (w->tag == 3) f.is_float = true;
    else if (w->tag != 1) return DSERR_BADFORMAT;
    const bool known = f.is_float ? f.bits == 32 : f.bits == 8 || f.bits == 16 || f.bits == 24 || f.bits == 32;
    return known ? DS_OK : DSERR_BADFORMAT;
}
void keep_format(Buffer& b, const WaveFormat* w) {
    b.format = {};
    b.format_bytes = w->tag == 0xfffe ? sizeof(WaveFormatExtensible) : sizeof(WaveFormat);
    std::memcpy(b.format.data(), w, w->tag == 0xfffe ? sizeof(WaveFormatExtensible) : 16); // PCMWAVEFORMAT ends there
}

// Who plays through a buffer is only visible in the code that creates it. Addresses of Xmen.exe 444ddaa60ee7.
thread_local bool g_making_stream_buffers = false;
audio::Group group_of(addr caller, const audio::Format& f) {
    if (g_making_stream_buffers || (caller >= 0x47cfb0 && caller < 0x47d220)) return f.channels > 1 ? audio::Group::Music : audio::Group::Speech; // ZSND streams (.zss)
    if (caller >= 0x656e80 && caller < 0x658280) return audio::Group::Movie;                                        // CRI Sofdec
    return audio::Group::Effects;                                                                                   // ZSND banks (.zsd)
}

// ---- IUnknown of the buffer objects -------------------------------------------------------------------------
uint32_t b_QueryInterface(ComObject* o, const Guid* iid, addr* out) {
    if (!out || !iid) return DSERR_INVALIDPARAM;
    *out = 0;
    std::lock_guard l(g_mutex);
    Buffer& b = buffer(o);
    const bool primary = b.flags & PRIMARY;
    Kind k;
    if (*iid == IID_Unknown || *iid == IID_Buffer || (*iid == IID_Buffer8 && !primary && b.device->version8)) k = Sound;
    else if (*iid == IID_Buffer3D && !primary && b.flags & CTRL3D) k = Spatial;
    else if (*iid == IID_Listener && primary && b.flags & CTRL3D) k = Listening;
    else if (*iid == IID_Notify && !primary && b.flags & CTRLNOTIFY) k = Notifying;
    else if (*iid == IID_PropertySet) k = Properties;
    else return E_NOINTERFACE_;
    *out = interface_of(b, k);
    return DS_OK;
}
uint32_t b_AddRef(ComObject* o) { std::lock_guard l(g_mutex); if (!o->refs) ++buffer(o).alive; return ++o->refs; }
uint32_t b_Release(ComObject* o) {
    std::lock_guard l(g_mutex);
    if (!o->refs) return 0;
    const uint32_t n = --o->refs;
    if (!n && !--buffer(o).alive) destroy(&buffer(o));
    return n;
}

// ---- IDirectSoundBuffer8 -------------------------------------------------------------------------------------
uint32_t b_GetCaps(ComObject* o, uint32_t* c) {
    if (!c || c[0] < 20) return DSERR_INVALIDPARAM;
    std::lock_guard l(g_mutex);
    const Buffer& b = buffer(o);
    c[1] = b.flags & (LOCHARDWARE | LOCSOFTWARE | LOCDEFER) ? b.flags : b.flags | LOCSOFTWARE;
    c[2] = b.memory ? b.memory->bytes : kPrimaryBytes;
    c[3] = c[4] = 0;
    return DS_OK;
}
uint32_t b_GetCurrentPosition(ComObject* o, uint32_t* play, uint32_t* write) {
    follow_clock();
    std::lock_guard l(g_mutex);
    Buffer& b = buffer(o);
    uint32_t p, w;
    if (b.voice) {
        const audio::Cursor c = mixer().cursor(*b.voice);
        const uint32_t align = uint32_t(b.voice->format.frame_bytes());
        p = c.play * align; w = c.write * align;
    } else {
        const WaveFormat& f = b.wave();
        const uint32_t frames = kPrimaryBytes / f.align;
        const uint64_t at = b.primary_playing ? mixer().clock() * f.rate / audio::Mixer::kRate : 0;
        p = uint32_t(at % frames) * f.align;
        w = b.primary_playing ? uint32_t((at + f.rate / 100) % frames) * f.align : p;
    }
    if (play) *play = p;
    if (write) *write = w;
    return DS_OK;
}
uint32_t b_GetFormat(ComObject* o, uint8_t* out, uint32_t n, uint32_t* written) {
    if (!out && !written) return DSERR_INVALIDPARAM;
    std::lock_guard l(g_mutex);
    const Buffer& b = buffer(o);
    if (out) std::memcpy(out, b.format.data(), std::min(n, b.format_bytes));
    if (written) *written = out ? std::min(n, b.format_bytes) : b.format_bytes;
    return DS_OK;
}
template <class T> uint32_t get_control(ComObject* o, uint32_t control, T Buffer::* field, T* out) {
    if (!out) return DSERR_INVALIDPARAM;
    std::lock_guard l(g_mutex);
    if (!(buffer(o).flags & control)) return DSERR_CONTROLUNAVAIL;
    *out = buffer(o).*field;
    return DS_OK;
}
uint32_t b_GetVolume(ComObject* o, int32_t* v) { return get_control(o, CTRLVOLUME, &Buffer::volume, v); }
uint32_t b_GetPan(ComObject* o, int32_t* v) { return get_control(o, CTRLPAN, &Buffer::pan, v); }
uint32_t b_GetFrequency(ComObject* o, uint32_t* v) { return get_control(o, CTRLFREQUENCY, &Buffer::frequency, v); }
uint32_t b_GetStatus(ComObject* o, uint32_t* s) {
    if (!s) return DSERR_INVALIDPARAM;
    follow_clock();
    std::lock_guard l(g_mutex);
    Buffer& b = buffer(o);
    if (!b.voice) { *s = b.primary_playing ? 5 : 0; return DS_OK; }
    const audio::Cursor c = mixer().cursor(*b.voice);
    *s = c.playing ? (c.looping ? 5 : 1) | (b.flags & LOCDEFER ? 0x10 : 0) : 0; // PLAYING, LOOPING, LOCSOFTWARE
    return DS_OK;
}
uint32_t b_Initialize(ComObject*, uint32_t, uint32_t) { return DSERR_ALREADYINITIALIZED; }
uint32_t b_Lock(ComObject* o, uint32_t offset, uint32_t bytes, addr* p1, uint32_t* n1, addr* p2, uint32_t* n2, uint32_t flags) {
    follow_clock();
    if (!p1 || !n1) return DSERR_INVALIDPARAM;
    *p1 = 0; *n1 = 0;
    if (p2) *p2 = 0;
    if (n2) *n2 = 0;
    if (flags & 1) b_GetCurrentPosition(o, nullptr, &offset); // FROMWRITECURSOR
    std::lock_guard l(g_mutex);
    const Buffer& b = buffer(o);
    if (!b.memory) return DSERR_PRIOLEVELNEEDED;              // the primary buffer needs DSSCL_WRITEPRIMARY
    const uint32_t size = b.memory->bytes;
    if (flags & 2) bytes = size;                              // ENTIREBUFFER
    if (offset >= size || !bytes || bytes > size) return DSERR_INVALIDPARAM;
    const uint32_t first = std::min(bytes, size - offset);
    *p1 = b.memory->data + offset; *n1 = first;
    if (bytes > first && p2 && n2) { *p2 = b.memory->data; *n2 = bytes - first; }
    return DS_OK;
}
uint32_t b_Unlock(ComObject* o, uint32_t p1, uint32_t, uint32_t p2, uint32_t n2) {
    std::lock_guard l(g_mutex);
    const Buffer& b = buffer(o);
    if (!b.memory) return DSERR_PRIOLEVELNEEDED;
    const auto inside = [&](addr p) { return p >= b.memory->data && p < b.memory->data + b.memory->bytes; };
    if (!inside(p1) || (p2 && n2 && !inside(p2))) return DSERR_INVALIDPARAM;
    mixer().data_written();
    return DS_OK;
}
uint32_t b_Play(ComObject* o, uint32_t reserved, uint32_t priority, uint32_t flags) {
    follow_clock();
    std::lock_guard l(g_mutex);
    Buffer& b = buffer(o);
    if (reserved || (!(b.flags & LOCDEFER) && (priority || flags & ~1u))) return DSERR_INVALIDPARAM;
    if (!b.voice) { // the mix always runs; the primary buffer can only loop
        if (!(flags & 1)) return DSERR_INVALIDPARAM;
        b.primary_playing = true;
        return DS_OK;
    }
    if (flags & 2) return DSERR_CONTROLUNAVAIL;     // LOCHARDWARE
    output().notifier.poll();                       // what the last pass still owes
    mixer().play(*b.voice, flags & 1);
    output().notifier.started(*b.voice);
    return DS_OK;
}
uint32_t b_SetCurrentPosition(ComObject* o, uint32_t at) {
    follow_clock();
    std::lock_guard l(g_mutex);
    Buffer& b = buffer(o);
    if (!b.voice) return DSERR_INVALIDCALL;
    if (at >= b.memory->bytes) return DSERR_INVALIDPARAM;
    output().notifier.poll();
    mixer().seek(*b.voice, at / uint32_t(b.voice->format.frame_bytes()));
    output().notifier.started(*b.voice);
    return DS_OK;
}
uint32_t b_SetFormat(ComObject* o, const WaveFormat* w) {
    if (!w) return DSERR_INVALIDPARAM;
    std::lock_guard l(g_mutex);
    Buffer& b = buffer(o);
    if (!(b.flags & PRIMARY)) return DSERR_INVALIDCALL;
    if (b.device->level < 2) return DSERR_PRIOLEVELNEEDED;
    audio::Format f;
    if (const uint32_t e = read_format(w, f)) return e;
    keep_format(b, w);                              // remembered only: the mix is always float at 48 kHz
    reinterpret_cast<WaveFormat*>(b.format.data())->align = uint16_t(f.frame_bytes());
    log::debug(Cat::Audio, "primary format {} Hz, {} bit, {} channels", f.rate, f.bits, f.channels);
    return DS_OK;
}
uint32_t b_SetVolume(ComObject* o, int32_t v) {
    follow_clock();
    std::lock_guard l(g_mutex);
    Buffer& b = buffer(o);
    if (!(b.flags & CTRLVOLUME)) return DSERR_CONTROLUNAVAIL;
    if (v > 0 || v < -10000) return DSERR_INVALIDPARAM;
    b.volume = v;
    if (b.voice) apply(b); else apply_all(*b.device);
    return DS_OK;
}
uint32_t b_SetPan(ComObject* o, int32_t v) {
    follow_clock();
    std::lock_guard l(g_mutex);
    Buffer& b = buffer(o);
    if (!(b.flags & CTRLPAN)) return DSERR_CONTROLUNAVAIL;
    if (v > 10000 || v < -10000) return DSERR_INVALIDPARAM;
    b.pan = v;
    if (b.voice) apply(b); else apply_all(*b.device);
    return DS_OK;
}
uint32_t b_SetFrequency(ComObject* o, uint32_t hz) {
    follow_clock();
    std::lock_guard l(g_mutex);
    Buffer& b = buffer(o);
    if (!(b.flags & CTRLFREQUENCY) || !b.voice) return DSERR_CONTROLUNAVAIL;
    if (!hz) hz = b.wave().rate;                    // DSBFREQUENCY_ORIGINAL
    if (hz < uint32_t(audio::kMinRate) || hz > uint32_t(audio::kMaxRate)) return DSERR_INVALIDPARAM;
    b.frequency = hz;
    apply(b);
    return DS_OK;
}
uint32_t b_Stop(ComObject* o) {
    follow_clock();
    std::lock_guard l(g_mutex);
    Buffer& b = buffer(o);
    if (b.voice) output().notifier.stop(*b.voice); else b.primary_playing = false;
    return DS_OK;
}
uint32_t b_Restore(ComObject*) { return DS_OK; }    // buffers are never lost
uint32_t b_SetFX(ComObject* o, uint32_t count, uint32_t effects, uint32_t* results) {
    std::lock_guard l(g_mutex);
    Buffer& b = buffer(o);
    if (!(b.flags & CTRLFX)) return DSERR_CONTROLUNAVAIL;
    if (!count != !effects) return DSERR_INVALIDPARAM;
    if (mixer().cursor(*b.voice).playing) return DSERR_INVALIDCALL;
    if (!count) return DS_OK;
    if (results) std::fill_n(results, count, 5u);   // DSFXR_UNKNOWN: the effect is not registered on this machine
    return DSERR_FXUNAVAILABLE;
}
uint32_t b_AcquireResources(ComObject*, uint32_t, uint32_t, uint32_t) { return DS_OK; }
uint32_t b_GetObjectInPath(ComObject*, uint32_t, uint32_t, uint32_t, addr* out) { if (!out) return DSERR_INVALIDPARAM; *out = 0; return DSERR_OBJECTNOTFOUND; }

// ---- IDirectSound3DBuffer8 --------------------------------------------------------------------------------------
bool finite(const Vec& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
// Immediate settings go into both copies, so that a later commit does not undo them.
template <class F> uint32_t set3d(ComObject* o, uint32_t when, F change) {
    if (when > 1) return DSERR_INVALIDPARAM;
    std::lock_guard l(g_mutex);
    Buffer& b = buffer(o);
    change(b.pending);
    if (!when) { change(b.source); apply(b); }      // DS3D_IMMEDIATE
    return DS_OK;
}
template <class T, class F> uint32_t get3d(ComObject* o, T* out, F read) {
    if (!out) return DSERR_INVALIDPARAM;
    std::lock_guard l(g_mutex);
    *out = read(std::as_const(buffer(o).source));
    return DS_OK;
}
bool good_cone(uint32_t in, uint32_t out) { return in <= 360 && out <= 360 && in <= out; }
bool good_distance(float v) { return v >= 0 && std::isfinite(v); } // 0 is what the game passes
uint32_t s_GetAllParameters(ComObject* o, Params3D* p) {
    if (!p || p->size < sizeof(Params3D)) return DSERR_INVALIDPARAM;
    std::lock_guard l(g_mutex);
    const Source3D& s = buffer(o).source;
    *p = {p->size, s.position, s.velocity, s.inside_angle, s.outside_angle, s.cone, s.cone_outside_volume, s.min_distance, s.max_distance, uint32_t(s.mode)};
    return DS_OK;
}
uint32_t s_SetAllParameters(ComObject* o, const Params3D* p, uint32_t when) {
    if (!p || p->size < sizeof(Params3D) || !finite(p->position) || !finite(p->velocity) || !finite(p->cone) || !good_cone(p->inside, p->outside)
        || p->cone_volume > 0 || p->cone_volume < -10000 || !good_distance(p->min) || !good_distance(p->max) || p->mode > 2) return DSERR_INVALIDPARAM;
    return set3d(o, when, [&](Source3D& s) { s = {p->position, p->velocity, p->inside, p->outside, p->cone, p->cone_volume, p->min, p->max, Mode3D(p->mode), s.mute_at_max}; });
}
uint32_t s_GetConeAngles(ComObject* o, uint32_t* in, uint32_t* out) {
    if (!in || !out) return DSERR_INVALIDPARAM;
    std::lock_guard l(g_mutex);
    *in = buffer(o).source.inside_angle; *out = buffer(o).source.outside_angle;
    return DS_OK;
}
uint32_t s_GetConeOrientation(ComObject* o, Vec* v) { return get3d(o, v, [](auto& s) { return s.cone; }); }
uint32_t s_GetConeOutsideVolume(ComObject* o, int32_t* v) { return get3d(o, v, [](auto& s) { return s.cone_outside_volume; }); }
uint32_t s_GetMaxDistance(ComObject* o, float* v) { return get3d(o, v, [](auto& s) { return s.max_distance; }); }
uint32_t s_GetMinDistance(ComObject* o, float* v) { return get3d(o, v, [](auto& s) { return s.min_distance; }); }
uint32_t s_GetMode(ComObject* o, uint32_t* v) { return get3d(o, v, [](auto& s) { return uint32_t(s.mode); }); }
uint32_t s_GetPosition(ComObject* o, Vec* v) { return get3d(o, v, [](auto& s) { return s.position; }); }
uint32_t s_GetVelocity(ComObject* o, Vec* v) { return get3d(o, v, [](auto& s) { return s.velocity; }); }
uint32_t s_SetConeAngles(ComObject* o, uint32_t in, uint32_t out, uint32_t when) { return good_cone(in, out) ? set3d(o, when, [=](Source3D& s) { s.inside_angle = in; s.outside_angle = out; }) : uint32_t(DSERR_INVALIDPARAM); }
uint32_t s_SetConeOrientation(ComObject* o, float x, float y, float z, uint32_t when) { const Vec v{x, y, z}; return finite(v) ? set3d(o, when, [=](Source3D& s) { s.cone = v; }) : uint32_t(DSERR_INVALIDPARAM); }
uint32_t s_SetConeOutsideVolume(ComObject* o, int32_t v, uint32_t when) { return v <= 0 && v >= -10000 ? set3d(o, when, [=](Source3D& s) { s.cone_outside_volume = v; }) : uint32_t(DSERR_INVALIDPARAM); }
uint32_t s_SetMaxDistance(ComObject* o, float v, uint32_t when) { return good_distance(v) ? set3d(o, when, [=](Source3D& s) { s.max_distance = v; }) : uint32_t(DSERR_INVALIDPARAM); }
uint32_t s_SetMinDistance(ComObject* o, float v, uint32_t when) { return good_distance(v) ? set3d(o, when, [=](Source3D& s) { s.min_distance = v; }) : uint32_t(DSERR_INVALIDPARAM); }
uint32_t s_SetMode(ComObject* o, uint32_t v, uint32_t when) { return v <= 2 ? set3d(o, when, [=](Source3D& s) { s.mode = Mode3D(v); }) : uint32_t(DSERR_INVALIDPARAM); }
uint32_t s_SetPosition(ComObject* o, float x, float y, float z, uint32_t when) { const Vec v{x, y, z}; return finite(v) ? set3d(o, when, [=](Source3D& s) { s.position = v; }) : uint32_t(DSERR_INVALIDPARAM); }
uint32_t s_SetVelocity(ComObject* o, float x, float y, float z, uint32_t when) { const Vec v{x, y, z}; return finite(v) ? set3d(o, when, [=](Source3D& s) { s.velocity = v; }) : uint32_t(DSERR_INVALIDPARAM); }

// ---- IDirectSound3DListener8 -------------------------------------------------------------------------------------
template <class F> uint32_t set_listener(ComObject* o, uint32_t when, bool good, F change) {
    if (when > 1 || !good) return DSERR_INVALIDPARAM;
    std::lock_guard l(g_mutex);
    Device& d = *buffer(o).device;
    change(d.pending);
    if (!when) { change(d.listener); apply_all(d); }
    return DS_OK;
}
template <class T, class F> uint32_t get_listener(ComObject* o, T* out, F read) {
    if (!out) return DSERR_INVALIDPARAM;
    std::lock_guard l(g_mutex);
    *out = read(std::as_const(buffer(o).device->listener));
    return DS_OK;
}
bool good_axes(const Vec& front, const Vec& top) { return finite(front) && finite(top) && audio::length(audio::cross(top, front)) > 0; }
bool in_range(float v, float most) { return v >= 0 && v <= most; }
uint32_t l_GetAllParameters(ComObject* o, ParamsListener* p) {
    if (!p || p->size < sizeof(ParamsListener)) return DSERR_INVALIDPARAM;
    std::lock_guard l(g_mutex);
    const Listener3D& s = buffer(o).device->listener;
    *p = {p->size, s.position, s.velocity, s.front, s.top, s.distance_factor, s.rolloff, s.doppler};
    return DS_OK;
}
uint32_t l_SetAllParameters(ComObject* o, const ParamsListener* p, uint32_t when) {
    if (!p || p->size < sizeof(ParamsListener)) return DSERR_INVALIDPARAM;
    const bool good = finite(p->position) && finite(p->velocity) && good_axes(p->front, p->top) && p->distance > 0 && std::isfinite(p->distance) && in_range(p->rolloff, 10) && in_range(p->doppler, 10);
    return set_listener(o, when, good, [&](Listener3D& s) { s = {p->position, p->velocity, p->front, p->top, p->distance, p->rolloff, p->doppler}; });
}
uint32_t l_GetDistanceFactor(ComObject* o, float* v) { return get_listener(o, v, [](auto& s) { return s.distance_factor; }); }
uint32_t l_GetDopplerFactor(ComObject* o, float* v) { return get_listener(o, v, [](auto& s) { return s.doppler; }); }
uint32_t l_GetOrientation(ComObject* o, Vec* front, Vec* top) { const uint32_t e = get_listener(o, front, [](auto& s) { return s.front; }); return e ? e : get_listener(o, top, [](auto& s) { return s.top; }); }
uint32_t l_GetPosition(ComObject* o, Vec* v) { return get_listener(o, v, [](auto& s) { return s.position; }); }
uint32_t l_GetRolloffFactor(ComObject* o, float* v) { return get_listener(o, v, [](auto& s) { return s.rolloff; }); }
uint32_t l_GetVelocity(ComObject* o, Vec* v) { return get_listener(o, v, [](auto& s) { return s.velocity; }); }
uint32_t l_SetDistanceFactor(ComObject* o, float v, uint32_t when) { return set_listener(o, when, v > 0 && std::isfinite(v), [=](Listener3D& s) { s.distance_factor = v; }); }
uint32_t l_SetDopplerFactor(ComObject* o, float v, uint32_t when) { return set_listener(o, when, in_range(v, 10), [=](Listener3D& s) { s.doppler = v; }); }
uint32_t l_SetOrientation(ComObject* o, float a, float b, float c, float d, float e, float f, uint32_t when) { const Vec front{a, b, c}, top{d, e, f}; return set_listener(o, when, good_axes(front, top), [=](Listener3D& s) { s.front = front; s.top = top; }); }
uint32_t l_SetPosition(ComObject* o, float x, float y, float z, uint32_t when) { const Vec v{x, y, z}; return set_listener(o, when, finite(v), [=](Listener3D& s) { s.position = v; }); }
uint32_t l_SetRolloffFactor(ComObject* o, float v, uint32_t when) { return set_listener(o, when, in_range(v, 10), [=](Listener3D& s) { s.rolloff = v; }); }
uint32_t l_SetVelocity(ComObject* o, float x, float y, float z, uint32_t when) { const Vec v{x, y, z}; return set_listener(o, when, finite(v), [=](Listener3D& s) { s.velocity = v; }); }
uint32_t l_CommitDeferredSettings(ComObject* o) {
    follow_clock();
    std::lock_guard l(g_mutex);
    Device& d = *buffer(o).device;
    d.listener = d.pending;
    for (Buffer* b : d.buffers) { b->source = b->pending; apply(*b); }
    return DS_OK;
}

// ---- IDirectSoundNotify8, IKsPropertySet -------------------------------------------------------------------------
uint32_t n_SetNotificationPositions(ComObject* o, uint32_t count, const PositionNotify* p) {
    if (count && !p) return DSERR_INVALIDPARAM;
    std::lock_guard l(g_mutex);
    Buffer& b = buffer(o);
    if (mixer().cursor(*b.voice).playing) return DSERR_INVALIDCALL;
    std::vector<audio::Mark> marks;
    for (uint32_t i = 0; i < count; ++i) {
        const bool at_stop = p[i].offset == audio::kAtStop; // DSBPN_OFFSETSTOP
        if (!at_stop && p[i].offset >= b.memory->bytes) return DSERR_INVALIDPARAM;
        marks.push_back({at_stop ? audio::kAtStop : p[i].offset / uint32_t(b.voice->format.frame_bytes()), p[i].event});
    }
    output().notifier.set(*b.voice, std::move(marks));
    return DS_OK;
}
void refuse_properties(const Guid* set) {
    static std::once_flag once;
    std::call_once(once, [&] { log::info(Cat::Audio, "property set {:08x} asked for (EAX or a driver's own); not available", set ? set->a : 0); });
}
uint32_t p_Get(ComObject*, const Guid* set, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t* returned) { refuse_properties(set); if (returned) *returned = 0; return E_PROP_SET_UNSUPPORTED; }
uint32_t p_Set(ComObject*, const Guid* set, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) { refuse_properties(set); return E_PROP_SET_UNSUPPORTED; }
uint32_t p_QuerySupport(ComObject*, const Guid* set, uint32_t, uint32_t* support) { refuse_properties(set); if (support) *support = 0; return E_PROP_SET_UNSUPPORTED; }

// ---- IDirectSound8 -----------------------------------------------------------------------------------------------
uint32_t d_QueryInterface(ComObject* o, const Guid* iid, addr* out) {
    if (!out || !iid) return DSERR_INVALIDPARAM;
    *out = 0;
    if (*iid != IID_Unknown && *iid != IID_DirectSound && !(*iid == IID_DirectSound8 && device(o).version8)) return E_NOINTERFACE_;
    com_add_ref(o);
    *out = to_guest(o);
    return DS_OK;
}
uint32_t d_Release(ComObject* o) {
    const uint32_t n = com_drop_ref(o);
    if (n) return n;
    std::lock_guard l(g_mutex);
    Device& d = device(o);
    d.open = false;
    // Windows frees the buffers here. Ours stay valid until their own release, but silent.
    for (Buffer* b : d.buffers) if (b->voice) output().notifier.stop(*b->voice);
    drop_device(&d);
    guest::free(to_guest(o));
    return 0;
}
uint32_t new_buffer(Device& d, uint32_t flags, const WaveFormat* w, const audio::Format& f, std::shared_ptr<Memory> memory, audio::Group group, const Buffer* like, addr* out) { // g_mutex held
    auto* b = new Buffer{.device = &d, .flags = flags};
    keep_format(*b, w);
    b->frequency = w->rate;
    if (like) { b->volume = like->volume; b->pan = like->pan; b->frequency = like->frequency; b->source = like->source; b->pending = like->pending; }
    b->source.mute_at_max = b->pending.mute_at_max = flags & MUTE3DATMAX;
    if (memory) {
        b->voice = std::make_unique<audio::Voice>(ptr(memory->data), memory->bytes, f, group, !(flags & (GLOBALFOCUS | STICKYFOCUS)));
        b->memory = std::move(memory);
        apply(*b);
        mixer().add(*b->voice);
    } else d.primary = b;
    d.buffers.insert(b);
    *out = interface_of(*b, Sound);
    return DS_OK;
}
uint32_t d_CreateSoundBuffer(ComObject* o, const BufferDesc* desc, addr* out, uint32_t outer) {
    if (!out) return DSERR_INVALIDPARAM;
    *out = 0;
    if (!desc || (desc->size != sizeof(BufferDesc) && desc->size != 20)) return DSERR_INVALIDPARAM;
    if (outer) return DSERR_NOAGGREGATION;
    const uint32_t flags = desc->flags;
    const audio::Group caller = group_of(caller_address(), {.channels = desc->format && !(flags & PRIMARY) ? ref<WaveFormat>(desc->format).channels : 1});
    std::lock_guard l(g_mutex);
    Device& d = device(o);
    if (flags & PRIMARY) {
        if (desc->format || desc->bytes || flags & (CTRLFREQUENCY | CTRLNOTIFY | CTRLFX)) return DSERR_INVALIDPARAM;
        if (d.primary) { d.primary->flags |= flags; *out = interface_of(*d.primary, Sound); return DS_OK; } // there is only one
        const WaveFormat standard{1, 2, 22050, 44100, 2, 8, 0};
        return new_buffer(d, flags, &standard, {}, nullptr, caller, nullptr, out);
    }
    const auto* w = ptr<const WaveFormat>(desc->format);
    if (!w || desc->bytes < 4 || desc->bytes > kMaxBytes || (flags & LOCHARDWARE && flags & (LOCSOFTWARE | LOCDEFER))) return DSERR_INVALIDPARAM;
    audio::Format f;
    if (const uint32_t e = read_format(w, f)) {
        log::warn(Cat::Audio, "refused a sample format: tag {:#x}, {} Hz, {} bit, {} channels", w->tag, w->rate, w->bits, w->channels);
        return e;
    }
    if (desc->bytes < uint32_t(f.frame_bytes())) return DSERR_INVALIDPARAM;
    if (d.version8 && flags & CTRL3D && (f.channels != 1 || flags & CTRLPAN)) return DSERR_INVALIDPARAM;
    if (desc->size == sizeof(BufferDesc) && desc->algorithm != Guid{}) {
        const Guid& a = desc->algorithm;
        if (!(flags & CTRL3D) || (a != kNoVirtualization && a != kHrtfFull && a != kHrtfLight)) return DSERR_INVALIDPARAM;
    }
    if (flags & CTRLFX && uint64_t(desc->bytes) * 1000 < uint64_t(f.frame_bytes()) * f.rate * 150) return DSERR_BUFFERTOOSMALL;
    if (flags & LOCHARDWARE) return DSERR_CONTROLUNAVAIL;
    const addr data = alloc(desc->bytes);
    if (!data) return DSERR_OUTOFMEMORY;
    if (f.bits == 8) std::memset(ptr(data), 0x80, desc->bytes);
    log::debug(Cat::Audio, "sound buffer: {} bytes, {} Hz, {} bit, {} channels, flags {:#x}, group {}", desc->bytes, f.rate, f.bits, f.channels, flags, uint32_t(caller));
    return new_buffer(d, flags, w, f, std::make_shared<Memory>(data, desc->bytes), caller, nullptr, out);
}
uint32_t d_GetCaps(ComObject*, uint32_t* c) {
    constexpr uint32_t size = 96;
    if (!c || c[0] < size) return DSERR_INVALIDPARAM;
    std::fill_n(c + 1, size / 4 - 1, 0u);
    c[1] = 0x1 | 0x2 | 0x4 | 0x8 | 0x10 | 0x40 | 0xf00; // mono, stereo, 8 and 16 bit everywhere; continuous rate; certified
    c[2] = uint32_t(audio::kMinRate); c[3] = uint32_t(audio::kMaxRate); c[4] = 1; // no mixing hardware: all other counts are 0
    return DS_OK;
}
uint32_t d_DuplicateSoundBuffer(ComObject* o, ComObject* from, addr* out) {
    if (!out) return DSERR_INVALIDPARAM;
    *out = 0;
    if (!from) return DSERR_INVALIDPARAM;
    std::lock_guard l(g_mutex);
    const Buffer& b = buffer(from);
    if (b.device != &device(o)) return DSERR_INVALIDPARAM;
    if (!b.voice || b.flags & CTRLFX) return DSERR_INVALIDCALL;
    return new_buffer(*b.device, b.flags, &b.wave(), b.voice->format, b.memory, b.voice->group, &b, out);
}
uint32_t d_SetCooperativeLevel(ComObject* o, uint32_t window, uint32_t level) {
    if (!window || !level || level > 4) return DSERR_INVALIDPARAM;
    if (level == 4) return DSERR_UNSUPPORTED;       // WRITEPRIMARY: gone since Windows Vista
    std::lock_guard l(g_mutex);
    device(o).level = level;
    return DS_OK;
}
uint32_t d_Compact(ComObject* o) { std::lock_guard l(g_mutex); return device(o).level < 2 ? uint32_t(DSERR_PRIOLEVELNEEDED) : uint32_t(DS_OK); }
uint32_t d_GetSpeakerConfig(ComObject* o, uint32_t* v) {
    if (!v) return DSERR_INVALIDPARAM;
    std::lock_guard l(g_mutex);
    const int channels = mixer().statistics().channels;
    *v = device(o).speakers ? device(o).speakers : channels == 8 ? 8 : channels == 6 ? 6 : 4; // 7POINT1_SURROUND, 5POINT1, STEREO
    return DS_OK;
}
uint32_t d_SetSpeakerConfig(ComObject* o, uint32_t v) {
    if ((v & 0xff) > 9) return DSERR_INVALIDPARAM;
    std::lock_guard l(g_mutex);
    device(o).speakers = v;                         // remembered only: the layout is the user's choice
    return DS_OK;
}
uint32_t d_Initialize(ComObject*, uint32_t) { return DSERR_ALREADYINITIALIZED; }
uint32_t d_VerifyCertification(ComObject*, uint32_t* v) { if (!v) return DSERR_INVALIDPARAM; *v = 0; return DS_OK; } // DS_CERTIFIED

// ---- exports ------------------------------------------------------------------------------------------------------
void make_vtables() {
#define M(fn) stdcall_thunk<fn>(#fn)
    g_device_vt = make_vtable(std::array{M(d_QueryInterface), M(com_add_ref), M(d_Release), M(d_CreateSoundBuffer), M(d_GetCaps), M(d_DuplicateSoundBuffer), M(d_SetCooperativeLevel), M(d_Compact),
        M(d_GetSpeakerConfig), M(d_SetSpeakerConfig), M(d_Initialize), M(d_VerifyCertification)});
    const addr query = M(b_QueryInterface), add = M(b_AddRef), release = M(b_Release);
    g_vt[Sound] = make_vtable(std::array{query, add, release, M(b_GetCaps), M(b_GetCurrentPosition), M(b_GetFormat), M(b_GetVolume), M(b_GetPan), M(b_GetFrequency), M(b_GetStatus), M(b_Initialize), M(b_Lock), M(b_Play),
        M(b_SetCurrentPosition), M(b_SetFormat), M(b_SetVolume), M(b_SetPan), M(b_SetFrequency), M(b_Stop), M(b_Unlock), M(b_Restore), M(b_SetFX), M(b_AcquireResources), M(b_GetObjectInPath)});
    g_vt[Spatial] = make_vtable(std::array{query, add, release, M(s_GetAllParameters), M(s_GetConeAngles), M(s_GetConeOrientation), M(s_GetConeOutsideVolume), M(s_GetMaxDistance), M(s_GetMinDistance), M(s_GetMode),
        M(s_GetPosition), M(s_GetVelocity), M(s_SetAllParameters), M(s_SetConeAngles), M(s_SetConeOrientation), M(s_SetConeOutsideVolume), M(s_SetMaxDistance), M(s_SetMinDistance), M(s_SetMode), M(s_SetPosition), M(s_SetVelocity)});
    g_vt[Listening] = make_vtable(std::array{query, add, release, M(l_GetAllParameters), M(l_GetDistanceFactor), M(l_GetDopplerFactor), M(l_GetOrientation), M(l_GetPosition), M(l_GetRolloffFactor), M(l_GetVelocity),
        M(l_SetAllParameters), M(l_SetDistanceFactor), M(l_SetDopplerFactor), M(l_SetOrientation), M(l_SetPosition), M(l_SetRolloffFactor), M(l_SetVelocity), M(l_CommitDeferredSettings)});
    g_vt[Notifying] = make_vtable(std::array{query, add, release, M(n_SetNotificationPositions)});
    g_vt[Properties] = make_vtable(std::array{query, add, release, M(p_Get), M(p_Set), M(p_QuerySupport)});
#undef M
}
uint32_t create(const Guid* which, addr* out, uint32_t outer, bool version8) {
    if (!out) return DSERR_INVALIDPARAM;
    *out = 0;
    if (outer) return DSERR_NOAGGREGATION;
    if (which && *which != Guid{} && *which != kDefaultPlayback && *which != kDefaultVoice && *which != kDevice) return DSERR_NODRIVER;
    static std::once_flag once;
    std::call_once(once, make_vtables);
    start_output();
    auto* const d = new Device{.version8 = version8};
    *out = make_com_object(g_device_vt, d);
    std::lock_guard l(g_mutex);
    g_devices.push_back(d);
    return DS_OK;
}
uint32_t DirectSoundCreate(const Guid* g, addr* out, uint32_t outer) { return create(g, out, outer, false); }
uint32_t DirectSoundCreate8(const Guid* g, addr* out, uint32_t outer) { return create(g, out, outer, true); }

template <class C> uint32_t enumerate(addr callback, uint32_t context) {
    if (!callback) return DSERR_INVALIDPARAM;
    const auto text = [](std::string_view s) {
        const addr a = alloc((s.size() + 1) * sizeof(C));
        std::ranges::copy(s, ptr<C>(a));
        return a;
    };
    const addr id = alloc(sizeof(Guid)), first = text("Primary Sound Driver"), second = text("Speakers"), none = text(""), module = text("dsound.dll");
    ref<Guid>(id) = kDevice;
    if (call(callback, {0, first, none, context})) call(callback, {id, second, module, context});
    for (const addr a : {id, first, second, none, module}) guest::free(a);
    return DS_OK;
}
uint32_t DirectSoundEnumerateA(addr callback, uint32_t context) { return enumerate<char>(callback, context); }
uint32_t DirectSoundEnumerateW(addr callback, uint32_t context) { return enumerate<char16_t>(callback, context); }
// No recording device: the enumerations find nothing and the constructors fail as on a machine without one.
uint32_t capture_enumerate(addr callback, uint32_t) { return callback ? uint32_t(DS_OK) : uint32_t(DSERR_INVALIDPARAM); }
uint32_t capture_create(uint32_t, addr* out, uint32_t outer) {
    if (!out) return DSERR_INVALIDPARAM;
    *out = 0;
    return outer ? DSERR_NOAGGREGATION : DSERR_NODRIVER;
}
uint32_t GetDeviceID(const Guid* from, Guid* to) {
    if (!from || !to) return DSERR_INVALIDPARAM;
    if (*from != kDefaultPlayback && *from != kDefaultVoice && *from != kDevice) return DSERR_NODRIVER;
    *to = kDevice;
    return DS_OK;
}
} // namespace

audio::Mixer& sound_mixer() { return mixer(); }
audio::Mixer& running_mixer() {
    start_output();
    follow_clock();
    return mixer();
}
void set_sound_device(const std::string& name, int channels) {
    Output& o = output();
    std::lock_guard l(o.mutex);
    o.device = name;
    o.channels = channels;
    if (!o.started || o.offline) return;
    std::string error;
    if (o.mixer.open(name, error, channels)) return;
    log::error(Cat::Audio, "no sound output: {}", error);
    o.mixer.open_silent();
}
void set_sound_offline() { output().offline = true; }
std::array<uint32_t, 4> sound_tables() { return {g_vt[Sound], g_vt[Spatial], g_vt[Listening], g_vt[Notifying]}; }
MakingStreamBuffers::MakingStreamBuffers() { g_making_stream_buffers = true; }
MakingStreamBuffers::~MakingStreamBuffers() { g_making_stream_buffers = false; }

std::string describe_sounds() {
    follow_clock();
    std::lock_guard l(g_mutex);
    const auto place = [](const Vec& v) { return std::format("{} {} {}", v.x, v.y, v.z); };
    std::vector<std::string> playing;
    std::string text;
    for (Device* const d : g_devices) {
        const Listener3D& ears = d->listener;
        text += std::format(" listener {} moves {} front {} top {} doppler {} distance {}", place(ears.position), place(ears.velocity), place(ears.front), place(ears.top), ears.doppler, ears.distance_factor);
        for (Buffer* const b : d->buffers) {
            if (!b->voice) continue;
            const audio::Cursor c = mixer().cursor(*b->voice);
            if (!c.playing) continue;
            std::string s = std::format(" | {} bytes {} Hz{} volume {} pan {} frequency {}", b->memory->bytes, b->wave().rate, c.looping ? " loops" : "", b->volume, b->pan, b->frequency);
            if (b->flags & CTRL3D) s += std::format(" at {} moves {} from {} to {} mode {}", place(b->source.position), place(b->source.velocity), b->source.min_distance, b->source.max_distance, uint32_t(b->source.mode));
            playing.push_back(std::move(s));
        }
    }
    std::ranges::sort(playing);                            // the order of the buffers is that of host addresses
    for (const std::string& s : playing) text += s;
    return text;
}

void register_dsound() {
    const auto add = [](uint32_t ordinal, const char* name, addr thunk) { export_ordinal("dsound", ordinal, thunk); export_symbol("dsound", name, thunk); };
#define E(ordinal, fn) add(ordinal, #fn, stdcall_thunk<fn>(#fn))
    E(1, DirectSoundCreate); E(2, DirectSoundEnumerateA); E(3, DirectSoundEnumerateW); E(9, GetDeviceID); E(11, DirectSoundCreate8);
#undef E
    const addr create = stdcall_thunk<capture_create>("DirectSoundCaptureCreate"), list = stdcall_thunk<capture_enumerate>("DirectSoundCaptureEnumerate");
    add(6, "DirectSoundCaptureCreate", create); add(12, "DirectSoundCaptureCreate8", create);
    add(7, "DirectSoundCaptureEnumerateA", list); add(8, "DirectSoundCaptureEnumerateW", list);
}
void shutdown_audio() { mixer().close(); }
} // namespace xmn::win32
