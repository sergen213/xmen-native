// Drives DirectSound the way the game does: COM calls through guest vtables, on a guest thread, without a device.
#include "runtime/internal.h"
#include "runtime/sync.h"
#include "win32/internal.h"
#include "win32/sound.h"
#include <bit>
#include <functional>
#include <gtest/gtest.h>

namespace xmn::win32 {
Options g_options;
Host* g_host = nullptr;
int64_t g_guest_time = 0;
int64_t clock_ns() { return g_guest_time; }
}
using namespace xmn;
using namespace xmn::win32;
namespace {
std::function<void()> g_body;
void run_body(Call&) { g_body(); }
// Runs the body on a fresh guest thread.
void guest_run(std::function<void()> body) {
    static const addr entry = [] {
        init_memory(); init_thunks(); install_signal_handlers();
        set_sound_offline();
        register_dsound();
        return make_thunk("test", &run_body, 4);
    }();
    g_body = std::move(body);
    const uint32_t h = create_thread(entry, 0, 0, false, nullptr);
    const uint32_t hs[] = {h};
    ASSERT_EQ(wait_objects(hs, false, 10000), 0u);
    handles().close(h);
}
uint32_t bits(float f) { return std::bit_cast<uint32_t>(f); }
uint32_t com(addr object, uint32_t method, std::initializer_list<uint32_t> args = {}) {
    uint32_t all[12] = {object};
    std::copy(args.begin(), args.end(), all + 1);
    const addr fn = ref<uint32_t>(ref<uint32_t>(object) + method * 4);
    switch (args.size()) { // as many as the method pops
    case 0: return call(fn, {all[0]});
    case 1: return call(fn, {all[0], all[1]});
    case 2: return call(fn, {all[0], all[1], all[2]});
    case 3: return call(fn, {all[0], all[1], all[2], all[3]});
    case 4: return call(fn, {all[0], all[1], all[2], all[3], all[4]});
    case 7: return call(fn, {all[0], all[1], all[2], all[3], all[4], all[5], all[6], all[7]});
    default: ADD_FAILURE(); return ~0u;
    }
}
struct Block { // guest memory for one test
    addr a = alloc(4096);
    ~Block() { guest::free(a); }
    uint32_t& operator[](uint32_t i) { return ref<uint32_t>(a + 4 * i); }
    addr at(uint32_t i) const { return a + 4 * i; }
    addr guid(uint32_t i, std::initializer_list<uint32_t> words) { std::copy(words.begin(), words.end(), &(*this)[i]); return at(i); }
};
enum { Query = 0, AddRef, Release };
enum { CreateSoundBuffer = 3, GetCaps, Duplicate, SetCooperativeLevel };
enum { GetPosition = 4, GetFormat, GetVolume, GetFrequency = 8, GetStatus, Lock = 11, Play, SetPosition, SetFormat, SetVolume, SetPan, SetFrequency, Stop, Unlock };
constexpr uint32_t kInvalid = 0x80070057, kNoInterface = 0x80004002, kNoControl = 0x8878001e;
constexpr std::initializer_list<uint32_t> kBuffer3D{0x279afa86, 0x11ce4981, 0x200021a5, 0x60e50baf}, kListener{0x279afa84, 0x11ce4981, 0x200021a5, 0x60e50baf},
    kUnknown{0, 0, 0xc0, 0x46000000}, kBuffer8{0x6825a449, 0x4d827524, 0xe3500f92, 0x1eabb36a}, kNotify{0xb0210783, 0x11d089cd, 0xa00008af, 0x16cd25c9},
    kProperties{0x31efac30, 0x11d0515c, 0xaa00aaa9, 0x93be6100}, kDirectSound8{0xc50a7e93, 0x4834f395, 0xa97ff69e, 0x6609e59d};

addr create(uint32_t ordinal = 11) {
    Block b;
    EXPECT_EQ(call(find_export("dsound", ordinal == 11 ? "DirectSoundCreate8" : "DirectSoundCreate"), {0, b.at(0), 0}), 0u);
    EXPECT_EQ(com(b[0], SetCooperativeLevel, {0x20058, 2}), 0u);
    return b[0];
}
uint32_t make_buffer(addr ds, uint32_t flags, uint32_t rate, uint32_t channels, uint32_t bytes, addr& out, uint32_t algorithm = 0) {
    Block b;
    b[0] = 36; b[1] = flags; b[2] = bytes; b[4] = b.at(16);
    if (algorithm) b.guid(5, {algorithm, 0x11d21c1b, 0xc000f594, 0xca8ac24f});
    b[16] = 1 | channels << 16; b[17] = rate; b[18] = rate * channels * 2; b[19] = channels * 2 | 16 << 16;
    const uint32_t r = com(ds, CreateSoundBuffer, {b.a, b.at(32), 0});
    out = b[32];
    return r;
}
uint32_t query(addr object, std::initializer_list<uint32_t> iid, addr& out) { Block b; const uint32_t r = com(object, Query, {b.guid(0, iid), b.at(8)}); out = b[8]; return r; }
void fill(addr buffer, int16_t value) {
    Block b;
    ASSERT_EQ(com(buffer, 3, {(b[0] = 20, b.a)}), 0u);
    const uint32_t bytes = b[2];
    const addr fn = ref<uint32_t>(ref<uint32_t>(buffer) + Lock * 4);
    ASSERT_EQ(call(fn, {buffer, 0, bytes, b.at(8), b.at(9), 0, 0, 0}), 0u);
    std::fill_n(ptr<int16_t>(b[8]), b[9] / 2, value);
    ASSERT_EQ(com(buffer, Unlock, {b[8], b[9], 0, 0}), 0u);
}
std::vector<float> g_heard;
std::pair<float, float> advance(addr buffer, int ms) { // the last frame of that time
    sound_mixer().set_sink([](const float* p, int frames, int) { g_heard.assign(p, p + frames * 2); });
    g_guest_time += int64_t(ms) * 1'000'000;
    Block b;
    EXPECT_EQ(com(buffer, GetStatus, {b.a}), 0u);   // any look at a buffer brings the sound up to the time
    return {g_heard[g_heard.size() - 2], g_heard.back()};
}
} // namespace

TEST(DirectSound, TheGamesSoundEffectSetupPlaysAndPansWithoutAttenuation) {
    guest_run([] {
        const addr ds = create();
        Block b;
        // Primary buffer with a listener: rolloff and Doppler off, as X-Men sets them.
        b[0] = 36; b[1] = 0x11;
        ASSERT_EQ(com(ds, CreateSoundBuffer, {b.a, b.at(32), 0}), 0u);
        const addr primary = b[32];
        addr listener, sound, spatial;
        ASSERT_EQ(query(primary, kListener, listener), 0u);
        EXPECT_EQ(com(primary, Release), 0u);       // the listener keeps it alive
        b[40] = 64;
        ASSERT_EQ(com(listener, 3, {b.at(40)}), 0u);
        EXPECT_EQ(b[40 + 14], bits(1));
        b[40 + 14] = b[40 + 15] = 0;
        ASSERT_EQ(com(listener, 10, {b.at(40), 0}), 0u);

        ASSERT_EQ(make_buffer(ds, 0xb0, 32000, 1, 6400, sound, 0xc241333f), 0u);
        fill(sound, 16384);
        ASSERT_EQ(query(sound, kBuffer3D, spatial), 0u);
        EXPECT_EQ(com(spatial, 17, {0, 0}), 0u);    // SetMinDistance(0)
        EXPECT_EQ(com(spatial, 16, {0, 0}), 0u);    // SetMaxDistance(0)
        EXPECT_EQ(com(sound, SetFrequency, {200000}), 0u);
        EXPECT_EQ(com(sound, SetFrequency, {32000}), 0u);
        EXPECT_EQ(com(sound, SetPan, {0}), kNoControl);
        EXPECT_EQ(com(sound, Play, {0, 0, 1}), 0u);
        auto [left, right] = advance(sound, 20);
        EXPECT_NEAR(left, 0.5f, 1e-4); EXPECT_NEAR(right, 0.5f, 1e-4);

        // Deferred until the commit.
        EXPECT_EQ(com(spatial, 19, {bits(300), 0, 0, 1}), 0u);
        std::tie(left, right) = advance(sound, 20);
        EXPECT_NEAR(left, 0.5f, 1e-4);
        EXPECT_EQ(com(listener, 17), 0u);
        std::tie(left, right) = advance(sound, 20);
        EXPECT_NEAR(left, 0, 1e-4); EXPECT_NEAR(right, 0.5f, 1e-4);

        EXPECT_EQ(com(sound, GetStatus, {b.at(0)}), 0u);
        EXPECT_EQ(b[0], 5u);
        EXPECT_EQ(com(sound, GetPosition, {b.at(0), b.at(1)}), 0u);
        EXPECT_EQ(b[0], 60u * 32 * 2);
        EXPECT_GT(b[1], b[0]);
        EXPECT_EQ(com(sound, Stop), 0u);
        EXPECT_EQ(com(sound, GetStatus, {b.at(0)}), 0u);
        EXPECT_EQ(b[0], 0u);
        EXPECT_EQ(com(spatial, Release), 0u);
        EXPECT_EQ(com(sound, Release), 0u);
        EXPECT_EQ(com(listener, Release), 0u);
        EXPECT_EQ(com(ds, Release), 0u);
    });
}
TEST(DirectSound, EveryInterfaceLeadsToTheSameObject) {
    guest_run([] {
        const addr ds = create();
        addr sound, spatial, unknown, again, other;
        ASSERT_EQ(make_buffer(ds, 0x1b0, 22050, 1, 4000, sound), 0u);
        ASSERT_EQ(query(sound, kUnknown, unknown), 0u);
        ASSERT_EQ(query(sound, kBuffer3D, spatial), 0u);
        ASSERT_EQ(query(spatial, kUnknown, again), 0u);
        EXPECT_EQ(unknown, again);
        ASSERT_EQ(query(spatial, kBuffer8, again), 0u);
        EXPECT_EQ(again, sound);
        ASSERT_EQ(query(sound, kNotify, other), 0u);
        ASSERT_EQ(query(other, kBuffer3D, again), 0u);
        EXPECT_EQ(again, spatial);
        EXPECT_EQ(com(other, Release), 0u);
        EXPECT_EQ(query(sound, kListener, other), kNoInterface);
        EXPECT_EQ(other, 0u);
        // EAX lives in property sets: the interface is there, no set is.
        ASSERT_EQ(query(sound, kProperties, other), 0u);
        Block b;
        b[20] = 7;
        EXPECT_EQ(com(other, 5, {b.guid(0, {0x0306a6a8, 0x11d2b224, 0, 0}), 0, b.at(20)}), 0x80070492u);
        EXPECT_EQ(b[20], 0u);
        EXPECT_EQ(com(other, Release), 0u);
        EXPECT_EQ(query(ds, kDirectSound8, other), 0u);
        EXPECT_EQ(other, ds);
        EXPECT_EQ(com(ds, Release), 1u);
        // The buffer object lives until the last interface goes.
        EXPECT_EQ(com(spatial, Release), 1u);
        EXPECT_EQ(com(spatial, Release), 0u);
        for (uint32_t left = 4; left--;) EXPECT_EQ(com(sound, Release), left);
        const addr old = create(1);
        EXPECT_EQ(query(old, kDirectSound8, other), kNoInterface);
        EXPECT_EQ(com(old, Release), 0u);
        EXPECT_EQ(com(ds, Release), 0u);
    });
}
TEST(DirectSound, ArgumentsAreCheckedLikeOnWindows) {
    guest_run([] {
        const addr ds = create();
        addr sound;
        EXPECT_EQ(make_buffer(ds, 0xe0, 44100, 2, 0, sound), kInvalid);
        EXPECT_EQ(make_buffer(ds, 0xb0, 44100, 2, 4096, sound), kInvalid); // 3D needs mono
        EXPECT_EQ(make_buffer(ds, 0xe0, 44100, 2, 4096, sound, 0xc241333f), kInvalid); // an algorithm needs 3D
        ASSERT_EQ(make_buffer(ds, 0xe0, 44100, 2, 4096, sound), 0u);
        for (const int volume : {1, -10001}) EXPECT_EQ(com(sound, SetVolume, {uint32_t(volume)}), kInvalid);
        EXPECT_EQ(com(sound, SetVolume, {uint32_t(-10000)}), 0u);
        for (const uint32_t hz : {99u, 200001u}) EXPECT_EQ(com(sound, SetFrequency, {hz}), kInvalid);
        Block b;
        EXPECT_EQ(com(sound, SetFrequency, {12345}), 0u);
        EXPECT_EQ(com(sound, SetFrequency, {0}), 0u); // the original rate
        EXPECT_EQ(com(sound, GetFrequency, {b.a}), 0u);
        EXPECT_EQ(b[0], 44100u);
        EXPECT_EQ(com(sound, SetPosition, {4096}), kInvalid);
        const addr lock = ref<uint32_t>(ref<uint32_t>(sound) + Lock * 4);
        EXPECT_EQ(call(lock, {sound, 4096, 4, b.at(0), b.at(1), b.at(2), b.at(3), 0}), kInvalid);
        EXPECT_EQ(call(lock, {sound, 0, 4100, b.at(0), b.at(1), b.at(2), b.at(3), 0}), kInvalid);
        ASSERT_EQ(call(lock, {sound, 4000, 200, b.at(0), b.at(1), b.at(2), b.at(3), 0}), 0u);
        EXPECT_EQ(b[1], 96u); EXPECT_EQ(b[3], 104u); EXPECT_EQ(b[2] + 4000, b[0]);
        EXPECT_EQ(com(sound, SetFormat, {b.a}), 0x88780032u);
        EXPECT_EQ(com(sound, Release), 0u);
        b[0] = 96;
        EXPECT_EQ(com(ds, GetCaps, {b.a}), 0u);
        EXPECT_EQ(b[1] & 0x20, 0u);                 // not an emulated driver
        EXPECT_EQ(b[4], 1u);
        EXPECT_EQ(b[8], 0u);                        // no 3D hardware buffers
        EXPECT_EQ(com(ds, Release), 0u);
    });
}
TEST(DirectSound, NotificationsSignalTheGamesEvents) {
    guest_run([] {
        const addr ds = create();
        addr sound, notify;
        ASSERT_EQ(make_buffer(ds, 0x10100, 48000, 1, 9600, sound), 0u); // 100 ms
        ASSERT_EQ(query(sound, kNotify, notify), 0u);
        const uint32_t half = handles().add(new EventObject(false, false)), stop = handles().add(new EventObject(false, false));
        Block b;
        b[0] = 4800; b[1] = half; b[2] = 0xffffffff; b[3] = stop;
        ASSERT_EQ(com(notify, 3, {2, b.a}), 0u);
        ASSERT_EQ(com(sound, Play, {0, 0, 0}), 0u);
        EXPECT_EQ(com(notify, 3, {2, b.a}), 0x88780032u); // not while playing
        const uint32_t h[] = {half}, s[] = {stop};
        advance(sound, 40);
        EXPECT_EQ(wait_objects(h, false, 20), kWaitTimeout);
        advance(sound, 20);
        EXPECT_EQ(wait_objects(h, false, 2000), 0u);
        EXPECT_EQ(wait_objects(s, false, 20), kWaitTimeout);
        advance(sound, 50);
        EXPECT_EQ(wait_objects(s, false, 2000), 0u);
        EXPECT_EQ(com(notify, Release), 0u);
        EXPECT_EQ(com(sound, Release), 0u);
        EXPECT_EQ(com(ds, Release), 0u);
        handles().close(half); handles().close(stop);
    });
}
TEST(DirectSound, DuplicatesShareSamplesButNotSettings) {
    guest_run([] {
        const addr ds = create();
        Block b;
        addr sound;
        ASSERT_EQ(make_buffer(ds, 0xe0, 48000, 1, 9600, sound), 0u);
        ASSERT_EQ(com(sound, SetVolume, {uint32_t(-600)}), 0u);
        ASSERT_EQ(com(ds, Duplicate, {sound, b.a}), 0u);
        const addr twin = b[0];
        EXPECT_EQ(com(twin, GetVolume, {b.a}), 0u);
        EXPECT_EQ(int32_t(b[0]), -600);
        EXPECT_EQ(com(twin, SetVolume, {0}), 0u);
        fill(sound, 8192);
        EXPECT_EQ(com(sound, Release), 0u);
        EXPECT_EQ(com(twin, Play, {0, 0, 1}), 0u);
        EXPECT_NEAR(advance(twin, 10).first, 0.25f, 1e-4);
        EXPECT_EQ(com(twin, Release), 0u);
        EXPECT_EQ(com(ds, Release), 0u);
    });
}
