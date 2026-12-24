#include "audio/notifier.h"
#include <algorithm>
#include <chrono>

namespace xmn::audio {
Notifier::~Notifier() { if (thread_.joinable()) { thread_.request_stop(); wake_.notify_all(); thread_.join(); } }

void Notifier::set(Voice& v, std::vector<Mark> marks) {
    std::lock_guard l(mutex_);
    if (marks.empty()) { watches_.erase(&v); return; }
    std::ranges::stable_sort(marks, {}, &Mark::frame);
    const Cursor c = mixer_.cursor(v);
    watches_[&v] = {std::move(marks), c.playing, c.serial, c.total};
    if (!thread_.joinable()) thread_ = std::jthread([this](const std::stop_token& s) { run(s); });
    wake_.notify_all();
}
void Notifier::started(Voice& v) {
    std::lock_guard l(mutex_);
    const auto i = watches_.find(&v);
    if (i == watches_.end()) return;
    check(v, i->second);
    wake_.notify_all();
}
void Notifier::stop(Voice& v) {
    std::lock_guard l(mutex_);
    const auto i = watches_.find(&v);
    if (i == watches_.end()) { mixer_.stop(v); return; }
    check(v, i->second);
    if (mixer_.stop(v)) at_stop(i->second);
    const Cursor c = mixer_.cursor(v);
    i->second = {std::move(i->second.marks), c.playing, c.serial, c.total};
}
void Notifier::poll() {
    std::lock_guard l(mutex_);
    for (auto& [voice, watch] : watches_) check(*voice, watch);
}
void Notifier::check(Voice& v, Watch& w) {
    const Cursor c = mixer_.cursor(v);
    if (w.playing && c.serial == w.serial) {
        if (c.playing) { fire(w, v.frames, w.seen, c.total); w.seen = c.total; return; }
        fire(w, v.frames, w.seen, (w.seen / v.frames + 1) * v.frames); // ran to its end
        at_stop(w);
    }
    if (c.playing && !(w.playing && c.serial == w.serial)) w.seen = c.total;
    w.playing = c.playing;
    w.serial = c.serial;
}
void Notifier::fire(const Watch& w, uint32_t frames, uint64_t from, uint64_t to) const {
    for (uint64_t lap = from / frames * frames; lap < to; lap += frames)
        for (const Mark& m : w.marks) if (m.frame != kAtStop && lap + m.frame >= from && lap + m.frame < to) signal_(m.tag);
}
void Notifier::at_stop(const Watch& w) const { for (const Mark& m : w.marks) if (m.frame == kAtStop) signal_(m.tag); }
void Notifier::run(const std::stop_token& stop) {
    std::unique_lock l(mutex_);
    while (!stop.stop_requested()) {
        bool playing = false;
        for (auto& [voice, watch] : watches_) { check(*voice, watch); playing |= watch.playing; }
        if (playing) wake_.wait_for(l, stop, std::chrono::milliseconds(2), [] { return false; });
        else wake_.wait(l, stop, [&] { return std::ranges::any_of(watches_, [&](auto& w) { return mixer_.cursor(*w.first).playing; }); });
    }
}
} // namespace xmn::audio
