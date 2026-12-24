#include "audio/notifier.h"
#include "tone.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <gtest/gtest.h>
#include <new>
#include <random>

using namespace xmn::audio;
namespace {
thread_local bool t_counting = false;
thread_local int t_allocations = 0;
int64_t g_now = 0;                                  // the manual clock
int64_t manual_now() { return g_now; }
constexpr int64_t kMs = 1'000'000;
const std::vector<int16_t> kLoud(4800, 16384);      // half of full scale
int64_t frames_ns(int64_t frames) { return frames * 1'000'000'000 / Mixer::kRate; }
} // namespace
#if defined(__SANITIZE_ADDRESS__)
constexpr bool kCanCount = false;                   // it has its own allocator
#else
constexpr bool kCanCount = true;
// Not inlined, or GCC takes malloc and free for a mismatched pair.
[[gnu::noinline]] void* operator new(size_t n) { if (t_counting) ++t_allocations; if (void* p = std::malloc(n)) return p; throw std::bad_alloc(); }
[[gnu::noinline]] void operator delete(void* p) noexcept { std::free(p); }
[[gnu::noinline]] void operator delete(void* p, size_t) noexcept { std::free(p); }
#endif

TEST(Mixer, ASoundStartsAtTheUsersVolumeFromItsFirstSample) {
    for (const auto& [effects, level] : {std::pair{100, 0.5f}, {50, 0.25f}, {0, 0.f}}) {
        Mixer m;
        Sound s(kLoud);
        m.set_volumes({.effects = effects});
        m.add(s.voice);
        m.play(s.voice, false);
        const auto out = mixed(m, 480);
        EXPECT_NEAR(peak(out), level, 1e-4) << effects;
        EXPECT_NEAR(out[0], level, 1e-4) << effects;
        m.remove(s.voice);
    }
}
TEST(Mixer, GroupsHaveTheirOwnVolume) {
    Mixer m;
    m.set_volumes({.master = 50, .music = 40, .effects = 0, .speech = 80, .movie = 20});
    for (const auto& [group, level] : {std::pair{Group::Music, 0.1f}, {Group::Effects, 0.f}, {Group::Speech, 0.2f}, {Group::Movie, 0.05f}}) {
        Sound s(kLoud, Mixer::kRate, group);
        m.add(s.voice);
        m.play(s.voice, false);
        EXPECT_NEAR(peak(mixed(m, 480)), level, 1e-4) << int(group);
        m.remove(s.voice);
    }
}
TEST(Mixer, InTheBackgroundOnlyGlobalBuffersAreHeardAndAllKeepRunning) {
    Mixer m;
    Sound global(kLoud), bound(kLoud, Mixer::kRate, Group::Effects, 1, true);
    m.add(global.voice); m.add(bound.voice);
    m.play(global.voice, true); m.play(bound.voice, true);
    EXPECT_NEAR(peak(mixed(m, 480)), 1.f, 1e-3);
    m.set_focused(false);
    mixed(m, 480);
    EXPECT_NEAR(peak(mixed(m, 480)), 0.5f, 1e-4);
    EXPECT_EQ(m.cursor(bound.voice).total, 1440u);
    m.remove(global.voice); m.remove(bound.voice);
}
TEST(Mixer, TooManyLoudSoundsStayInRangeAndAreCounted) {
    Mixer m;
    Sound a(std::vector<int16_t>(480, 32767)), b(std::vector<int16_t>(480, 32767));
    m.add(a.voice); m.add(b.voice);
    m.play(a.voice, false); m.play(b.voice, false);
    EXPECT_LE(peak(mixed(m, 480)), 1.f);
    EXPECT_EQ(m.statistics().clipped, 960u);
    m.remove(a.voice); m.remove(b.voice);
}

// ---- pitch and loops ----
TEST(Mixer, PitchIsExactForTheOddRatesOfTheGamesBanks) {
    // Compares with the ideal wave over two seconds: a drift of a hundredth of a source frame would show.
    struct Case { int rate; double hz; Quality quality; double error; };
    for (const Case& c : {Case{48106, 440, Quality::Sinc, 2e-4}, {46410, 440, Quality::Sinc, 2e-4}, {32000, 1000, Quality::Sinc, 2e-4}, {22050, 1000, Quality::Sinc, 2e-4},
                          {44100, 1000, Quality::Linear, 2e-3}, {32000, 440, Quality::Linear, 1e-3}, {200000, 440, Quality::Sinc, 2e-3}}) {
        Mixer m;
        m.set_quality(c.quality);
        Sound s(sine(c.hz, c.rate, c.rate * 2 + 100), c.rate);
        m.add(s.voice);
        m.play(s.voice, false);
        double worst = 0;
        for (int at = 0; at < 2 * Mixer::kRate;) {
            const int n = std::min(997, 2 * Mixer::kRate - at);
            const auto out = mixed(m, n);
            for (int i = 0; i < n; ++i, ++at) if (at > 50) worst = std::max(worst, std::abs(out[size_t(i) * 2] - 0.5 * std::sin(2 * std::numbers::pi * c.hz * at / Mixer::kRate)));
        }
        EXPECT_LT(worst, c.error) << c.rate;
        m.remove(s.voice);
    }
}
TEST(Mixer, SetRateChangesThePitchFromTheNextBlockOn) {
    Mixer m;
    m.set_quality(Quality::Sinc);
    Sound s(sine(500, 48000, 48000), 48000);
    m.add(s.voice);
    m.play(s.voice, true);
    mixed(m, 4800);
    m.set_rate(s.voice, 96000);
    const auto out = mixed(m, 4800);
    int rises = 0;
    for (size_t i = 2; i < out.size(); i += 2) rises += out[i - 2] < 0 && out[i] >= 0;
    EXPECT_NEAR(rises, 100, 1);                    // 1000 Hz for a tenth of a second
    EXPECT_EQ(m.cursor(s.voice).total, 4800u + 9600u);
    m.remove(s.voice);
}
TEST(Mixer, ALoopIsGaplessToTheSample) {
    Mixer m;
    std::vector<int16_t> ramp(777);
    for (size_t i = 0; i < ramp.size(); ++i) ramp[i] = int16_t(i * 40);
    Sound s(ramp);
    m.add(s.voice);
    m.play(s.voice, true);
    size_t at = 0;
    for (const int n : {1, 255, 256, 257, 1024, 3000, 5}) {
        const auto out = mixed(m, n);
        for (size_t i = 0; i < out.size(); i += 2, ++at) ASSERT_EQ(out[i], float(ramp[at % ramp.size()]) / 32768) << at;
    }
    EXPECT_EQ(m.cursor(s.voice).play, at % ramp.size());
    m.remove(s.voice);
}
TEST(Mixer, AResampledLoopHasNoSeam) {
    Mixer m;
    m.set_quality(Quality::Sinc);
    Sound s(sine(450, 22050, 2205), 22050);        // 45 whole periods
    m.add(s.voice);
    m.play(s.voice, true);
    double worst = 0;
    for (int at = 0; at < 48000;) {
        const auto out = mixed(m, 960);
        for (size_t i = 0; i < out.size(); i += 2, ++at) if (at > 50) worst = std::max(worst, std::abs(out[i] - 0.5 * std::sin(2 * std::numbers::pi * 450 * at / 48000.)));
    }
    EXPECT_LT(worst, 5e-4);
    m.remove(s.voice);
}
TEST(Mixer, AOneShotEndsAfterItsLastSampleAndRewinds) {
    Mixer m;
    Sound s(std::vector<int16_t>(100, 16384));
    m.add(s.voice);
    m.play(s.voice, false);
    const auto out = mixed(m, 480);
    EXPECT_NE(out[99 * 2], 0.f);
    EXPECT_EQ(out[100 * 2], 0.f);
    const Cursor c = m.cursor(s.voice);
    EXPECT_FALSE(c.playing);
    EXPECT_EQ(c.play, 0u);
    m.play(s.voice, false);
    EXPECT_NE(mixed(m, 10)[0], 0.f);
    m.remove(s.voice);
}
TEST(Mixer, LoopingCanBeTurnedOffAndOnWhilePlaying) {
    Mixer m;
    Sound s(std::vector<int16_t>(1000, 16384));
    m.add(s.voice);
    m.play(s.voice, true);
    mixed(m, 2500);
    m.play(s.voice, false);                        // finishes the third pass
    const auto out = mixed(m, 1000);
    EXPECT_NE(out[499 * 2], 0.f);
    EXPECT_EQ(out[500 * 2], 0.f);
    EXPECT_FALSE(m.cursor(s.voice).playing);
    m.remove(s.voice);
}
TEST(Mixer, StopKeepsThePositionAndFadesInsteadOfClicking) {
    Mixer m;
    Sound s(kLoud);
    m.add(s.voice);
    m.play(s.voice, true);
    mixed(m, 1000);
    EXPECT_TRUE(m.stop(s.voice));
    EXPECT_FALSE(m.stop(s.voice));
    EXPECT_EQ(m.cursor(s.voice).play, 1000u);
    const auto tail = mixed(m, 256);
    for (size_t i = 2; i < tail.size(); i += 2) ASSERT_LT(std::abs(tail[i] - tail[i - 2]), 0.01f);
    EXPECT_EQ(tail.back(), 0.f);
    EXPECT_EQ(m.cursor(s.voice).play, 1000u);
    m.play(s.voice, true);
    mixed(m, 10);
    EXPECT_EQ(m.cursor(s.voice).play, 1010u);
    m.remove(s.voice);
}
TEST(Mixer, SeekMovesAPlayingSound) {
    Mixer m;
    std::vector<int16_t> ramp(1000);
    for (size_t i = 0; i < ramp.size(); ++i) ramp[i] = int16_t(i * 30);
    Sound s(ramp);
    m.add(s.voice);
    m.play(s.voice, false);
    mixed(m, 100);
    m.seek(s.voice, 700);
    EXPECT_EQ(m.cursor(s.voice).play, 700u);
    EXPECT_FLOAT_EQ(mixed(m, 10)[0], 700 * 30 / 32768.f);
    EXPECT_EQ(m.cursor(s.voice).play, 710u);
    m.remove(s.voice);
}

// ---- cursors against a device clock ----
TEST(Mixer, CursorsMoveSmoothlyBetweenJitteryCallbacks) {
    Mixer m;
    g_now = 5'000 * kMs;
    m.set_time_source(&manual_now);
    const int rate = 44100;
    Sound s(std::vector<int16_t>(16384), rate);    // the 64 KiB stereo stream of the game has this many frames
    m.add(s.voice);
    m.play(s.voice, true);
    constexpr int period = 1024;
    std::minstd_rand random(1);
    const int64_t start = g_now;
    int64_t next = start, callback = 0;
    uint64_t before = 0;
    std::vector<float> out(period * 2);
    for (int64_t t = start; t < start + 20'000 * kMs; t += kMs / 2) {
        g_now = t;
        if (t >= next) { m.mix(out.data(), period); ++callback; next = start + frames_ns(callback * period) + int64_t(random() % 6'000'000) - 3 * kMs; }
        const Cursor c = m.cursor(s.voice);
        ASSERT_GE(c.total, before);
        if (t - start > 500 * kMs) {
            EXPECT_LE(c.total - before, uint64_t(rate / 1000)); // at most 1 ms at a time for 0.5 ms, never a jump of a block
            const double ideal = (double(t - start) / 1e9 - period / 2 / double(Mixer::kRate)) * rate;
            EXPECT_NEAR(double(c.total), ideal, rate * 0.004);
        }
        // Everything between play and write is taken; the rest belongs to the game.
        const uint32_t ahead = (c.write + s.voice.frames - c.play) % s.voice.frames;
        EXPECT_GT(ahead, 0u);
        EXPECT_LT(ahead, uint32_t(rate / 12));
        before = c.total;
    }
    m.remove(s.voice);
}
TEST(Mixer, TheCursorStandsStillUntilTheSoundIsAudibleAndWhenTheDeviceStalls) {
    Mixer m;
    g_now = 1000 * kMs;
    m.set_time_source(&manual_now);
    Sound s(kLoud);
    m.add(s.voice);
    mixed(m, 480);
    m.play(s.voice, true);
    g_now += 5 * kMs;
    EXPECT_TRUE(m.cursor(s.voice).playing);
    EXPECT_EQ(m.cursor(s.voice).play, 0u);
    g_now += 5 * kMs;
    mixed(m, 480);
    g_now += 5 * kMs;
    EXPECT_EQ(m.cursor(s.voice).play, 0u);         // the clock runs half a callback behind
    g_now += 5 * kMs;
    EXPECT_EQ(m.cursor(s.voice).play, 240u);
    g_now += 500 * kMs;
    EXPECT_EQ(m.cursor(s.voice).play, 480u);
    m.remove(s.voice);
}
TEST(Mixer, AOneShotCountsAsPlayingUntilTheDeviceHasPlayedIt) {
    Mixer m;
    g_now = 1000 * kMs;
    m.set_time_source(&manual_now);
    Sound s(std::vector<int16_t>(240, 1000));
    m.add(s.voice);
    m.play(s.voice, false);
    mixed(m, 480);
    g_now += 9 * kMs;
    EXPECT_TRUE(m.cursor(s.voice).playing);
    EXPECT_EQ(m.cursor(s.voice).play, 192u);
    g_now += 2 * kMs;
    EXPECT_FALSE(m.cursor(s.voice).playing);
    m.remove(s.voice);
}
TEST(Mixer, LateCallbacksCountAsUnderruns) {
    Mixer m;
    g_now = 1000 * kMs;
    m.set_time_source(&manual_now);
    for (int i = 0; i < 10; ++i) { mixed(m, 480); g_now += 10 * kMs; }
    EXPECT_EQ(m.statistics().underruns, 0u);
    g_now += 50 * kMs;
    mixed(m, 480);
    EXPECT_EQ(m.statistics().underruns, 1u);
}

// ---- notifications ----
TEST(Notifier, MarksFireOncePerPassInOrder) {
    Mixer m;
    Sound s(std::vector<int16_t>(1000));
    m.add(s.voice);
    std::vector<uint32_t> fired;
    {
        Notifier n(m, [&](uint32_t tag) { fired.push_back(tag); }); // under the notifier's lock
        const auto take = [&] { n.poll(); return std::exchange(fired, {}); };
        n.set(s.voice, {{500, 2}, {0, 1}, {kAtStop, 9}});
        m.play(s.voice, true);
        n.started(s.voice);
        EXPECT_TRUE(take().empty());
        mixed(m, 100);
        EXPECT_EQ(take(), (std::vector<uint32_t>{1}));
        mixed(m, 400);
        EXPECT_TRUE(take().empty());               // frame 500 is next, not played
        mixed(m, 1);
        EXPECT_EQ(take(), (std::vector<uint32_t>{2}));
        n.stop(s.voice);
        EXPECT_EQ(take(), (std::vector<uint32_t>{9}));
        m.play(s.voice, false);
        n.started(s.voice);
        mixed(m, 600);
        EXPECT_EQ(take(), (std::vector<uint32_t>{9})); // from 501 to the natural end
        m.play(s.voice, false);
        n.started(s.voice);
        mixed(m, 1200);
        EXPECT_EQ(take(), (std::vector<uint32_t>{1, 2, 9}));
        n.clear(s.voice);
        m.play(s.voice, false);
        mixed(m, 1200);
        EXPECT_TRUE(take().empty());
    }
    m.remove(s.voice);
}

// ---- formats ----
TEST(Resample, AllSampleFormatsMeanTheSame) {
    const float wanted[] = {0.5f, -0.25f};
    const auto check = [&](const Format& f, const auto& samples) {
        float out[1];
        for (int ch = 0; ch < 2; ++ch) { decode(f, reinterpret_cast<const uint8_t*>(&samples[0]), ch, 1, out); EXPECT_FLOAT_EQ(out[0], wanted[ch]) << f.bits; }
    };
    check({48000, 2, 8}, std::array<uint8_t, 2>{192, 96});
    check({48000, 2, 16}, std::array<int16_t, 2>{16384, -8192});
    check({48000, 2, 24}, std::array<uint8_t, 6>{0, 0, 0x40, 0, 0, 0xe0});
    check({48000, 2, 32}, std::array<int32_t, 2>{0x40000000, -0x20000000});
    check({48000, 2, 32, true}, std::array<float, 2>{0.5f, -0.25f});
}
TEST(Resample, FastPlaybackDoesNotAliasWithTheSincFilter) {
    // 30 kHz played at 96 kHz is above what 48 kHz output can hold and would come back at 18 kHz.
    for (const auto& [quality, most, least] : {std::tuple{Quality::Sinc, 0.03f, 0.f}, {Quality::Linear, 1.f, 0.1f}}) {
        Mixer m;
        m.set_quality(quality);
        Sound s(sine(30000, 96000, 96000), 96000);
        m.add(s.voice);
        m.play(s.voice, true);
        mixed(m, 480);
        const float p = peak(mixed(m, 4800));
        EXPECT_LE(p, most);
        EXPECT_GE(p, least);
        m.remove(s.voice);
    }
}
TEST(Mixer, MixingAllocatesNothing) {
    if (!kCanCount) GTEST_SKIP() << "allocations cannot be counted under AddressSanitizer";
    Mixer m;
    m.set_quality(Quality::Sinc);
    m.set_headphones(true);
    std::vector<std::unique_ptr<Sound>> sounds;
    for (int i = 0; i < 300; ++i) { // more than one block of slots
        sounds.push_back(std::make_unique<Sound>(sine(100 + i, 32000, 3000, 0.001), 32000));
        m.add(sounds.back()->voice);
        m.set_gain(sounds.back()->voice, {.spatial = i % 2 == 0, .direction = {1, 0, 0}});
        m.play(sounds.back()->voice, i % 3 == 0);
    }
    std::vector<float> out(1024 * 2);
    t_counting = true;
    for (int i = 0; i < 20; ++i) m.mix(out.data(), 1024);
    t_counting = false;
    EXPECT_EQ(t_allocations, 0);
    EXPECT_GT(peak(out), 0.f);
    for (auto& s : sounds) m.remove(s->voice);
}
