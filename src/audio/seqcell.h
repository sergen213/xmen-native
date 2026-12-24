#pragma once
// One value, one writer at a time, any number of readers, no locks. A reader sees a whole value or knows that it does not.
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <thread>
#include <type_traits>

namespace xmn::audio {
template <class T> class SeqCell {
    static_assert(std::is_trivially_copyable_v<T> && alignof(T) <= 8);
    using Words = std::array<uint64_t, (sizeof(T) + 7) / 8>;
public:
    SeqCell() { store(T{}); }
    void store(const T& value) {
        Words w{};
        std::memcpy(w.data(), &value, sizeof(T));
        const uint32_t s = sequence_.load(std::memory_order_relaxed);
        sequence_.store(s + 1, std::memory_order_relaxed);
        // Release on every word keeps the odd sequence visible to whoever sees a new word.
        for (size_t i = 0; i < w.size(); ++i) words_[i].store(w[i], std::memory_order_release);
        sequence_.store(s + 2, std::memory_order_release);
    }
    // False when a writer was active; `version` changes with every store.
    bool try_load(T& value, uint32_t* version = nullptr) const {
        const uint32_t before = sequence_.load(std::memory_order_acquire);
        if (before & 1) return false;
        Words w;
        for (size_t i = 0; i < w.size(); ++i) w[i] = words_[i].load(std::memory_order_acquire);
        if (sequence_.load(std::memory_order_relaxed) != before) return false;
        std::memcpy(static_cast<void*>(&value), w.data(), sizeof(T));
        if (version) *version = before;
        return true;
    }
    T load() const {
        T v;
        for (int tries = 0; !try_load(v);) if (++tries > 64) std::this_thread::yield(); // the writer was preempted halfway
        return v;
    }
    uint32_t version() const { return sequence_.load(std::memory_order_acquire); }
private:
    std::atomic<uint32_t> sequence_{0};
    std::array<std::atomic<uint64_t>, std::tuple_size_v<Words>> words_{};
};
} // namespace xmn::audio
