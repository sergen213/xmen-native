#pragma once
#include "formats/reader.h"

namespace xmn::formats {
struct ArchiveEntry {
    std::string name; // empty when the archive has no name table
    std::uint32_t id = 0;
    std::uint32_t offset = 0;
    std::uint32_t stored_size = 0;
    std::uint32_t size = 0;
};

// "ZDIR" archive (.zal).
struct Archive {
    bool compressed = false; // every entry is one LZO1X stream
    std::vector<ArchiveEntry> entries;
};
Result<Archive> read_archive(Bytes file);
Result<std::vector<std::uint8_t>> read_entry(Bytes file, const Archive&, const ArchiveEntry&);
} // namespace xmn::formats
