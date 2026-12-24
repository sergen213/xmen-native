#include "common/export.h"

#include "formats/animation.h"
#include "formats/archive.h"
#include "formats/interface.h"
#include "formats/scene.h"
#include "formats/xbf.h"

#include <algorithm>
#include <bit>
#include <fstream>
#include <zlib.h>

namespace xmn::tools {
using namespace formats;

namespace {
template <class T> void append(std::vector<std::uint8_t>& out, T value) {
    const auto raw = std::bit_cast<std::array<std::uint8_t, sizeof(T)>>(value);
    out.insert(out.end(), raw.begin(), raw.end());
}
void append_text(std::vector<std::uint8_t>& out, std::string_view text) { out.insert(out.end(), text.begin(), text.end()); }
} // namespace

std::string safe_name(std::string_view name) {
    std::string safe;
    for (const char c : name) safe += (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_' ? c : '_';
    safe = safe.substr(0, 120);
    if (safe.empty() || safe[0] == '.') safe = "_" + safe;
    return safe;
}

std::string Exporter::write(std::string_view name, std::string_view extension, Bytes data) {
    const std::string safe = safe_name(name);
    const auto lower = [](std::string text) { // so that the export also works on file systems that ignore case
        for (auto& c : text) c = c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
        return text;
    };
    std::string file_name = safe + std::string(extension);
    for (int i = 2; !used_.insert(lower(file_name)).second; ++i) file_name = std::format("{}~{}{}", safe, i, extension);
    std::error_code error;
    fs::create_directories(folder_, error);
    std::ofstream file(folder_ / file_name, std::ios::binary);
    file.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    file.close();
    return file ? "" : std::format("cannot write {}", (folder_ / file_name).string());
}

std::string Exporter::write_text(std::string_view name, std::string_view extension, std::string_view text) {
    return write(name, extension, Bytes(reinterpret_cast<const std::uint8_t*>(text.data()), text.size()));
}

std::string Exporter::write_png(std::string_view name, const Picture& picture) {
    const auto image = decode(picture);
    return image ? write(name, ".png", encode_png(*image)) : image.error();
}

std::string Exporter::write_wav(std::string_view name, const Sound& sound, Bytes bank) {
    const auto samples = decode_adpcm(bank.subspan(sound.offset, sound.size), sound.channels);
    const auto size = static_cast<std::uint32_t>(samples.size() * 2);
    std::vector<std::uint8_t> out;
    out.reserve(44 + size);
    append_text(out, "RIFF");
    append(out, 36 + size);
    append_text(out, "WAVEfmt ");
    append(out, std::uint32_t{16});
    append(out, std::uint16_t{1});
    append(out, static_cast<std::uint16_t>(sound.channels));
    append(out, sound.rate);
    append(out, sound.rate * sound.channels * 2);
    append(out, static_cast<std::uint16_t>(sound.channels * 2));
    append(out, std::uint16_t{16});
    append_text(out, "data");
    append(out, size);
    const auto* raw = reinterpret_cast<const std::uint8_t*>(samples.data());
    out.insert(out.end(), raw, raw + size);
    return write(name, ".wav", out);
}

std::vector<std::uint8_t> encode_png(const Image& image) {
    std::vector<std::uint8_t> rows;
    const std::size_t row = std::size_t{image.width} * 4;
    rows.reserve((row + 1) * image.height);
    for (std::uint32_t y = 0; y < image.height; ++y) {
        rows.push_back(0); // no filter
        const auto start = image.rgba.begin() + static_cast<std::ptrdiff_t>(row * y);
        rows.insert(rows.end(), start, start + static_cast<std::ptrdiff_t>(row));
    }
    uLongf packed_size = compressBound(rows.size());
    std::vector<std::uint8_t> packed(packed_size);
    compress2(packed.data(), &packed_size, rows.data(), rows.size(), 6);
    packed.resize(packed_size);

    std::vector<std::uint8_t> out = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    const auto chunk = [&](std::string_view name, Bytes data) {
        append(out, std::byteswap(static_cast<std::uint32_t>(data.size())));
        const auto start = out.size();
        append_text(out, name);
        out.insert(out.end(), data.begin(), data.end());
        append(out, std::byteswap(static_cast<std::uint32_t>(crc32(0, &out[start], static_cast<uInt>(out.size() - start)))));
    };
    std::vector<std::uint8_t> header;
    append(header, std::byteswap(image.width));
    append(header, std::byteswap(image.height));
    header.insert(header.end(), {8, 6, 0, 0, 0});
    chunk("IHDR", header);
    chunk("IDAT", packed);
    chunk("IEND", {});
    return out;
}

Vec3 rotate(const Quat& q, const Vec3& v) {
    // v + 2 q x (q x v + w v)
    const Vec3 a{q.y * v.z - q.z * v.y + q.w * v.x, q.z * v.x - q.x * v.z + q.w * v.y, q.x * v.y - q.y * v.x + q.w * v.z};
    return {v.x + 2 * (q.y * a.z - q.z * a.y), v.y + 2 * (q.z * a.x - q.x * a.z), v.z + 2 * (q.x * a.y - q.y * a.x)};
}

void ObjWriter::add(std::string_view name, const Mesh& mesh, const std::function<std::string(std::size_t)>& material, const Instance* placement) {
    auto out = std::back_inserter(text_);
    std::format_to(out, "o {}\n", name);
    for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
        Vec3 p = mesh.positions[i];
        if (placement) {
            p = rotate(placement->rotation, p);
            p = {p.x + placement->position.x, p.y + placement->position.y, p.z + placement->position.z};
        }
        // The game's y axis points down. Half a turn around x puts the model on its feet without mirroring it.
        std::format_to(out, "v {} {} {}", p.x, -p.y, -p.z);
        if (!mesh.colors.empty()) {
            const auto c = mesh.colors[i];
            std::format_to(out, " {:.3f} {:.3f} {:.3f}", (c & 255) / 255.f, (c >> 8 & 255) / 255.f, (c >> 16 & 255) / 255.f);
        }
        text_ += '\n';
    }
    for (const auto& uv : mesh.uvs) std::format_to(out, "vt {} {}\n", uv[0], 1 - uv[1]);
    for (auto n : mesh.normals) {
        if (placement) n = rotate(placement->rotation, n);
        std::format_to(out, "vn {} {} {}\n", n.x, -n.y, -n.z);
    }
    for (std::size_t slot = 0; slot < 256; ++slot) {
        bool first = true;
        for (const auto& face : mesh.faces) {
            if (face.slot != slot) continue;
            if (std::exchange(first, false)) std::format_to(out, "usemtl {}\n", material(slot));
            text_ += 'f';
            for (const std::size_t v : face.vertex) {
                std::format_to(out, " {}", positions_ + v + 1);
                if (!mesh.uvs.empty() || !mesh.normals.empty()) text_ += '/';
                if (!mesh.uvs.empty()) std::format_to(out, "{}", uvs_ + v + 1);
                if (!mesh.normals.empty()) std::format_to(out, "/{}", normals_ + v + 1);
            }
            text_ += '\n';
        }
    }
    positions_ += mesh.positions.size();
    uvs_ += mesh.uvs.size();
    normals_ += mesh.normals.size();
}

namespace {
std::string export_texture(const Texture& texture, Exporter& out) {
    return texture.levels.empty() ? std::string{} : out.write_png(utf8(texture.name), texture.levels[0]);
}

std::string material_name(const Mesh& mesh, std::size_t slot, const Names& names) {
    if (slot < mesh.materials.size()) return names(mesh.materials[slot].id);
    return slot < mesh.material_slots.size() ? std::format("material_{}", mesh.material_slots[slot]) : std::format("slot_{}", slot);
}

// Characters bring their materials and textures, so their models get a material library.
std::string export_geometry(const Geometry& geometry, const std::vector<Texture>& textures, const Names& names, Exporter& out) {
    if (geometry.levels.empty()) return {};
    const Mesh& mesh = geometry.levels[0];
    const auto name = utf8(geometry.name);
    std::string library;
    for (std::size_t slot = 0; slot < mesh.materials.size(); ++slot) {
        library += std::format("newmtl {}\n", material_name(mesh, slot, names));
        const auto texture = std::ranges::find(textures, mesh.materials[slot].texture, &Texture::id);
        if (texture != textures.end()) library += std::format("map_Kd {}.png\n", safe_name(utf8(texture->name)));
    }
    if (!library.empty())
        if (auto error = out.write_text(name, ".mtl", library); !error.empty()) return error;
    ObjWriter obj;
    obj.add(name, mesh, [&](std::size_t slot) { return material_name(mesh, slot, names); });
    const auto header = library.empty() ? std::string{} : std::format("mtllib {}.mtl\n", safe_name(name));
    return out.write_text(name, ".obj", header + obj.text());
}

std::string animation_text(const Animation& animation, const Names& names) {
    json result{{"name", utf8(animation.name)}, {"id", names(animation.id)}, {"duration", animation.duration()}, {"tracks", json::array()}, {"events", json::array()}};
    for (const auto& track : animation.tracks) {
        json keys = json::array();
        for (const auto& key : track.keys) {
            json numbers = json::array({key.time});
            for (std::uint32_t i = 0; i < track.width; ++i) numbers.push_back(key.value[i]);
            keys.push_back(std::move(numbers));
        }
        result["tracks"].push_back({{"node", utf8(animation.nodes[track.node].name)}, {"kind", track_name(track.kind)}, {"parameter", names(track.parameter)}, {"keys", std::move(keys)}});
    }
    for (const auto& event : animation.events) result["events"].push_back({{"time", event.time}, {"event", names(event.kind)}});
    return result.dump(1, ' ', false, json::error_handler_t::replace);
}

std::string escape_xml(std::string_view text) {
    std::string result;
    for (const char c : text) {
        switch (c) {
        case '<': result += "&lt;"; break;
        case '&': result += "&amp;"; break;
        case '"': result += "&quot;"; break;
        default: result += c;
        }
    }
    return result;
}

std::string xml_text(const std::vector<XbfNode>& nodes, const Names& names) {
    // Unknown names are hashes, which XML does not allow as the start of a name.
    const auto name = [&](std::uint32_t id) {
        auto text = names(id);
        if (text.empty() || (text[0] >= '0' && text[0] <= '9')) text.insert(0, "_");
        std::ranges::replace(text, ' ', '_');
        return text;
    };
    std::string text = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    std::vector<std::uint32_t> open;
    const auto close_to = [&](std::size_t depth) {
        while (open.size() > depth) {
            text += std::string(open.size() - 1, '\t') + "</" + name(open.back()) + ">\n";
            open.pop_back();
        }
    };
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        const auto& node = nodes[i];
        close_to(node.depth);
        text += std::string(node.depth, '\t') + "<" + name(node.name);
        for (const auto& a : node.attributes) text += std::format(" {}=\"{}\"", name(a.name), escape_xml(utf8(a.value)));
        const bool parent = i + 1 < nodes.size() && nodes[i + 1].depth > node.depth;
        text += parent ? ">\n" : "/>\n";
        if (parent) open.push_back(node.name);
    }
    close_to(0);
    return text;
}
} // namespace

std::string export_resource(Kind kind, Bytes data, const Names& names, std::string_view name, Exporter& out) {
    std::string error;
    const auto each = [&error](const auto& items, auto&& action) {
        for (const auto& item : items)
            if (error.empty()) error = action(item);
    };
    switch (kind) {
    case Kind::Archive: {
        const auto archive = read_archive(data);
        if (!archive) return archive.error();
        each(archive->entries, [&](const ArchiveEntry& entry) -> std::string {
            const auto content = read_entry(data, *archive, entry);
            return content ? out.write(entry.name.empty() ? names(entry.id) : utf8(entry.name), "", *content) : content.error();
        });
        break;
    }
    case Kind::Texture: {
        const auto file = read_texture_file(data);
        if (!file) return file.error();
        each(file->textures, [&](const Texture& t) { return export_texture(t, out); });
        break;
    }
    case Kind::Bitmap:
    case Kind::Tga:
    case Kind::RawScreen: {
        const auto picture = kind == Kind::Bitmap ? read_bmp(data, true) : kind == Kind::Tga ? read_tga(data) : read_raw_screen(data);
        return picture ? out.write_png(name, *picture) : picture.error();
    }
    case Kind::Xpr: {
        const auto textures = read_xpr(data);
        if (!textures) return textures.error();
        each(*textures, [&](const XprTexture& t) { return out.write_png(name, t.levels[0]); });
        break;
    }
    case Kind::UiLibrary: {
        const auto assets = read_ui_library(data);
        if (!assets) return assets.error();
        for (const auto& asset : *assets) each(asset.textures, [&](const Texture& t) { return export_texture(t, out); });
        break;
    }
    case Kind::UiPackage: {
        const auto package = read_ui_package(data);
        if (!package) return package.error();
        each(package->resources, [&](const UiPackage::Resource& r) { return r.picture.width ? out.write_png(utf8(r.name), r.picture) : std::string{}; });
        break;
    }
    case Kind::Geometry: {
        const auto file = read_geometry_file(data);
        if (!file) return file.error();
        each(file->geometry, [&](const Geometry& g) { return export_geometry(g, {}, names, out); });
        break;
    }
    case Kind::Character: {
        const auto character = read_character(data);
        if (!character) return character.error();
        each(character->textures, [&](const Texture& t) { return export_texture(t, out); });
        each(character->geometry, [&](const Geometry& g) { return export_geometry(g, character->textures, names, out); });
        break;
    }
    case Kind::Animation: {
        const auto animations = read_animation_file(data);
        if (!animations) return animations.error();
        each(*animations, [&](const Animation& a) { return out.write_text(a.name.empty() ? std::string(name) : utf8(a.name), ".json", animation_text(a, names)); });
        break;
    }
    case Kind::Sound: {
        const auto bank = read_sound_bank(data);
        if (!bank) return bank.error();
        each(bank->sounds, [&](const Sound& s) { return out.write_wav(s.file.ends_with(".wav") ? s.file.substr(0, s.file.size() - 4) : s.file, s, data); });
        break;
    }
    case Kind::Xbf: {
        const auto nodes = read_xbf(data);
        return nodes ? out.write_text(name, ".xml", xml_text(*nodes, names)) : nodes.error();
    }
    default: return std::format("nothing to export from {}", kind_name(kind));
    }
    return error;
}

int run_inspector(const Arguments& arguments, std::initializer_list<Kind> accepted) {
    const bool detail = !arguments.options.contains("--summary");
    std::set<std::string> folders;
    std::error_code ignored;
    const bool one_file = arguments.inputs.size() == 1 && !fs::is_directory(arguments.inputs[0], ignored);
    Arguments files = arguments;
    if (!one_file) { // from folders take only the files that this tool can read
        auto all = collect_files(arguments.inputs);
        if (all) {
            files.inputs.clear();
            for (auto& path : *all) {
                const bool named = std::ranges::find(arguments.inputs, path) != arguments.inputs.end();
                const auto file = named ? Result<MappedFile>(std::unexpected("")) : MappedFile::open(path);
                if (named || (file && std::ranges::find(accepted, identify(file->bytes(), path)) != accepted.end())) files.inputs.push_back(std::move(path));
            }
        }
    }
    return for_each_file(files, [&](const fs::path& path, Bytes data) -> Result<json> {
        auto result = inspect(path, data, accepted, detail);
        if (!result || arguments.export_folder.empty()) return result;
        auto folder = arguments.export_folder;
        if (!one_file) {
            auto name = path.filename().string();
            for (int i = 2; !folders.insert(name).second; ++i) name = std::format("{}~{}", path.filename().string(), i);
            folder /= name;
        }
        Names names;
        names.add_folder_of(path);
        Exporter exporter(folder);
        if (auto error = export_resource(identify(data, path), data, names, path.stem().string(), exporter); !error.empty()) return std::unexpected(error);
        (*result)["exported_files"] = exporter.count();
        return result;
    });
}
} // namespace xmn::tools
