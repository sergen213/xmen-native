#pragma once
// Small files made here, nothing of the game: a scene with a box, a light, a camera and values in XML.
#include "editor/library.h"
#include "editor/write.h"

#include <cstdlib>
#include <fstream>

namespace xmn::editor::samples {
using formats::tag;

inline Image picture(std::uint32_t width, std::uint32_t height, bool holes = false) {
    Image image{width, height, std::vector<std::uint8_t>(std::size_t{width} * height * 4)};
    for (std::uint32_t y = 0; y < height; ++y)
        for (std::uint32_t x = 0; x < width; ++x) {
            auto* p = &image.rgba[(std::size_t{y} * width + x) * 4];
            p[0] = static_cast<std::uint8_t>(x * 255 / width), p[1] = static_cast<std::uint8_t>(y * 255 / height), p[2] = 64, p[3] = holes ? static_cast<std::uint8_t>(x * 255 / width) : 255;
        }
    return image;
}

inline NewModel box(std::string name, float size = 1) {
    NewModel m;
    m.name = std::move(name);
    m.surfaces.push_back({"side", 0xffffffff, {}, {}});
    for (int axis = 0; axis < 3; ++axis)
        for (const float sign : {-1.f, 1.f}) {
            const auto base = static_cast<std::uint32_t>(m.positions.size());
            for (const auto& [u, v] : {std::pair(-1.f, -1.f), std::pair(1.f, -1.f), std::pair(1.f, 1.f), std::pair(-1.f, 1.f)}) {
                Vec3 p, n;
                (&p.x)[axis] = sign * size, (&p.x)[(axis + 1) % 3] = u * size, (&p.x)[(axis + 2) % 3] = v * size;
                (&n.x)[axis] = sign;
                m.positions.push_back(p), m.normals.push_back(n), m.uvs.push_back({u, v}), m.colors.push_back(0xff808080);
            }
            if (sign > 0) m.surfaces[0].faces.insert(m.surfaces[0].faces.end(), {{base, base + 1, base + 2}, {base, base + 2, base + 3}});
            else m.surfaces[0].faces.insert(m.surfaces[0].faces.end(), {{base, base + 2, base + 1}, {base, base + 3, base + 2}});
        }
    return m;
}

inline Blob form() { return write_parts({}, tag("FORM")); }

inline SceneFiles scene() {
    SceneFiles files{form(), form(), form()};
    auto model = box("Crate");
    model.surfaces[0].texture = *make_levels(picture(16, 8), formats::PixelFormat::Dxt1);
    if (const auto error = add_model(files, model, {1, 2, 3}, {0, 0, 0, 1}, Collision::Box); !error.empty()) throw std::runtime_error(error);
    return files;
}

inline Blob values() { // .dat with two lights of the same id, a place and a particle system
    Writer list;
    for (float x : {1.f, 2.f}) {
        Writer light;
        light.put(std::uint32_t{77}).put(std::uint32_t{5}).put(std::uint64_t{0}).put(Vec3{x, 0, 0}).put(Vec3{0, 1, 0}).put(4.f).put(30.f).put(60.f).put(0.f).put(std::uint32_t{0xff112233}).put(std::uint32_t{21}).put(1.5f);
        list.chunk(tag("LITO"), light.out);
    }
    Writer place;
    place.put(std::uint32_t{48}).put(std::uint32_t{9}).put(std::uint32_t{88}).put(std::uint64_t{7}).put(Vec3{4, 5, 6}).put(Quat{0, 0, 0, 1}).put(formats::name_hash("CameraPoint")).put(1.25f);
    Writer record;
    record.put(std::uint32_t{0}).put(std::uint32_t{99}).put(std::uint32_t{98}).put(std::uint64_t{0}).put(Vec3{7, 8, 9}).put(Quat{0, 0, 0, 1}).text("Smoke", 32);
    Writer particle;
    particle.chunk(tag("ZPID"), record.out);
    return write_parts({{tag("ZLIT"), list.out}, {tag("SDPT"), place.out}, {tag("ZPEI"), particle.out}, {tag("ZFPD"), {1, 2, 3}}}, tag("FORM"));
}

inline Blob zit() {
    Writer names;
    const auto text = [](std::string_view s) { return Bytes(reinterpret_cast<const std::uint8_t*>(s.data()), s.size()); };
    names.chunk(tag("ZFTX"), text("ONE.TXR")).chunk(tag("ZFGE"), text("ONE.GEO")).chunk(tag("ZFIS"), text("ONE.INS")).chunk(tag("ZFSD"), text("ONE.DAT"));
    Writer terrain;
    terrain.chunk(tag("TERR"), names.out);
    Writer file;
    file.chunk(tag("FSCN"), terrain.out);
    return file.out;
}
constexpr std::string_view tuning = "<?xml version=\"1.0\"?>\n<!-- values -->\n<TuningMenu>\n <Menu Name=\"General\">\n  <Variable Name=\"Speed\" Min=\"0\" Max=\"2\" Value=\"1\"/>\n"
                                    "  <Variable Name=\"Text\" Value=\" a \t b &amp; c \"/>\n </Menu>\n <Menu Name=\"General\"><Variable Name=\"Speed\" Value=\"3\"/></Menu>\n</TuningMenu>\n";

inline void write(const std::filesystem::path& path, Bytes data) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
}
inline void write(const std::filesystem::path& path, std::string_view s) { write(path, Bytes(reinterpret_cast<const std::uint8_t*>(s.data()), s.size())); }

// A folder that disappears at the end.
struct Folder {
    std::filesystem::path path;
    Folder() {
        std::string name = (std::filesystem::temp_directory_path() / "xmn-editor-XXXXXX").string();
        if (!mkdtemp(name.data())) throw std::runtime_error("no temporary folder");
        path = name;
    }
    ~Folder() {
        std::error_code ignored;
        std::filesystem::remove_all(path, ignored);
    }
    Folder(const Folder&) = delete;
};

// An installation as small as the editor accepts, with one level.
inline void make_game(const std::filesystem::path& root) {
    const auto files = scene();
    const auto level = root / "assets/levels/Test/One";
    write(level / "ONE.ZIT", zit()), write(level / "ONE.TXR", files.textures), write(level / "ONE.GEO", files.geometry), write(level / "ONE.INS", files.instances), write(level / "ONE.DAT", values());
    write(root / "assets/Tuning.xml", tuning);
    write(root / "assets/Tuning.xbf", *write_xbf(*formats::read_xml(tuning)));
}
} // namespace xmn::editor::samples
