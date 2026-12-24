#pragma once
// Mixes looping or one-shot PCM voices whose sample memory belongs to the caller and may be rewritten while playing,
// which is what DirectSound streaming buffers need.
//
// Threads: any thread may control voices; the audio callback only reads snapshots (SeqCell) and never locks, waits or
// allocates. In return remove() waits for a running callback, which takes well under a millisecond.
#include "audio/resample.h"
#include "audio/seqcell.h"
#include "audio/spatial.h"
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct SDL_AudioStream;
union SDL_Event;

namespace xmn::audio {
enum class Group : uint32_t { Effects, Music, Speech, Movie };
constexpr size_t kGroups = 4;
struct Volumes { int master = 100, music = 100, effects = 100, speech = 100, movie = 100; }; // percent

constexpr int kMinRate = 100, kMaxRate = 200000;    // DSBFREQUENCY_MIN and _MAX

// All in source frames. `play` is what the device plays now, interpolated between callbacks. The mixer reads nothing between
// `write` and `play` before the next callback has moved `write`.
struct Cursor {
    uint32_t play = 0, write = 0;
    bool playing = false, looping = false;
    uint64_t total = 0;                             // `play` without wrapping at the end of a loop
    uint32_t serial = 0;                            // changes with every start, stop and seek
};

class Voice {
public:
    // `data` must stay valid until Mixer::remove() returns.
    Voice(const void* data, uint32_t bytes, const Format& f, Group group = Group::Effects, bool needs_focus = false)
        : format(f), data(static_cast<const uint8_t*>(data)), frames(bytes / uint32_t(f.frame_bytes())), group(group), needs_focus(needs_focus) {}
    Voice(const Voice&) = delete;
    const Format format;
    const uint8_t* const data;
    const uint32_t frames;
    const Group group;
    const bool needs_focus;                         // silent, but still running, while the application is in the background
private:
    friend class Mixer;
    struct Control { uint64_t step = 0; uint32_t serial = 0, start = 0; bool playing = false, looping = false; Gain gain; };
    struct Segment { uint64_t clock = 0, frame = 0, step = 0; uint32_t fraction = 0, frames = 0; }; // output frames `clock` and on
    static constexpr uint32_t kSegments = 4;
    struct State { uint32_t serial = 0, count = 0; uint64_t end_clock = 0; bool ended = false; Segment segments[kSegments]; };

    std::mutex mutex_;                              // guards wanted_; never taken by the callback
    Control wanted_;
    std::atomic<std::atomic<Voice*>*> slot_{nullptr};
    SeqCell<Control> control_;
    SeqCell<State> state_;

    // Everything below belongs to the callback.
    uint32_t version_ = ~0u;
    Control control_now_;
    State state_now_;
    uint64_t frame_ = 0, first_ = 0;
    uint32_t fraction_ = 0;
    bool active_ = false, fading_ = false, fresh_ = false;
    int outputs_ = 0;                               // layout matrix_ was made for
    Matrix matrix_{}, reached_{};
    Binaural binaural_;
};

struct Statistics {
    std::string driver, device;                     // empty without a device
    int rate = 0, channels = 0;
    uint64_t callbacks = 0, frames = 0;
    uint64_t underruns = 0;                         // callbacks that came later than the device can have had data for
    uint64_t clipped = 0;                           // samples beyond full scale
    uint32_t voices = 0;                            // sounding in the last callback
    uint32_t callback_frames = 0;
    float load = 0, peak_load = 0;                  // mixing time relative to the time it fills; average and worst
};

class Mixer {
public:
    static constexpr int kRate = kOutputRate;
    Mixer();
    ~Mixer();

    // ---- output ----
    // Opens a device by name (empty: the system default, followed when it changes). channels: 2, 6, 8, or 0 for the device's own.
    // Called again, it moves the running sound to the new device.
    bool open(const std::string& device, std::string& error, int channels = 0);
    void open_silent();                             // no device: keeps time with the system clock, so that streams go on
    void close();
    void set_paused(bool);                          // sound and cursors stop
    // Without open(): mixes `frames` on the calling thread and hands them to the sink, if any. Cursors move by exactly that much.
    void render(int frames);
    void set_sink(std::function<void(const float* interleaved, int frames, int channels)> f) { sink_ = std::move(f); }
    static std::vector<std::string> devices();

    // ---- settings, from any thread ----
    void set_volumes(const Volumes&);
    void set_quality(Quality q) { quality_ = q; }
    void set_headphones(bool on) { headphones_ = on; } // binaural 3D sound on two channels
    void set_focused(bool on) { focused_ = on; }
    void set_channels(int channels);                // for render(); open() chooses its own

    // ---- voices, from any thread ----
    void add(Voice&);
    void remove(Voice&);                            // afterwards the voice and its data are never touched again
    void play(Voice&, bool looping);                // while playing: only changes the looping
    bool stop(Voice&);                              // keeps the position; true when it was playing
    void seek(Voice&, uint32_t frame);
    void set_rate(Voice&, double hz);               // clamped to kMinRate and kMaxRate
    void set_gain(Voice&, const Gain&);
    Cursor cursor(Voice&);
    void data_written() { written_.fetch_add(1, std::memory_order_release); } // after changing sample memory

    uint64_t mixed_frames() const { return mixed_.load(std::memory_order_acquire); }
    uint64_t clock();                               // output frames the device has played; never goes back
    Statistics statistics();

    void mix(float* interleaved, int frames);       // the callback; one thread at a time
    void set_time_source(int64_t (*ns)());          // tests: cursors interpolate with this clock
private:
    static constexpr int kBlock = 256;              // frames mixed at once, and the length of a gain ramp
    static constexpr int kFade = 64;                // a stopped sound fades out instead of clicking
    static constexpr int kBuffer = 4096;            // most frames of one mix() from a device
    static constexpr int kScratch = kBlock * kMaxRate / kRate + kTaps + 8;
    struct Slots { std::atomic<Voice*> voices[256]{}; std::atomic<Slots*> next{nullptr}; };
    struct ClockPoint { uint64_t frame = 0; int64_t time = 0; uint32_t frames = 0; bool interpolate = false; };
    struct Block { int outputs; bool headphones; Quality quality; float volume[kGroups]; bool focused; uint64_t clock; };

    static void feed(void* self, SDL_AudioStream*, int additional, int total);
    static bool device_event(void* self, SDL_Event*);
    bool open_stream(std::string& error);           // device_mutex_ held, like the next three
    void close_stream();
    void start_silent();
    void device_changed();
    bool mix_voice(Voice&, const Block&, float* out, int frames);
    void fetch(const Voice&, int channel, int64_t frame, int count, float* out) const;
    void issue(Voice& v) { v.control_.store(v.wanted_); } // v.mutex_ held

    // The callback's memory.
    std::vector<float> buffer_, scratch_;
    std::unique_ptr<std::array<std::array<float, kBlock>, kMaxChannels>> resampled_;
    int64_t last_time_ = 0;

    // Shared without locks.
    Slots slots_;
    std::atomic<uint32_t> epoch_{0};                // odd while mixing
    std::atomic<uint32_t> written_{0};
    std::atomic<uint64_t> mixed_{0}, clock_seen_{0};
    SeqCell<ClockPoint> clock_;
    std::atomic<int64_t (*)()> time_;
    std::atomic<bool> interpolate_{false}, restarted_{true}; // restarted_: a gap before this callback is no underrun
    std::atomic<float> volume_[kGroups];
    std::atomic<Quality> quality_{Quality::Linear};
    std::atomic<bool> headphones_{false}, focused_{true};
    std::atomic<int> outputs_{2};
    std::atomic<uint64_t> callbacks_{0}, underruns_{0}, clipped_{0};
    std::atomic<uint32_t> sounding_{0}, callback_frames_{0};
    std::atomic<float> load_{0}, peak_load_{0};

    std::mutex slots_mutex_;                        // add() and remove()
    std::mutex device_mutex_;                       // everything below; never taken by the callback
    SDL_AudioStream* stream_ = nullptr;
    std::string wanted_device_, device_;            // device_: the one in use, empty for the default
    int wanted_channels_ = 0;
    bool initialized_ = false, paused_ = false;
    std::atomic<bool> silent_paused_{false};
    std::jthread silent_;
    std::function<void(const float*, int, int)> sink_;
};
} // namespace xmn::audio
