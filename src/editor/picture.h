#pragma once
// Pictures of the user: reading PNG and TGA, resizing, block compression, writing PNG files.
#include "formats/image.h"

#include <filesystem>

namespace xmn::editor {
using formats::Image;

formats::Result<Image> read_png(formats::Bytes);
formats::Result<Image> read_targa(formats::Bytes); // true colour or grey, plain or run-length encoded
formats::Result<Image> read_picture(const std::filesystem::path&);
std::string save_png(const Image&, const std::filesystem::path&); // empty, or the error

Image half_size(const Image&);                                    // weighted by alpha; a side of 1 stays
Image resized(const Image&, std::uint32_t width, std::uint32_t height);
// The nearest powers of two, at most `limit`.
Image power_of_two(const Image&, std::uint32_t limit = 2048);

formats::Picture compress(const Image&, formats::PixelFormat);    // DXT1, DXT3 or DXT5
} // namespace xmn::editor
