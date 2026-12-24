#include "audio/mixer.h"
#include "core/log.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>
#include <xmmintrin.h>

namespace xmn::audio {
namespace {
constexpr uint64_t kOne = uint64_t(1) << 32;
int64_t steady_ns() { return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
uint64_t step_of(double hz) { return uint64_t(std::llround(std::clamp(hz, double(kMinRate), double(kMaxRate)) / Mixer::kRate * double(kOne))); }
constexpr int64_t ns_of(int64_t frames) { return frames * 1'000'000'000 / Mixer::kRate; }
} // namespace

Mixer::Mixer() : buffer_(size_t(kBuffer) * kMaxChannels), scratch_(size_t(kScratch)), resampled_(std::make_unique<std::array<std::array<float, kBlock>, kMaxChannels>>()), time_(&steady_ns) {
    prepare_resampler();
    for (auto& v : volume_) v = 1.f;
}
Mixer::~Mixer() {
    close();
    for (Slots* s = slots_.next; s;) delete std::exchange(s, s->next.load());
}

// ---- output -----------------------------------------------------------------------------------------------------
std::vector<std::string> Mixer::devices() {
    std::vector<std::string> names;
    int n = 0;
    if (SDL_AudioDeviceID* ids = SDL_GetAudioPlaybackDevices(&n)) {
        for (int i = 0; i < n; ++i) if (const char* name = SDL_GetAudioDeviceName(ids[i])) names.emplace_back(name);
        SDL_free(ids);
    }
    return names;
}

bool Mixer::open(const std::string& device, std::string& error, int channels) {
    std::lock_guard l(device_mutex_);
    if (!initialized_) {
        if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) { error = SDL_GetError(); return false; }
        SDL_AddEventWatch(&Mixer::device_event, this);
        initialized_ = true;
    }
    wanted_device_ = device;
    wanted_channels_ = channels;
    return open_stream(error);
}

bool Mixer::open_stream(std::string& error) {
    SDL_AudioDeviceID id = SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK; // SDL follows the default device when it changes
    int n = 0;
    if (!wanted_device_.empty()) {
        if (SDL_AudioDeviceID* ids = SDL_GetAudioPlaybackDevices(&n)) {
            for (int i = 0; i < n; ++i) if (const char* name = SDL_GetAudioDeviceName(ids[i]); name && wanted_device_ == name) id = ids[i];
            SDL_free(ids);
        }
        if (id == SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK) log::warn(log::Cat::Audio, "the sound device \"{}\" is not there, using the default one", wanted_device_);
    }
    int outputs = wanted_channels_;
    if (!outputs) {
        SDL_AudioSpec own{};
        outputs = SDL_GetAudioDeviceFormat(id, &own, nullptr) ? own.channels : 2;
    }
    outputs = outputs >= 8 ? 8 : outputs >= 6 ? 6 : 2;
    close_stream();                                // waits for a running callback, so the two never mix at once
    outputs_ = outputs;
    interpolate_ = restarted_ = true;
    const SDL_AudioSpec spec{SDL_AUDIO_F32, outputs, kRate};
    stream_ = SDL_OpenAudioDeviceStream(id, &spec, &Mixer::feed, this);
    if (!stream_ && id != SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK) stream_ = SDL_OpenAudioDeviceStream(id = SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, &Mixer::feed, this);
    if (!stream_) { error = SDL_GetError(); interpolate_ = false; return false; }
    device_ = id == SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK ? std::string() : wanted_device_;
    if (!paused_) SDL_ResumeAudioStreamDevice(stream_);
    log::info(log::Cat::Audio, "playing through {} ({}), {} channels", SDL_GetCurrentAudioDriver(), device_.empty() ? "default device" : device_, outputs);
    return true;
}
void Mixer::close_stream() {
    if (stream_) SDL_DestroyAudioStream(stream_);
    stream_ = nullptr;
    if (silent_.joinable()) { silent_.request_stop(); silent_.join(); }
}
void Mixer::open_silent() { std::lock_guard l(device_mutex_); start_silent(); }
void Mixer::start_silent() {
    close_stream();
    interpolate_ = true;
    silent_paused_ = paused_;
    silent_ = std::jthread([this](const std::stop_token& stop) {
        constexpr int frames = kRate / 100;
        auto next = std::chrono::steady_clock::now();
        while (!stop.stop_requested()) {
            if (silent_paused_) next = std::chrono::steady_clock::now();
            else mix(buffer_.data(), frames);
            next += std::chrono::milliseconds(10);
            std::this_thread::sleep_until(next);
        }
    });
}
void Mixer::close() {
    bool watching = false;
    {
        std::lock_guard l(device_mutex_);
        close_stream();
        interpolate_ = false;
        watching = std::exchange(initialized_, false);
    }
    // Outside the lock: SDL waits for a running device_event(), which takes it.
    if (watching) { SDL_RemoveEventWatch(&Mixer::device_event, this); SDL_QuitSubSystem(SDL_INIT_AUDIO); }
}
void Mixer::set_paused(bool p) {
    std::lock_guard l(device_mutex_);
    paused_ = p;
    silent_paused_ = p;
    if (!p) restarted_ = true;
    if (stream_) { if (p) SDL_PauseAudioStreamDevice(stream_); else SDL_ResumeAudioStreamDevice(stream_); }
}
bool Mixer::device_event(void* self, SDL_Event* e) {
    if ((e->type == SDL_EVENT_AUDIO_DEVICE_REMOVED || e->type == SDL_EVENT_AUDIO_DEVICE_ADDED || e->type == SDL_EVENT_AUDIO_DEVICE_FORMAT_CHANGED) && !e->adevice.recording)
        static_cast<Mixer*>(self)->device_changed();
    return true;
}
void Mixer::device_changed() {
    std::lock_guard l(device_mutex_);
    if (!initialized_) return;
    bool there = false;                            // the chosen device
    if (!wanted_device_.empty()) for (const auto& name : devices()) there |= name == wanted_device_;
    SDL_AudioSpec own{};
    int outputs = outputs_;
    if (!wanted_channels_ && device_.empty() && SDL_GetAudioDeviceFormat(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &own, nullptr)) outputs = own.channels >= 8 ? 8 : own.channels >= 6 ? 6 : 2;
    if (stream_ && there == !device_.empty() && outputs == outputs_) return;
    std::string error;
    if (open_stream(error)) return;
    log::warn(log::Cat::Audio, "no sound device is left: {}", error);
    start_silent();
}
void Mixer::feed(void* self, SDL_AudioStream* stream, int additional, int) {
    auto& m = *static_cast<Mixer*>(self);
    const int bytes = m.outputs_.load(std::memory_order_relaxed) * int(sizeof(float));
    for (int left = (additional + bytes - 1) / bytes; left > 0;) {
        const int n = std::min(left, int(kBuffer));
        m.mix(m.buffer_.data(), n);
        SDL_PutAudioStreamData(stream, m.buffer_.data(), n * bytes);
        left -= n;
    }
}
void Mixer::set_channels(int c) { outputs_ = c >= 8 ? 8 : c >= 6 ? 6 : 2; }
void Mixer::render(int frames) {
    while (frames > 0) {
        const int n = std::min(frames, int(kBlock));
        mix(buffer_.data(), n);
        if (sink_) sink_(buffer_.data(), n, outputs_);
        frames -= n;
    }
}
void Mixer::set_volumes(const Volumes& v) {
    const auto part = [&](int percent) { return float(std::clamp(v.master, 0, 100)) * float(std::clamp(percent, 0, 100)) / 10000.f; };
    volume_[size_t(Group::Effects)] = part(v.effects);
    volume_[size_t(Group::Music)] = part(v.music);
    volume_[size_t(Group::Speech)] = part(v.speech);
    volume_[size_t(Group::Movie)] = part(v.movie);
}
void Mixer::set_time_source(int64_t (*ns)()) { time_ = ns; interpolate_ = true; }

// ---- control ------------------------------------------------------------------------------------------------------
void Mixer::add(Voice& v) {
    { std::lock_guard l(v.mutex_); if (!v.wanted_.step) v.wanted_.step = step_of(v.format.rate); issue(v); }
    std::lock_guard l(slots_mutex_);
    for (Slots* s = &slots_;; s = s->next) {
        for (auto& slot : s->voices) if (!slot.load(std::memory_order_relaxed)) { v.slot_ = &slot; slot.store(&v); return; }
        if (!s->next) s->next = new Slots;
    }
}
void Mixer::remove(Voice& v) {
    {
        std::lock_guard l(slots_mutex_);
        std::atomic<Voice*>* slot = v.slot_.exchange(nullptr);
        if (!slot) return;
        slot->store(nullptr);
    }
    // Sequentially consistent with mix(): either it sees the empty slot or we see that it is running.
    const uint32_t e = epoch_.load();
    while (e & 1 && epoch_.load(std::memory_order_acquire) == e) std::this_thread::sleep_for(std::chrono::microseconds(20));
}
void Mixer::play(Voice& v, bool looping) {
    const bool playing = cursor(v).playing;        // a sound that just ended starts again
    std::lock_guard l(v.mutex_);
    v.wanted_.looping = looping;
    if (!playing || !v.wanted_.playing) { v.wanted_.playing = true; ++v.wanted_.serial; }
    else if (const auto s = v.state_.load(); looping && s.serial == v.wanted_.serial && s.ended) { v.wanted_.start = 0; ++v.wanted_.serial; }
    issue(v);
}
bool Mixer::stop(Voice& v) {
    const Cursor c = cursor(v);
    std::lock_guard l(v.mutex_);
    if (!v.wanted_.playing) return false;
    v.wanted_.playing = false;
    v.wanted_.start = c.play;
    ++v.wanted_.serial;
    issue(v);
    return true;
}
void Mixer::seek(Voice& v, uint32_t frame) {
    std::lock_guard l(v.mutex_);
    v.wanted_.start = v.frames ? frame % v.frames : 0;
    ++v.wanted_.serial;
    issue(v);
}
void Mixer::set_rate(Voice& v, double hz) { std::lock_guard l(v.mutex_); v.wanted_.step = step_of(hz); issue(v); }
void Mixer::set_gain(Voice& v, const Gain& g) { std::lock_guard l(v.mutex_); v.wanted_.gain = g; issue(v); }

uint64_t Mixer::clock() {
    const ClockPoint p = clock_.load();
    uint64_t at = p.frame + p.frames;
    if (p.interpolate) {
        // Half a callback behind: the device holds more than that, and a callback that comes late does not stop the clock.
        const int64_t passed = (time_.load(std::memory_order_relaxed)() - p.time) * kRate / 1'000'000'000 - p.frames / 2;
        at = uint64_t(std::max<int64_t>(0, int64_t(p.frame) + std::min<int64_t>(passed, p.frames)));
    }
    uint64_t seen = clock_seen_.load(std::memory_order_acquire);
    while (at > seen && !clock_seen_.compare_exchange_weak(seen, at)) {}
    return std::max(at, seen);
}

Cursor Mixer::cursor(Voice& v) {
    std::lock_guard l(v.mutex_);
    auto& w = v.wanted_;
    Cursor c;
    c.looping = w.looping;
    const auto rest = [&] { c.serial = w.serial; c.playing = w.playing; c.play = c.write = w.start; c.total = w.start; return c; };
    if (!w.playing) return rest();
    if (!v.frames) { w.playing = false; w.start = 0; return rest(); }
    const uint64_t now = clock();                  // before the state: the callback publishes them the other way round
    const Voice::State s = v.state_.load();
    if (s.serial != w.serial || !s.count) {        // the callback has not begun with it yet
        rest();
        c.write = uint32_t((w.start + ((callback_frames_.load(std::memory_order_relaxed) * w.step) >> 32) + kAfter + 1) % v.frames);
        return c;
    }
    if (s.ended) {
        if (w.looping) { w.start = 0; ++w.serial; issue(v); return rest(); } // looping came just too late
        if (now >= s.end_clock) { w.playing = false; w.start = 0; return rest(); }
    }
    const uint32_t oldest = s.count > Voice::kSegments ? s.count - Voice::kSegments : 0;
    const auto at = [](const Voice::Segment& g, uint64_t frames) { return g.frame + ((g.fraction + std::min<uint64_t>(frames, g.frames) * g.step) >> 32); };
    c.total = s.segments[oldest % Voice::kSegments].frame;
    for (uint32_t i = s.count; i-- > oldest;) {
        const auto& g = s.segments[i % Voice::kSegments];
        if (g.clock <= now) { c.total = at(g, now - g.clock); break; }
    }
    const auto& last = s.segments[(s.count - 1) % Voice::kSegments];
    const uint64_t ahead = at(last, last.frames) + ((callback_frames_.load(std::memory_order_relaxed) * last.step) >> 32) + kAfter + 1 - c.total;
    c.serial = w.serial;
    c.playing = true;
    c.play = uint32_t(c.total % v.frames);
    c.write = uint32_t((c.play + std::min<uint64_t>(ahead, v.frames - 1)) % v.frames);
    return c;
}

Statistics Mixer::statistics() {
    Statistics s;
    {
        std::lock_guard l(device_mutex_);
        if (stream_) { s.driver = SDL_GetCurrentAudioDriver(); s.device = device_.empty() ? "default" : device_; }
    }
    s.rate = kRate; s.channels = outputs_;
    s.callbacks = callbacks_; s.frames = mixed_; s.underruns = underruns_; s.clipped = clipped_;
    s.voices = sounding_; s.callback_frames = callback_frames_; s.load = load_; s.peak_load = peak_load_;
    return s;
}

// ---- the callback --------------------------------------------------------------------------------------------------
void Mixer::mix(float* out, int frames) {
    const unsigned saved = _mm_getcsr();
    _mm_setcsr(saved | 0x8040);                    // flush denormals: the filters of silent voices would crawl
    const int64_t now = time_.load(std::memory_order_relaxed)();
    epoch_.fetch_add(1);
    (void)written_.load(std::memory_order_acquire); // pairs with data_written()

    Block b;
    b.outputs = outputs_.load(std::memory_order_relaxed);
    b.headphones = headphones_.load(std::memory_order_relaxed) && b.outputs == 2;
    b.quality = quality_.load(std::memory_order_relaxed);
    b.focused = focused_.load(std::memory_order_relaxed);
    b.clock = mixed_.load(std::memory_order_relaxed);
    for (size_t g = 0; g < kGroups; ++g) b.volume[g] = volume_[g].load(std::memory_order_relaxed);

    const int samples = frames * b.outputs;
    std::fill_n(out, samples, 0.f);
    uint32_t sounding = 0;
    for (Slots* s = &slots_; s; s = s->next.load(std::memory_order_acquire))
        for (auto& slot : s->voices) if (Voice* v = slot.load()) sounding += mix_voice(*v, b, out, frames);
    uint64_t clipped = 0;
    for (int i = 0; i < samples; ++i) {
        if (std::abs(out[i]) <= 1.f) continue;
        ++clipped;
        out[i] = out[i] > 0 ? 1.f : out[i] < 0 ? -1.f : 0.f; // 0: not a number, from broken float samples
    }

    // The clock follows the device's average pace; single callbacks come early or late by some milliseconds.
    ClockPoint p = clock_.load();
    const bool interpolate = interpolate_.load(std::memory_order_relaxed);
    const int64_t due = p.time + ns_of(p.frames), late = now - due;
    const bool steady = p.interpolate && interpolate && std::abs(late) < 100'000'000;
    if (!restarted_.exchange(false, std::memory_order_relaxed) && p.interpolate && interpolate && now - last_time_ > 2 * ns_of(std::max<int64_t>(p.frames, frames)) + 5'000'000) underruns_.fetch_add(1, std::memory_order_relaxed);
    last_time_ = now;
    clock_.store({b.clock, steady ? due + late / 10 : now, uint32_t(frames), interpolate});
    mixed_.store(b.clock + uint64_t(frames), std::memory_order_release);
    epoch_.fetch_add(1, std::memory_order_release);

    clipped_.fetch_add(clipped, std::memory_order_relaxed);
    callbacks_.fetch_add(1, std::memory_order_relaxed);
    sounding_.store(sounding, std::memory_order_relaxed);
    callback_frames_.store(uint32_t(frames), std::memory_order_relaxed);
    const float load = float(double(time_.load(std::memory_order_relaxed)() - now) / double(ns_of(frames) + 1));
    load_.store(load_.load(std::memory_order_relaxed) * 0.95f + load * 0.05f, std::memory_order_relaxed);
    if (load > peak_load_.load(std::memory_order_relaxed)) peak_load_.store(load, std::memory_order_relaxed);
    _mm_setcsr(saved);
}

// Source frames by unwrapped number: silence before the start and after the end, the loop's other side in between.
void Mixer::fetch(const Voice& v, int channel, int64_t frame, int count, float* out) const {
    const int64_t end = v.control_now_.looping ? INT64_MAX : int64_t((v.frame_ / v.frames + 1) * v.frames);
    while (count > 0) {
        int n;
        if (frame < int64_t(v.first_)) { n = int(std::min<int64_t>(count, int64_t(v.first_) - frame)); std::fill_n(out, n, 0.f); }
        else if (frame >= end) { n = count; std::fill_n(out, n, 0.f); }
        else {
            const uint32_t at = uint32_t(uint64_t(frame) % v.frames);
            n = int(std::min<uint32_t>(uint32_t(count), v.frames - at));
            decode(v.format, v.data + size_t(at) * size_t(v.format.frame_bytes()), channel, n, out);
        }
        frame += n; out += n; count -= n;
    }
}

bool Mixer::mix_voice(Voice& v, const Block& b, float* out, int frames) {
    if (v.control_.version() != v.version_) {
        Voice::Control c;
        // Written this very moment: the old values serve for one more block.
        for (int attempt = 0; attempt < 4; ++attempt) {
            if (!v.control_.try_load(c, &v.version_)) continue;
            if (c.serial != v.control_now_.serial) {
                if (c.playing) {
                    v.frame_ = v.first_ = c.start; v.fraction_ = 0;
                    v.active_ = v.frames > 0; v.fresh_ = true; v.fading_ = false;
                    v.binaural_.reset();
                    v.state_now_ = {};
                    v.state_now_.serial = c.serial;
                } else v.fading_ = v.active_;
            }
            v.control_now_ = c;
            v.outputs_ = 0;
            break;
        }
    }
    if (!v.active_) return false;
    const Voice::Control& c = v.control_now_;
    if (v.outputs_ != b.outputs) { speaker_matrix(c.gain, v.format, b.outputs, v.matrix_); v.outputs_ = b.outputs; }
    const float level = v.needs_focus && !b.focused ? 0.f : b.volume[size_t(v.group)];
    const size_t channels = size_t(std::min(v.format.channels, kMaxChannels)), outputs = size_t(b.outputs);
    const bool binaural = b.headphones && c.gain.spatial;
    Voice::Segment played{b.clock, v.frame_, c.step, v.fraction_, 0};
    bool ended = false;
    const bool stopping = v.fading_;

    for (int done = 0; done < frames && v.active_;) {
        int n = std::min(frames - done, int(kBlock));
        if (!c.looping) {
            const uint64_t left = ((v.frame_ / v.frames + 1) * v.frames - v.frame_) * kOne - v.fraction_;
            const uint64_t outs = (left + c.step - 1) / c.step;
            if (outs <= uint64_t(n)) { n = int(outs); ended = true; }
        }
        if (stopping && n > kFade) n = kFade;

        const int count = int((v.fraction_ + uint64_t(n - 1) * c.step) >> 32) + 1 + kBefore + kAfter;
        for (size_t s = 0; s < channels; ++s) {
            fetch(v, int(s), int64_t(v.frame_) - kBefore, count, scratch_.data());
            resample(b.quality, scratch_.data() + kBefore, v.fraction_, c.step, (*resampled_)[s].data(), n);
        }
        if (binaural) {
            float* mono = (*resampled_)[0].data();
            for (size_t s = 1; s < channels; ++s) for (int i = 0; i < n; ++i) mono[i] += (*resampled_)[s][size_t(i)];
            v.binaural_.add(mono, c.gain.direction, stopping ? 0.f : c.gain.volume * level / float(channels), out + size_t(done) * outputs, n);
        }
        for (size_t o = 0; o < outputs; ++o) for (size_t s = 0; s < channels; ++s) {
            const float target = stopping ? 0.f : v.matrix_[o][s] * level;
            float g = v.fresh_ ? target : v.reached_[o][s];
            const float slope = (target - g) / float(n);
            v.reached_[o][s] = target;
            if (binaural || (g == 0.f && target == 0.f)) continue;
            const float* in = (*resampled_)[s].data();
            float* to = out + size_t(done) * outputs + o;
            for (int i = 0; i < n; ++i, to += outputs) { g += slope; *to += in[i] * g; }
        }
        v.fresh_ = false;
        const uint64_t moved = v.fraction_ + uint64_t(n) * c.step;
        v.frame_ += moved >> 32;
        v.fraction_ = uint32_t(moved);
        done += n;
        played.frames = uint32_t(done);
        if (ended || stopping) v.active_ = v.fading_ = false;
    }
    if (!stopping) {
        auto& s = v.state_now_;
        s.segments[s.count++ % Voice::kSegments] = played;
        if (ended) { s.ended = true; s.end_clock = b.clock + played.frames; }
        v.state_.store(s);
    }
    return true;
}
} // namespace xmn::audio
