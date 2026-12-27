#pragma once
#include "formats/reader.h"

#include <array>
#include <memory>

namespace xmn::formats {
// MPEG-1 video (ISO/IEC 11172-2) as the films use it: pictures of the types I, P and B, vectors in half points. Pictures that hold
// only the mean of each block (type D) and vectors in whole points do not occur; they give an error, like damaged data.
struct VideoPicture {
    struct Plane {
        std::vector<std::uint8_t> points;
        std::uint32_t width = 0, height = 0;               // whole macroblocks; also the length of a row
    };
    std::uint32_t width = 0, height = 0;                   // that are shown
    std::array<Plane, 3> planes;                           // brightness, blue and red difference; the last two have half the size
};
class MpegVideo {
public:
    MpegVideo();
    ~MpegVideo();
    MpegVideo(MpegVideo&&) noexcept;
    MpegVideo& operator=(MpegVideo&&) noexcept;

    void feed(Bytes);                                      // the next part of the stream, cut anywhere
    void finish();                                         // no more follows
    // The next picture in the order in which they are shown. nullptr: needs more of the stream, or has nothing left after finish().
    // Valid until the next call.
    Result<const VideoPicture*> next();
    double rate() const;                                   // pictures a second; 0 before the first picture

private:
    struct Decoder;
    std::unique_ptr<Decoder> decoder_;
};

// As blue, green, red and 255, in the shape width x height. Each colour difference stands for four points, without mixing, as in the
// original; its formula was measured there: ITU-R BT.601, sums in 1/64, cut.
void paint(const VideoPicture&, std::uint8_t* to, std::size_t row);
} // namespace xmn::formats
