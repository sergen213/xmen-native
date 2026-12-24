#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

// Read-only parsers of the game's files. docs/formats.md describes the layouts.
namespace xmn::formats {
using Bytes = std::span<const std::uint8_t>;
template <class T> using Result = std::expected<T, std::string>;

template <class... A> std::unexpected<std::string> fail(std::format_string<A...> f, A&&... a) {
    return std::unexpected(std::format(f, std::forward<A>(a)...));
}

// The y axis of the game points down.
struct Vec3 {
    float x = 0, y = 0, z = 0;
};
struct Quat {
    float x = 0, y = 0, z = 0, w = 0;
};
struct Box {
    Vec3 min, max;
};

// Little-endian cursor. A read past the end returns zero and makes ok() false for good, so a parser can read a whole record and
// check once.
class Reader {
public:
    explicit Reader(Bytes data, std::size_t position = 0) : data_(data) { seek(position); }

    bool ok() const { return ok_; }
    std::size_t position() const { return position_; }
    std::size_t remaining() const { return data_.size() - position_; }

    void seek(std::size_t position) {
        if (position > data_.size()) {
            ok_ = false;
            position = data_.size();
        }
        position_ = position;
    }

    Bytes take(std::size_t count) {
        if (count > remaining()) {
            ok_ = false;
            position_ = data_.size();
            return {};
        }
        const Bytes result = data_.subspan(position_, count);
        position_ += count;
        return result;
    }
    void skip(std::size_t count) { take(count); }

    template <class T> T get() {
        static_assert(std::is_trivially_copyable_v<T> && !std::is_same_v<T, bool>);
        T value{};
        if (const Bytes raw = take(sizeof(T)); !raw.empty()) std::memcpy(&value, raw.data(), sizeof(T));
        return value;
    }
    std::uint8_t u8() { return get<std::uint8_t>(); }
    std::uint16_t u16() { return get<std::uint16_t>(); }
    std::uint32_t u32() { return get<std::uint32_t>(); }
    float f32() { return get<float>(); }

    // The size check comes before the allocation, so a wrong count cannot ask for more memory than the file has.
    template <class T> std::vector<T> array(std::size_t count) {
        static_assert(std::is_trivially_copyable_v<T>);
        if (count > remaining() / sizeof(T)) {
            ok_ = false;
            position_ = data_.size();
            return {};
        }
        std::vector<T> result(count);
        if (count) std::memcpy(result.data(), take(count * sizeof(T)).data(), count * sizeof(T));
        return result;
    }

    // A field of fixed size that holds text up to the first zero byte.
    std::string text(std::size_t size) { return cut(take(size)); }

    // Text at the cursor up to its zero byte; the end of the data without one is an error.
    std::string terminated() {
        const Bytes rest = data_.subspan(position_);
        const std::string result = cut(rest);
        skip(result.size() + 1);
        return result;
    }

private:
    static std::string cut(Bytes raw) {
        const void* end = raw.empty() ? nullptr : std::memchr(raw.data(), 0, raw.size());
        const std::size_t length = end ? static_cast<const std::uint8_t*>(end) - raw.data() : raw.size();
        return {reinterpret_cast<const char*>(raw.data()), length};
    }

    Bytes data_;
    std::size_t position_ = 0;
    bool ok_ = true;
};
} // namespace xmn::formats
