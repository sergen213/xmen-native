#pragma once
#include "builder.h"
#include "common/describe.h"
#include "formats/archive.h"
#include "formats/audio.h"
#include "formats/interface.h"
#include "formats/mesh.h"

namespace xmn::test {
// Does with a resource everything that the inspectors do, except for writing files.
inline void read_all(tools::Kind kind, Bytes data) {
    static const tools::Names names;
    tools::identify(data, "resource.dat");
    (void)tools::describe(kind, data, names, true);
    const auto look_at = [](const std::vector<formats::Texture>& textures) {
        for (const auto& texture : textures)
            for (const auto& level : texture.levels) (void)formats::decode(level);
    };
    switch (kind) {
    case tools::Kind::Archive:
        if (const auto archive = formats::read_archive(data))
            for (const auto& entry : archive->entries) (void)formats::read_entry(data, *archive, entry);
        break;
    case tools::Kind::Texture:
        if (const auto file = formats::read_texture_file(data)) look_at(file->textures);
        break;
    case tools::Kind::Xpr:
        if (const auto textures = formats::read_xpr(data))
            for (const auto& texture : *textures)
                for (const auto& level : texture.levels) (void)formats::decode(level);
        break;
    case tools::Kind::Bitmap:
        if (const auto picture = formats::read_bmp(data, true)) (void)formats::decode(*picture);
        break;
    case tools::Kind::Geometry:
        if (const auto file = formats::read_geometry_file(data))
            for (const auto& geometry : file->geometry)
                for (const auto& mesh : geometry.levels)
                    for (const auto& strip : mesh.strips) (void)formats::strip_faces(strip);
        break;
    case tools::Kind::Sound:
        if (const auto bank = formats::read_sound_bank(data))
            for (const auto& sound : bank->sounds) (void)formats::decode_adpcm(data.subspan(sound.offset, sound.size), sound.channels);
        break;
    case tools::Kind::UiPackage:
        if (const auto package = formats::read_ui_package(data))
            for (const auto& resource : package->resources) (void)formats::decode(resource.picture);
        break;
    default: break;
    }
}
} // namespace xmn::test
