#include "formats/movie.h"

#include <algorithm>
#include <array>
#include <bit>
#include <limits>

namespace xmn::formats {
namespace {
// MPEG and ADX store numbers with the high byte first.
std::uint32_t big16(Reader& in) { return std::byteswap(in.u16()); }
std::uint32_t big32(Reader& in) { return std::byteswap(in.u32()); }

// Reads the header of an MPEG-1 packet up to its data; returns the time stamp in 1/90000 s, or a negative number.
std::int64_t skip_packet_header(Reader& in) {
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

Result<Movie> read_movie(Bytes file) {
    constexpr std::array<double, 9> rates = {0, 24000. / 1001, 24, 25, 30000. / 1001, 30, 50, 60000. / 1001, 60};
    Movie movie;
    Reader in(file);
    std::int64_t first_time = std::numeric_limits<std::int64_t>::max(), last_time = -1;
    if (big32(in) != 0x1ba) return fail("not an MPEG program stream");
    in.seek(0);
    while (in.remaining() >= 4) {
        const auto position = in.position();
        const auto code = big32(in);
        if (code == 0x1b9) break; // end; zeros can follow
        if (code == 0x1ba) {
            in.skip(8);
            continue;
        }
        if (code < 0x1bb || code > 0x1ff) return fail("no packet at {}", position);
        Reader packet(in.take(big16(in)));
        if (!in.ok()) return fail("the packet at {} leaves the file", position);
        const auto stream = code & 0xff;
        const bool video = stream >= 0xe0 && stream < 0xf0, audio = stream >= 0xc0 && stream < 0xe0;
        if (!video && !audio) continue;
        const auto time = skip_packet_header(packet);
        const auto size = packet.remaining();
        (video ? movie.video_bytes : movie.audio_bytes) += size;
        if (video) {
            if (time >= 0) {
                first_time = std::min(first_time, time);
                last_time = std::max(last_time, time);
            }
            if (movie.width == 0 && big32(packet) == 0x1b3) {
                const auto shape = big32(packet);
                if (!packet.ok()) return fail("the video header at {} ends early", position);
                movie.width = shape >> 20;
                movie.height = shape >> 8 & 0xfff;
                movie.frame_rate = (shape & 15) < rates.size() ? rates[shape & 15] : 0;
            }
        } else if (std::ranges::find(movie.audio, stream, &Movie::Audio::stream) == movie.audio.end()) {
            Movie::Audio sound{stream, 0, 0, 0};
            if (big16(packet) == 0x8000) { // ADX
                packet.skip(5);
                sound.channels = packet.u8();
                sound.rate = big32(packet);
                sound.samples = big32(packet);
            }
            movie.audio.push_back(sound);
        }
    }
    if (!movie.width) return fail("no MPEG-1 video header");
    if (last_time >= 0) movie.duration = static_cast<double>(last_time - first_time) / 90000 + (movie.frame_rate ? 1 / movie.frame_rate : 0);
    return movie;
}
} // namespace xmn::formats
