#pragma once
#include "formats/texture.h"

#include <map>

namespace xmn::formats {
// .zst: the texts of one language
struct StringTable {
    std::map<std::uint32_t, std::string> texts; // by name_hash; Windows-1252
    std::size_t strings = 0;                    // in the file; ids can share one
};
Result<StringTable> read_string_table(Bytes file);

struct Glyph {
    std::uint16_t code = 0;
    float u0 = 0, v0 = 0, u1 = 0, v1 = 0;         // .abc: part of the texture; library fonts: pixels
    std::int16_t before = 0, width = 0, after = 0; // .abc only
};
struct Font {
    std::string texture;
    std::uint32_t height = 0;
    std::vector<Glyph> glyphs;
};
Result<Font> read_abc_font(Bytes file); // Fonts/*.abc

// "ULIB": textures and fonts of the interface, an entry of uilib.zal
struct UiAsset {
    std::string path; // on the computer of the developers
    std::vector<Texture> textures;
    std::vector<Font> fonts;
};
Result<std::vector<UiAsset>> read_ui_library(Bytes file);

// .pkg: a package of the Sidecar menu system
struct UiPackage {
    struct Section {
        std::uint32_t offset = 0, size = 0, kind = 0, count = 0;
    };
    struct Resource {
        std::string name;
        std::uint32_t kind = 0, offset = 0, size = 0; // in the file
        Picture picture;                              // of kind 0x0080029a
    };
    std::vector<Section> sections;
    std::vector<Resource> resources;
};
Result<UiPackage> read_ui_package(Bytes file);
} // namespace xmn::formats
