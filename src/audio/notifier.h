#pragma once
// Tells the owner when the play cursor of a voice has passed marked frames, as IDirectSoundNotify8 needs it.
// A thread of its own watches the cursors, so the audio callback stays free of system calls.
#include "audio/mixer.h"
#include <condition_variable>
#include <functional>
#include <map>
#include <mutex>
#include <thread>
#include <vector>

namespace xmn::audio {
struct Mark { uint32_t frame; uint32_t tag; };
constexpr uint32_t kAtStop = 0xffffffff;            // a mark for the end of playback, natural or not

class Notifier {
public:
    // `signal` runs on the watching thread or inside poll(), stopping() and clear(). It must not call back into the Notifier.
    Notifier(Mixer& m, std::function<void(uint32_t tag)> signal) : mixer_(m), signal_(std::move(signal)) {}
    ~Notifier();
    void set(Voice&, std::vector<Mark>);            // replaces the voice's marks; none removes it
    void clear(Voice& v) { set(v, {}); }
    void started(Voice&);                           // after Mixer::play() and seek()
    void stop(Voice&);                              // stops the voice and signals what is due
    void poll();
private:
    struct Watch { std::vector<Mark> marks; bool playing = false; uint32_t serial = 0; uint64_t seen = 0; };
    void check(Voice&, Watch&);
    void fire(const Watch&, uint32_t frames, uint64_t from, uint64_t to) const;
    void at_stop(const Watch&) const;
    void run(const std::stop_token&);
    Mixer& mixer_;
    const std::function<void(uint32_t)> signal_;
    std::mutex mutex_;
    std::condition_variable_any wake_;
    std::map<Voice*, Watch> watches_;
    std::jthread thread_;
};
} // namespace xmn::audio
