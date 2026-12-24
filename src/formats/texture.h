#pragma once
#include "formats/chunk.h"
#include "formats/image.h"

namespace xmn::formats {
struct Texture {
    std::uint32_t id = 0;
    std::string name;
    std::uint32_t width = 0, height = 0; // as the header says
    std::uint32_t kind = 0;              // 0 to 5, mostly 0; meaning unknown
    std::uint32_t source = 0;            // chunk with the pixels: TXPR, TBMP, TZMP or TTGA
    std::vector<Picture> levels;         // largest first
};
Result<Texture> read_texture(Bytes txrc);

struct Material {
    std::uint32_t id = 0;
    std::uint32_t texture = 0; // 0: none
    std::uint32_t flags = 0;
    std::uint32_t color = 0xffffffff;  // red in the low byte
    std::vector<std::uint8_t> shader;  // "MTLS", not decoded
    std::vector<std::uint8_t> trailer; // "MTLT", not decoded
};
Result<Material> read_material(Bytes mtl2);

// .txr
struct TextureFile {
    std::vector<Texture> textures;
    std::vector<Material> materials;
    std::size_t slack = 0;
};
Result<TextureFile> read_texture_file(Bytes file);
} // namespace xmn::formats
