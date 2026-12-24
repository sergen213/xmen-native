#pragma once
#include "formats/reader.h"

namespace xmn::formats {
// CRI Sofdec (.sfd): an MPEG-1 program stream with MPEG-1 video and ADX sound. This reads the headers, not the pictures.
struct Movie {
    struct Audio {
        std::uint32_t stream = 0, channels = 0, rate = 0, samples = 0;
    };
    std::uint32_t width = 0, height = 0;
    double frame_rate = 0;
    double duration = 0; // of the video, from its time stamps
    std::vector<Audio> audio;
    std::uint64_t video_bytes = 0, audio_bytes = 0;
};
Result<Movie> read_movie(Bytes file);
} // namespace xmn::formats
