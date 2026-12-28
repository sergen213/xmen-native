#include "formats/movie.h"
#include "formats/program_stream.h"

#include <algorithm>
#include <array>
#include <limits>

namespace xmn::formats {
Result<Movie> read_movie(Bytes file) {
    constexpr std::array<double, 9> rates = {0, 24000. / 1001, 24, 25, 30000. / 1001, 30, 50, 60000. / 1001, 60};
    constexpr std::uint32_t kSequenceStart = 0x1b3;
    Movie movie;
    PacketReader in(file);
    std::int64_t first_time = std::numeric_limits<std::int64_t>::max(), last_time = -1;
    for (;;) {
        const auto next = in.next();
        if (!next) return std::unexpected(next.error());
        if (!*next) break;
        const Packet& p = **next;
        if (p.is_video()) {
            movie.video_bytes += p.data.size();
            if (p.time >= 0) {
                first_time = std::min(first_time, p.time);
                last_time = std::max(last_time, p.time);
            }
            Reader data(p.data);
            if (movie.width || big32(data) != kSequenceStart) continue;
            const auto shape = big32(data);
            if (!data.ok()) return fail("the video header at {} ends early", p.position);
            movie.width = shape >> 20;
            movie.height = shape >> 8 & 0xfff;
            movie.frame_rate = (shape & 15) < rates.size() ? rates[shape & 15] : 0;
        } else if (p.is_sound()) {
            movie.audio_bytes += p.data.size();
            if (std::ranges::find(movie.audio, p.stream, &Movie::Audio::stream) != movie.audio.end()) continue;
            const AdxHeader h = read_adx_header(p.data).value_or(AdxHeader{});
            movie.audio.push_back({p.stream, h.channels, h.rate, h.samples});
        }
    }
    if (!movie.width) return fail("no MPEG-1 video header");
    if (last_time >= 0) movie.duration = static_cast<double>(last_time - first_time) / 90000 + (movie.frame_rate ? 1 / movie.frame_rate : 0);
    return movie;
}
} // namespace xmn::formats
