#include "formats/interface.h"

#include <algorithm>

namespace xmn::formats {
Result<StringTable> read_string_table(Bytes file) {
    Reader in(file);
    const auto magic = in.u32();
    const auto version = in.u32();
    const auto size = in.u32();
    const auto count = in.u32();
    if (!in.ok() || magic != tag("ZSTR") || version != 1) return fail("not a string table");
    if (size != file.size()) return fail("header says {} bytes, the file has {}", size, file.size());
    struct Entry {
        std::uint32_t id, index;
    };
    const auto entries = in.array<Entry>(count);
    const auto offsets = in.array<std::uint32_t>(count);
    if (!in.ok()) return fail("{} strings in {} bytes", count, file.size());
    StringTable table;
    table.strings = count;
    std::size_t text = 0;
    for (const auto& [id, index] : entries) {
        if (index >= count) return fail("string {} of {}", index, count);
        in.seek(offsets[index]);
        auto& value = table.texts[id] = in.terminated();
        text += value.size();
        if (!in.ok() || text > 4 * file.size()) return fail("string {} leaves the file", index);
    }
    return table;
}

Result<Font> read_abc_font(Bytes file) {
    Reader in(file);
    const auto version = in.u32();
    Font font;
    font.height = in.u32();
    in.skip(12); // size and depth of the texture
    const std::uint32_t first = in.u16();
    in.skip(2);
    const auto count = in.u32();
    if (!in.ok() || version != 4 || count > 0x10000 - first) return fail("not a font table");
    for (std::uint32_t i = 0; i < count && in.ok(); ++i) {
        Glyph glyph;
        glyph.code = static_cast<std::uint16_t>(first + i);
        glyph.u0 = in.f32();
        glyph.v0 = in.f32();
        glyph.u1 = in.f32();
        glyph.v1 = in.f32();
        in.skip(2);
        glyph.before = in.get<std::int16_t>();
        glyph.width = in.get<std::int16_t>();
        glyph.after = in.get<std::int16_t>();
        font.glyphs.push_back(glyph);
    }
    if (!in.ok()) return fail("{} glyphs in {} bytes", count, file.size());
    return font;
}

namespace {
Result<Font> read_library_font(Bytes hfnt) {
    Reader in(hfnt);
    Font font;
    font.height = in.u16();
    const auto count = in.u16();
    in.skip(5);
    font.texture = in.text(37);
    for (std::size_t i = 0; i < count && in.ok(); ++i) {
        Glyph glyph;
        glyph.code = in.u16();
        const float x = in.u16(), y = in.u16();
        in.skip(2);
        const float width = in.u16(), height = in.u16();
        glyph.u0 = x;
        glyph.v0 = y;
        glyph.u1 = x + width;
        glyph.v1 = y + height;
        font.glyphs.push_back(glyph);
    }
    if (!in.ok()) return fail("{} glyphs in {} bytes", count, hfnt.size());
    return font;
}
} // namespace

Result<std::vector<UiAsset>> read_ui_library(Bytes file) {
    const auto outer = open_container(file, tag("ULIB"));
    if (!outer) return std::unexpected(outer.error());
    const auto list = split_chunks(outer->body);
    if (!list) return std::unexpected(list.error());
    std::vector<UiAsset> assets;
    for (const auto& [name, data] : list->chunks) {
        if (name != tag("UAST")) continue; // HLIB is the header
        const auto parts = split_chunks(data);
        if (!parts) return std::unexpected(parts.error());
        UiAsset asset;
        for (const auto& [kind, body] : parts->chunks) {
            if (kind == tag("HAST")) asset.path = Reader(body).text(body.size());
            if (kind != tag("UMTL") && kind != tag("UFNT")) continue;
            const auto pieces = split_chunks(body);
            if (!pieces) return std::unexpected(pieces.error());
            for (const auto& piece : pieces->chunks) {
                if (piece.tag == tag("TXRC")) {
                    auto texture = read_texture(piece.data);
                    if (!texture) return std::unexpected(texture.error());
                    asset.textures.push_back(std::move(*texture));
                } else if (piece.tag == tag("HFNT")) {
                    auto font = read_library_font(piece.data);
                    if (!font) return std::unexpected(font.error());
                    asset.fonts.push_back(std::move(*font));
                }
            }
        }
        assets.push_back(std::move(asset));
    }
    return assets;
}

namespace {
constexpr std::uint32_t texture_kind = 0x0080029a;

Result<Picture> read_package_picture(Bytes data) {
    Reader in(data);
    in.skip(12);
    const auto pixels = in.u32();
    in.skip(4);
    const auto palette = in.u32();
    const auto width = in.u32();
    const auto height = in.u32();
    const auto bits = in.u32();
    if (!in.ok() || width - 1 >= 4096 || height - 1 >= 4096 || (bits != 8 && bits != 32)) return fail("picture of {}x{}x{}", width, height, bits);
    Picture picture{bits == 8 ? PixelFormat::Palette8 : PixelFormat::Rgba8, width, height, {}, {}};
    in.seek(pixels);
    picture.pixels = in.array<std::uint8_t>(picture_size(picture.format, width, height));
    if (bits == 8) {
        in.seek(palette);
        picture.palette = in.array<std::uint32_t>(256);
        // Red comes first here, blue in Picture.
        for (auto& c : picture.palette) c = (c & 0xff00ff00) | (c >> 16 & 0xff) | (c & 0xff) << 16;
    }
    if (!in.ok()) return fail("picture of {}x{}x{} in {} bytes", width, height, bits, data.size());
    return picture;
}
} // namespace

Result<UiPackage> read_ui_package(Bytes file) {
    Reader in(file);
    const auto header_size = in.u32();
    in.skip(20);
    const auto count = in.u32();
    UiPackage package;
    package.sections = in.array<UiPackage::Section>(count);
    if (!in.ok() || in.position() > header_size || package.sections.empty()) return fail("not a Sidecar package");
    std::size_t end = header_size; // the sections follow each other and fill the file
    for (const auto& section : package.sections) {
        if (section.offset != end || section.size > file.size() - end) return fail("package section at {} instead of {}", section.offset, end);
        end += section.size;
    }
    if (end != file.size()) return fail("package ends at {} of {}", end, file.size());

    // Each table of kind 1 describes the pieces of the section before it. The numbers of the resources go on from table to table.
    std::size_t text = 0;
    for (std::size_t i = 0; i < package.sections.size(); ++i) {
        const auto& section = package.sections[i];
        const Bytes data = file.subspan(section.offset, section.size);
        Reader table(data);
        if (section.kind == 1 && i > 0) {
            const auto& target = package.sections[i - 1];
            table.skip(4);
            const std::size_t first = table.u32();
            const std::size_t entries = table.u32();
            table.skip(4);
            if (first != package.resources.size() || entries > table.remaining() / 12) return fail("package table {} is damaged", i);
            for (std::size_t k = 0; k < entries; ++k) {
                UiPackage::Resource resource;
                resource.offset = table.u32();
                resource.size = table.u32();
                resource.kind = table.u32();
                if (table.remaining() >= 4) table.skip(4);
                if (!table.ok() || resource.offset > target.size || resource.size > target.size - resource.offset)
                    return fail("package resource {} leaves its section", package.resources.size());
                resource.offset += target.offset;
                if (resource.kind == texture_kind) {
                    auto picture = read_package_picture(file.subspan(resource.offset, resource.size));
                    if (!picture) return fail("package resource {}: {}", package.resources.size(), picture.error());
                    resource.picture = std::move(*picture);
                }
                package.resources.push_back(std::move(resource));
            }
        } else if (section.kind == 2) {
            const auto names = table.u32();
            for (std::size_t k = 0; k < names; ++k) {
                table.seek(4 + 8 * k);
                const auto index = table.u32();
                table.seek(table.u32());
                auto name = table.terminated();
                text += name.size();
                if (!table.ok() || text > 4 * file.size()) return fail("package name {} leaves its section", k);
                if (index < package.resources.size()) package.resources[index].name = std::move(name);
            }
        }
    }
    return package;
}
} // namespace xmn::formats
