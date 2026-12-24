// The mixer with real threads. Meant to run under ThreadSanitizer as well.
#include "audio/notifier.h"
#include "tone.h"
#include <SDL3/SDL.h>
#include <atomic>
#include <chrono>
#include <gtest/gtest.h>
#include <thread>

using namespace xmn::audio;
using namespace std::chrono_literals;
namespace {
template <class F> bool within(std::chrono::milliseconds limit, F ready) {
    for (const auto end = std::chrono::steady_clock::now() + limit; std::chrono::steady_clock::now() < end; std::this_thread::sleep_for(1ms)) if (ready()) return true;
    return ready();
}
} // namespace

// The game's music thread: wakes every 10 ms and refills what the play cursor has left behind.
TEST(Threads, AStreamFedBehindThePlayCursorPlaysWithoutAGap) {
    Mixer m;
    constexpr uint32_t frames = 16384;
    Sound s(std::vector<int16_t>(frames), 48000, Group::Music);
    int16_t* const pcm = s.pcm.data();
    uint32_t written = 0;                           // the stream counts 1, 2, 3, ... in steps of 1/32768
    const auto fill = [&](uint32_t at, uint32_t n) { for (uint32_t i = 0; i < n; ++i) pcm[(at + i) % frames] = int16_t(++written % 30000 + 1); m.data_written(); };
    fill(0, frames);
    m.add(s.voice);
    std::vector<float> heard;
    heard.reserve(48000);
    std::atomic<bool> done = false;
    m.set_time_source([]() -> int64_t { return std::chrono::steady_clock::now().time_since_epoch().count(); });
    m.play(s.voice, true);
    std::thread device([&] {
        std::vector<float> out(512 * 2);
        for (auto next = std::chrono::steady_clock::now(); !done; std::this_thread::sleep_until(next)) {
            m.mix(out.data(), 512);
            for (size_t i = 0; i < 512; ++i) heard.push_back(out[i * 2]);
            next += 10667us;
        }
    });
    uint32_t last = 0;
    for (int i = 0; i < 60; ++i) {
        std::this_thread::sleep_for(10ms);
        const uint32_t play = m.cursor(s.voice).play, n = (play + frames - last) % frames;
        fill(last, n);
        last = play;
    }
    done = true;
    device.join();
    m.remove(s.voice);
    ASSERT_GT(heard.size(), frames);
    for (size_t i = 0; i < heard.size(); ++i) ASSERT_EQ(heard[i], float(int16_t((i + 1) % 30000 + 1)) / 32768) << i;
}
TEST(Threads, ControlRemovalAndSwitchingRaceTheCallbackSafely) {
    Mixer m;
    m.open_silent();
    std::atomic<uint32_t> signals = 0;
    {
        Notifier n(m, [&](uint32_t) { ++signals; });
        std::vector<std::thread> threads;
        for (int t = 0; t < 3; ++t) threads.emplace_back([&, t] {
            for (int i = 0; i < 40; ++i) {
                auto s = std::make_unique<Sound>(sine(440, 32000, 640), 32000);
                m.add(s->voice);
                n.set(s->voice, {{100, 1}, {kAtStop, 2}});
                m.set_gain(s->voice, {.volume = 0.1f, .spatial = t == 0, .direction = {0, 0, 1}});
                m.play(s->voice, i % 2);
                n.started(s->voice);
                for (int k = 0; k < 10; ++k) { m.set_rate(s->voice, 20000 + k * 1000); m.cursor(s->voice); m.seek(s->voice, uint32_t(k)); std::this_thread::sleep_for(1ms); }
                n.stop(s->voice);
                n.clear(s->voice);
                m.remove(s->voice);
            }
        });
        for (int i = 0; i < 40; ++i) { m.set_headphones(i % 2); m.set_quality(i % 3 ? Quality::Sinc : Quality::Linear); m.set_volumes({.effects = i}); m.set_focused(i % 4); m.statistics(); std::this_thread::sleep_for(10ms); }
        for (auto& t : threads) t.join();
    }
    EXPECT_GE(signals.load(), 100u);
    m.close();
}
TEST(Threads, NotificationsArriveInTimeWithoutPolling) {
    Mixer m;
    m.open_silent();
    Sound s(std::vector<int16_t>(9600));            // 200 ms
    m.add(s.voice);
    std::atomic<bool> half = false, end = false, early = false;
    Notifier n(m, [&](uint32_t tag) {
        const Cursor c = m.cursor(s.voice);
        if (tag == 1 && c.playing && c.total < 4800) early = true;
        (tag == 1 ? half : end) = true;
    });
    n.set(s.voice, {{4800, 1}, {kAtStop, 2}});
    m.play(s.voice, false);
    n.started(s.voice);
    EXPECT_TRUE(within(2s, [&] { return half.load(); }));
    EXPECT_TRUE(within(2s, [&] { return end.load(); }));
    EXPECT_FALSE(early);
    n.clear(s.voice);
    m.remove(s.voice);
}
TEST(Threads, OpeningPausingAndSwitchingDevices) {
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    Mixer m;
    std::string error;
    ASSERT_TRUE(m.open("", error)) << error;
    Sound s(sine(440, 44100, 44100), 44100);
    m.add(s.voice);
    m.play(s.voice, true);
    ASSERT_TRUE(within(3s, [&] { return m.cursor(s.voice).total > 4410; }));
    EXPECT_EQ(m.statistics().driver, "dummy");
    m.set_paused(true);
    std::this_thread::sleep_for(150ms);             // the last block runs out
    const uint64_t paused = m.cursor(s.voice).total;
    std::this_thread::sleep_for(50ms);
    EXPECT_EQ(m.cursor(s.voice).total, paused);
    m.set_paused(false);
    ASSERT_TRUE(within(3s, [&] { return m.cursor(s.voice).total > paused + 2000; }));
    const uint64_t before = m.cursor(s.voice).total;
    ASSERT_TRUE(m.open("a device that is not there", error, 6)) << error; // falls back to the default one
    EXPECT_EQ(m.statistics().channels, 6);
    EXPECT_GE(m.cursor(s.voice).total, before);
    ASSERT_TRUE(within(3s, [&] { return m.cursor(s.voice).total > before + 4410; }));
    m.open_silent();
    const uint64_t silent = m.cursor(s.voice).total;
    ASSERT_TRUE(within(3s, [&] { return m.cursor(s.voice).total > silent + 4410; }));
    m.remove(s.voice);
}
