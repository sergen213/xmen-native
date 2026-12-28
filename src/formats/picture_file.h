#pragma once
// Picture files that players and the front end use: PNG and TGA.
#include "formats/image.h"

#include <filesystem>

namespace xmn::formats {
Result<Image> read_png(Bytes);
Result<Image> read_targa(Bytes); // true colour or grey, plain or run-length encoded
Result<Image> read_picture(const std::filesystem::path&);
std::string save_png(const Image&, const std::filesystem::path&); // empty, or the error
} // namespace xmn::formats
