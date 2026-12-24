#pragma once
#include "formats/chunk.h"

#include <algorithm>
#include <array>
#include <bit>
#include <string_view>

// Builds small resource files in memory. No byte of them comes from the game.
namespace xmn::test {
using formats::Bytes;
using Data = std::vector<std::uint8_t>;

class Builder {
public:
    Builder() { data_.reserve(256); }             // also keeps GCC from seeing a copy to nowhere
    template <class T> Builder& put(T value) {
        const auto raw = std::bit_cast<std::array<std::uint8_t, sizeof(T)>>(value);
        data_.insert(data_.end(), raw.begin(), raw.end());
        return *this;
    }
    Builder& u8(std::uint8_t v) { return put(v); }
    Builder& u16(std::uint16_t v) { return put(v); }
    Builder& u32(std::uint32_t v) { return put(v); }
    Builder& f32(float v) { return put(v); }
    Builder& floats(std::initializer_list<float> list) {
        for (const float v : list) f32(v);
        return *this;
    }
    Builder& zeros(std::size_t count) {
        data_.resize(data_.size() + count);
        return *this;
    }
    // Text in a field of fixed size.
    Builder& text(std::string_view value, std::size_t size) {
        data_.insert(data_.end(), value.begin(), value.end());
        return zeros(size - value.size());
    }
    Builder& bytes(Bytes value) {
        data_.insert(data_.end(), value.begin(), value.end());
        return *this;
    }
    Builder& chunk(const char (&name)[5], Bytes content) { return u32(formats::tag(name)).u32(static_cast<std::uint32_t>(content.size())).bytes(content); }
    void patch(std::size_t at, std::uint32_t value) { std::ranges::copy(std::bit_cast<std::array<std::uint8_t, 4>>(value), data_.begin() + static_cast<std::ptrdiff_t>(at)); }

    std::size_t size() const { return data_.size(); }
    operator Data() const { return data_; }
    operator Bytes() const { return data_; }

private:
    Data data_;
};

inline std::uint32_t id(std::string_view name) { return formats::name_hash(name); }
inline Data chunk(const char (&name)[5], Bytes content) { return Builder().chunk(name, content); }

// A valid LZO1X stream of literals only; the content needs at least 4 bytes.
inline Data lzo_store(Bytes content) {
    Builder out;
    if (content.size() <= 18) {
        out.u8(static_cast<std::uint8_t>(content.size() - 3));
    } else {
        out.u8(0);
        std::size_t rest = content.size() - 18;
        for (; rest > 255; rest -= 255) out.u8(0);
        out.u8(static_cast<std::uint8_t>(rest));
    }
    return out.bytes(content).u8(0x11).u16(0);
}
// The content as a compressed chunk.
inline Data packed(Bytes content) {
    return chunk("ZLZO", Builder().u32(static_cast<std::uint32_t>(content.size())).bytes(lzo_store(content)));
}
} // namespace xmn::test
