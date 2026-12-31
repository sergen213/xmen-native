#pragma once
#include "formats/reader.h"

namespace xmn::formats {
// LZO1X. Fills the whole output or fails; returns how many input bytes were used.
Result<std::size_t> lzo_decompress(Bytes input, std::span<std::uint8_t> output);

// For a stream of which only the room is known, not the size: returns how many bytes came out.
Result<std::size_t> lzo_unpack(Bytes input, std::span<std::uint8_t> room);

// As above for a size that comes from a file: refuses one that this input cannot produce.
Result<std::vector<std::uint8_t>> lzo_decompress(Bytes input, std::size_t output_size);
} // namespace xmn::formats
