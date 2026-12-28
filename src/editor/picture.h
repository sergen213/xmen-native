#pragma once
// Pictures of the user: resizing and block compression; reading and writing files is in src/formats.
#include "formats/picture_file.h"

namespace xmn::editor {
using formats::Image;

using formats::read_picture, formats::read_png, formats::read_targa, formats::save_png;

Image half_size(const Image&);                                    // weighted by alpha; a side of 1 stays
Image resized(const Image&, std::uint32_t width, std::uint32_t height);
// The nearest powers of two, at most `limit`.
Image power_of_two(const Image&, std::uint32_t limit = 2048);

formats::Picture compress(const Image&, formats::PixelFormat);    // DXT1, DXT3 or DXT5
} // namespace xmn::editor
