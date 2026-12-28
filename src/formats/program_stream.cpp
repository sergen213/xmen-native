#include "formats/program_stream.h"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <numbers>

namespace xmn::formats {
std::uint16_t big16(Reader& in) { return std::byteswap(in.u16()); }
std::uint32_t big32(Reader& in) { return std::byteswap(in.u32()); }

namespace {
// Reads the header of a packet up to its data; returns the time stamp, or a negative number.
std::int64_t read_time(Reader& in) {
    auto first = in.u8();
    while (first == 0xff && in.ok()) first = in.u8();
    if ((first & 0xc0) == 0x40) {
        in.skip(1);
        first = in.u8();
    }
    if ((first & 0xe0) != 0x20) return -1;
    const std::int64_t high = big16(in), low = big16(in);
    if (first & 0x10) in.skip(5);
    return std::int64_t{first >> 1 & 7} << 30 | high >> 1 << 15 | low >> 1;
}
} // namespace

Result<std::optional<Packet>> PacketReader::next() {
    enum Code : std::uint32_t { End = 0x1b9, Pack = 0x1ba, FirstPacket = 0x1bb, LastPacket = 0x1ff };
    while (in_.remaining() >= 4) {
        Packet p;
        p.position = in_.position();
        const auto code = big32(in_);
        if (!begun_ && code != Pack) return fail("not an MPEG program stream");
        begun_ = true;
        if (code == End) break;                            // zeros can follow
        if (code == Pack) {
            in_.skip(8);
            continue;
        }
        if (code < FirstPacket || code > LastPacket) return fail("no packet at {}", p.position);
        Reader data(in_.take(big16(in_)));
        if (!in_.ok()) return fail("the packet at {} leaves the file", p.position);
        p.stream = code & 0xff;
        if (p.is_sound() || p.is_video()) p.time = read_time(data);
        p.data = data.take(data.remaining());
        return p;
    }
    if (!begun_) return fail("not an MPEG program stream");
    return std::nullopt;
}

// ---- sound --------------------------------------------------------------------------------------------------------------------------------
std::optional<AdxHeader> read_adx_header(Bytes data) {
    constexpr std::uint16_t kMark = 0x8000;
    Reader in(data);
    AdxHeader h;
    if (big16(in) != kMark) return std::nullopt;
    h.data = big16(in) + 4u;
    h.encoding = in.u8();
    h.block = in.u8();
    h.bits = in.u8();
    h.channels = in.u8();
    h.rate = big32(in);
    h.samples = big32(in);
    h.cutoff = big16(in);
    in.skip(1);                                            // version
    h.flags = in.u8();
    return in.ok() ? std::optional(h) : std::nullopt;
}
Result<bool> AdxDecoder::feed(Bytes data) {
    constexpr std::uint8_t kUsualEncoding = 3;
    stream_.insert(stream_.end(), data.begin(), data.end());
    std::size_t at = 0;
    if (!header_.samples) {
        const auto h = read_adx_header(stream_);
        if (!h) {
            if (stream_.size() < 20) return false;
            return fail("a sound track is not ADX");
        }
        if (h->encoding != kUsualEncoding || h->block != kBlock || h->bits != 4 || h->flags || !h->channels || h->channels > kMostChannels || !h->rate || !h->samples)
            return fail("a sound track is ADX of another kind");
        if (stream_.size() < h->data) return false;
        header_ = *h;
        at = header_.data;
        // Second-order prediction from the frequency below which the encoder has taken everything away.
        const double z = std::cos(2 * std::numbers::pi * header_.cutoff / header_.rate), a = std::numbers::sqrt2 - z, b = std::numbers::sqrt2 - 1;
        const double c = (a - std::sqrt((a + b) * (a - b))) / b;
        factors_ = {std::int32_t(c * 8192), std::int32_t(c * c * -4096)}; // cut, as in the library of the original
    }
    const std::size_t group = std::size_t{kBlock} * header_.channels;
    for (; stream_.size() - at >= group && !finished(); at += group) {
        const std::uint32_t count = std::min(kSamples, header_.samples - decoded_);
        const std::size_t first = samples_.size();
        samples_.resize(first + std::size_t{count} * header_.channels);
        for (std::uint32_t channel = 0; channel < header_.channels; ++channel) {
            const std::uint8_t* const block = &stream_[at + std::size_t{channel} * kBlock];
            const std::int32_t scale = (block[0] << 8 | block[1]) + 1;
            auto& [last, before] = last_[channel];
            for (std::uint32_t i = 0; i < count; ++i) {
                const std::int32_t pair = block[2 + i / 2], four = i & 1 ? pair & 15 : pair >> 4;
                const std::int32_t value = (four ^ 8) - 8; // signed
                const std::int32_t now = std::clamp(value * scale + ((factors_[0] * last + factors_[1] * before) >> 12), -32768, 32767);
                before = last;
                last = now;
                samples_[first + std::size_t{i} * header_.channels + channel] = std::int16_t(now);
            }
        }
        decoded_ += count;
    }
    if (finished()) stream_.clear();
    else stream_.erase(stream_.begin(), stream_.begin() + std::ptrdiff_t(at));
    return !samples_.empty();
}

// ---- texts --------------------------------------------------------------------------------------------------------------------------------
namespace {
// A tag: a name of 8 characters, the number of bytes in 7 hexadecimal digits, a zero, then the bytes. Tags can hold tags.
struct Tag {
    std::string_view name;
    Bytes data;
};
constexpr std::size_t kTagHeader = 16;
std::string_view text_of(Bytes data) {
    const std::string_view all(reinterpret_cast<const char*>(data.data()), data.size());
    return all.substr(0, all.find('\0'));
}
std::optional<Tag> take_tag(Bytes& from) {
    if (from.size() < kTagHeader) return std::nullopt;
    const std::string_view digits = text_of(from.subspan(8, 7));
    std::size_t size = 0;
    if (const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), size, 16); error != std::errc{} || end != digits.data() + digits.size()) return std::nullopt;
    if (size > from.size() - kTagHeader) return std::nullopt;
    const Tag tag{text_of(from.first(8)), from.subspan(kTagHeader, size)};
    from = from.subspan(kTagHeader + size);
    return tag;
}
std::uint32_t number_of(Bytes data) {
    const std::string_view text = text_of(data);
    std::uint32_t value = 0;
    std::from_chars(text.data(), text.data() + text.size(), value);
    return value;
}
} // namespace
std::vector<Subtitle> read_subtitles(Bytes tags, std::uint32_t channel) {
    constexpr std::string_view kBegin = "CRITAGS";
    std::vector<Subtitle> found;
    const auto begin = std::ranges::search(tags, kBegin, [](std::uint8_t a, char b) { return char(a) == b; }).begin();
    tags = tags.subspan(std::size_t(begin - tags.begin())); // other data of the encoder comes first
    std::uint32_t now = ~0u, unit = 1000;
    const auto read = [&](auto&& self, Bytes data) -> void {
        while (const auto tag = take_tag(data)) {
            if (tag->name == kBegin || tag->name == "CHDAT" || tag->name == "USRINFS") self(self, tag->data);
            else if (tag->name == "CHNO") now = number_of(tag->data);
            else if (tag->name == "TUNIT") unit = std::max(number_of(tag->data), 1u);
            else if (tag->name == "TIMEDAT" && now == channel) {
                Subtitle s;
                double seconds = 0;
                Bytes inside = tag->data;
                while (const auto part = take_tag(inside)) {
                    if (part->name == "INTIME") s.from = double(number_of(part->data)) / unit;
                    else if (part->name == "DURTIME") seconds = double(number_of(part->data)) / unit;
                    else if (part->name == "CONTENT") s.text = text_of(part->data);
                }
                s.until = s.from + seconds;
                found.push_back(std::move(s));
            }
        }
    };
    read(read, tags);
    return found;
}
} // namespace xmn::formats
