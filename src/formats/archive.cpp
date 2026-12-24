#include "formats/archive.h"

#include "formats/chunk.h"
#include "formats/lzo.h"

namespace xmn::formats {
Result<Archive> read_archive(Bytes file) {
    const auto container = open_container(file, tag("ZDIR"));
    if (!container) return std::unexpected(container.error());
    const auto directory = split_chunks(container->body);
    if (!directory) return std::unexpected(directory.error());
    const auto table = [&](std::uint32_t name) {
        const Chunk* chunk = directory->find(name);
        return Reader(chunk ? chunk->data : Bytes{});
    };

    Reader header = table(tag("DIDF"));
    const auto count = header.u32();
    const auto flags = header.u32();
    Archive archive;
    archive.compressed = flags & 1;
    const auto ids = table(tag("GRID")).array<std::uint32_t>(count);
    const auto sizes = table(tag("DLEN")).array<std::uint32_t>(count);
    const auto offsets = table(tag("OFST")).array<std::uint32_t>(count);
    const auto stored = archive.compressed ? table(tag("CLEN")).array<std::uint32_t>(count) : sizes;
    if (!header.ok() || ids.size() != count || sizes.size() != count || offsets.size() != count || stored.size() != count)
        return fail("ZDIR: a table is shorter than {} entries", count);

    const bool named = flags & 2 && directory->find(tag("NAME"));
    Reader names = table(tag("NAME"));
    archive.entries.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        // The top four bits are flags that the reader does not need: 6 in most files, 5 in some compressed ones.
        ArchiveEntry entry{named ? names.terminated() : std::string{}, ids[i], offsets[i], stored[i] & 0x0fffffff, sizes[i] & 0x0fffffff};
        if (entry.offset > file.size() || entry.stored_size > file.size() - entry.offset)
            return fail("ZDIR: entry {} ({}) leaves the file", i, entry.name);
        archive.entries.push_back(std::move(entry));
    }
    if (!names.ok()) return fail("ZDIR: the name table ends early");
    return archive;
}

Result<std::vector<std::uint8_t>> read_entry(Bytes file, const Archive& archive, const ArchiveEntry& entry) {
    const Bytes stored = file.subspan(entry.offset, entry.stored_size);
    if (archive.compressed) return lzo_decompress(stored, entry.size);
    return std::vector(stored.begin(), stored.end());
}
} // namespace xmn::formats
