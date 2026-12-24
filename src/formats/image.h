#pragma once
#include "formats/reader.h"

namespace xmn::formats {
struct Image {
    std::uint32_t width = 0, height = 0;
    std::vector<std::uint8_t> rgba; // 4 bytes a pixel, top row first
};

enum class PixelFormat { Dxt1, Dxt3, Dxt5, Rgba8, Bgra8, Bgr8, Palette8, Bump8, Bump8888 };
std::string_view format_name(PixelFormat);

// One picture as the file stores it: rows from top to bottom, colours with alpha in palette when the format uses one.
struct Picture {
    PixelFormat format = PixelFormat::Rgba8;
    std::uint32_t width = 0, height = 0;
    std::vector<std::uint8_t> pixels;
    std::vector<std::uint32_t> palette; // blue in the low byte, alpha in the high byte
};
std::size_t picture_size(PixelFormat, std::uint32_t width, std::uint32_t height); // in bytes
Result<Image> decode(const Picture&);

// Windows bitmap without compression, 4 to 32 bits. keep_alpha takes the fourth byte of the palette as alpha (.zmp).
Result<Picture> read_bmp(Bytes file, bool keep_alpha);
Result<Picture> read_tga(Bytes file);
// Loading screens (.raw): 512 pixels wide, three bytes a pixel, no header.
Result<Picture> read_raw_screen(Bytes file);

struct XprTexture {
    std::vector<Picture> levels; // largest first
};
// "XPR0", the texture container of the Xbox, which the PC game still reads.
Result<std::vector<XprTexture>> read_xpr(Bytes file);
} // namespace xmn::formats
