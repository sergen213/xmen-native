#pragma once
#include "formats/reader.h"

#include <memory>

namespace xmn::formats {
// Chunk names in the order of their bytes in the file.
constexpr std::uint32_t tag(const char (&name)[5]) {
    std::uint32_t value = 0;
    for (int i = 0; i < 4; ++i) value |= std::uint32_t{static_cast<unsigned char>(name[i])} << 8 * i;
    return value;
}
std::string tag_name(std::uint32_t tag);

// The hash by which the engine finds everything (0x407690): 28-bit PJW of the upper-case name.
std::uint32_t name_hash(std::string_view name);

struct Chunk {
    std::uint32_t tag = 0;
    Bytes data;
};

// Chunks refer to the bytes given to split_chunks, or to decompressed copies that live as long as this list.
struct ChunkList {
    std::vector<Chunk> chunks;
    std::vector<std::unique_ptr<std::vector<std::uint8_t>>> storage;

    const Chunk* find(std::uint32_t tag) const;
};

// Reads neighbouring chunks (name, size, data). The content of a compressed "ZLZO" chunk takes the place of the chunk.
Result<ChunkList> split_chunks(Bytes data);

struct Container {
    Bytes body;
    std::size_t slack = 0; // bytes after the end; the tools wrote new files over longer old ones
};
// The outer chunk of a file, for example "FORM".
Result<Container> open_container(Bytes file, std::uint32_t tag);
} // namespace xmn::formats
