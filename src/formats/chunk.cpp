#include "formats/chunk.h"

#include "formats/lzo.h"

#include <algorithm>

namespace xmn::formats {
std::string tag_name(std::uint32_t tag) {
    std::string name;
    for (int i = 0; i < 4; ++i) {
        const char c = static_cast<char>(tag >> 8 * i);
        if (c < 32 || c > 126) return std::format("0x{:08x}", tag);
        name += c;
    }
    return name;
}

std::uint32_t name_hash(std::string_view name) {
    std::uint32_t hash = 0;
    for (const char c : name) {
        hash = (hash << 4) + static_cast<unsigned char>(c >= 'a' && c <= 'z' ? c - 32 : c);
        const std::uint32_t high = hash & 0xf0000000;
        hash = (hash ^ high >> 24) & ~high;
    }
    return hash;
}

const Chunk* ChunkList::find(std::uint32_t wanted) const {
    const auto it = std::ranges::find(chunks, wanted, &Chunk::tag);
    return it == chunks.end() ? nullptr : &*it;
}

Result<ChunkList> split_chunks(Bytes data) {
    ChunkList list;
    Reader reader(data);
    while (reader.remaining()) {
        const std::size_t start = reader.position();
        const auto name = reader.u32();
        const auto size = reader.u32();
        const Bytes body = reader.take(size);
        if (!reader.ok()) return fail("chunk {} at {} with {} bytes leaves its parent of {}", tag_name(name), start, size, data.size());
        if (name != tag("ZLZO")) {
            list.chunks.push_back({name, body});
            continue;
        }
        Reader packed(body);
        const auto full_size = packed.u32();
        auto unpacked = lzo_decompress(packed.take(packed.remaining()), full_size);
        if (!unpacked) return fail("compressed chunk at {}: {}", start, unpacked.error());
        auto& owned = *list.storage.emplace_back(std::make_unique<std::vector<std::uint8_t>>(std::move(*unpacked)));
        Reader inner(owned);
        while (inner.remaining()) {
            const auto inner_name = inner.u32();
            const Bytes inner_body = inner.take(inner.u32());
            if (!inner.ok()) return fail("compressed chunk at {}: {} leaves it", start, tag_name(inner_name));
            list.chunks.push_back({inner_name, inner_body});
        }
    }
    return list;
}

Result<Container> open_container(Bytes file, std::uint32_t wanted) {
    Reader reader(file);
    const auto name = reader.u32();
    const auto size = reader.u32();
    if (!reader.ok() || name != wanted) return fail("not a {} file", tag_name(wanted));
    if (size > reader.remaining()) return fail("{} says {} bytes, the file has {}", tag_name(wanted), size, reader.remaining());
    const Bytes body = reader.take(size);
    return Container{body, reader.remaining()};
}
} // namespace xmn::formats
