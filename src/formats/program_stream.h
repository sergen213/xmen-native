#pragma once
#include "formats/reader.h"

#include <array>
#include <optional>

namespace xmn::formats {
// MPEG and CRI store numbers with the high byte first.
std::uint16_t big16(Reader&);
std::uint32_t big32(Reader&);

// The packets of an MPEG-1 program stream, which is how a film (.sfd) holds its picture, its sounds and its texts.
struct Packet {
    enum Stream : std::uint32_t { Private2 = 0xbf, FirstSound = 0xc0, FirstVideo = 0xe0, EndOfVideo = 0xf0 };
    std::uint32_t stream = 0;
    std::size_t position = 0;                              // in the file
    std::int64_t time = -1;                                // in 1/90000 s; negative: none
    Bytes data;

    bool is_sound() const { return stream >= FirstSound && stream < FirstVideo; }
    bool is_video() const { return stream >= FirstVideo && stream < EndOfVideo; }
};
class PacketReader {
public:
    explicit PacketReader(Bytes file) : in_(file) {}
    Result<std::optional<Packet>> next();                  // nothing: the stream ends here
private:
    Reader in_;
    bool begun_ = false;
};

// Sound tracks of films: CRI ADX, blocks of 18 bytes with 32 samples of 4 bits, for each channel in turn. Other kinds give an error.
struct AdxHeader {
    std::uint32_t channels = 0, rate = 0, samples = 0;     // samples of each channel
    std::uint32_t data = 0;                                // where the blocks begin
    std::uint32_t cutoff = 0;                              // Hz; decides the prediction
    std::uint8_t encoding = 0, block = 0, bits = 0, flags = 0;
};
std::optional<AdxHeader> read_adx_header(Bytes);           // nothing: no ADX, or not all of the header
class AdxDecoder {
public:
    static constexpr std::uint32_t kBlock = 18, kSamples = 32, kMostChannels = 2;
    Result<bool> feed(Bytes);                              // the next part of the track, cut anywhere; false: not yet anything to play
    const AdxHeader& header() const { return header_; }
    std::vector<std::int16_t>& samples() { return samples_; } // interleaved, that nobody has taken yet
    const std::vector<std::int16_t>& samples() const { return samples_; }
    bool finished() const { return header_.samples && decoded_ >= header_.samples; }
private:
    AdxHeader header_;
    std::vector<std::uint8_t> stream_;
    std::vector<std::int16_t> samples_;
    std::array<std::array<std::int32_t, 2>, kMostChannels> last_{};
    std::array<std::int32_t, 2> factors_{};
    std::uint32_t decoded_ = 0;
};

struct Subtitle {
    double from = 0, until = 0;                            // seconds
    std::string text;                                      // Latin-1, with a line feed where a line ends
};
// The texts of one channel, from the data of all private packets. Films have four: English, French, Spanish, Italian.
std::vector<Subtitle> read_subtitles(Bytes tags, std::uint32_t channel);
} // namespace xmn::formats
