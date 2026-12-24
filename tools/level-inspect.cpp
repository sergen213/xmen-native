#include "common/export.h"
#include "formats/animation.h"
#include "formats/scene.h"

#include <algorithm>
#include <unordered_map>
#include <unordered_set>

using namespace xmn;
using namespace xmn::tools;
using namespace xmn::formats;

namespace {
// The file names in a .zit do not always have the case of the files.
fs::path find_sibling(const fs::path& scene, std::string_view name) {
    const auto same = [&](const std::string& other) {
        return std::ranges::equal(name, other, [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); });
    };
    std::error_code error;
    const auto folder = scene.parent_path();
    for (const auto& entry : fs::directory_iterator(folder.empty() ? fs::path(".") : folder, error))
        if (same(entry.path().filename().string())) return entry.path();
    return {};
}

struct Level {
    SceneFile scene;
    TextureFile textures;
    GeometryFile geometry;
    InstanceFile instances;
    SceneData data;
    std::vector<Animation> animations;
    std::vector<WalkGrid> grids;
    std::vector<std::string> missing; // files that the scene names and the folder lacks
};

Result<Level> load(const fs::path& path, Bytes zit) {
    Level level;
    auto scene = read_scene_file(zit);
    if (!scene) return std::unexpected(scene.error());
    level.scene = std::move(*scene);
    std::string error;
    const auto part = [&](const std::string& name, auto reader, auto& target) {
        if (name.empty() || !error.empty()) return;
        const auto file_path = find_sibling(path, name);
        if (file_path.empty()) {
            level.missing.push_back(name);
            return;
        }
        const auto file = MappedFile::open(file_path);
        if (!file) {
            error = file.error();
            return;
        }
        auto content = reader(file->bytes());
        if (content) target = std::move(*content);
        else error = std::format("{}: {}", name, content.error());
    };
    part(level.scene.textures, read_texture_file, level.textures);
    part(level.scene.geometry, read_geometry_file, level.geometry);
    part(level.scene.instances, read_instance_file, level.instances);
    part(level.scene.data, read_scene_data, level.data);
    part(level.scene.animations, read_animation_file, level.animations);
    part(level.scene.navigation, read_navigation_file, level.grids);
    if (!error.empty()) return std::unexpected(error);
    return level;
}

json count_types(const auto& items, const Names& names) {
    std::map<std::string, std::size_t> counts;
    for (const auto& item : items) ++counts[names(item.type)];
    std::vector<std::pair<std::string, std::size_t>> sorted(counts.begin(), counts.end());
    std::ranges::stable_sort(sorted, std::greater{}, [](const auto& c) { return c.second; });
    json list = json::array();
    for (const auto& [name, count] : sorted) list.push_back({{"type", name}, {"count", count}});
    return list;
}

using GeometryMap = std::unordered_map<std::uint32_t, const Geometry*>;

GeometryMap map_geometry(const Level& level) {
    GeometryMap map;
    for (const auto& g : level.geometry.geometry) map.emplace(g.id, &g);
    return map;
}

json summarize(const Level& level, const Names& names) {
    const auto geometry = map_geometry(level);
    std::unordered_set<std::uint32_t> textures, instances;
    for (const auto& t : level.textures.textures) textures.insert(t.id);
    for (const auto& i : level.instances.instances) instances.insert(i.id);
    json problems = json::array();
    std::size_t faces = 0;
    for (const auto& i : level.instances.instances) {
        const auto it = geometry.find(i.geometry);
        if (it == geometry.end()) problems.push_back({{"instance", utf8(i.name)}, {"problem", std::format("geometry {} is not in this scene", names(i.geometry))}});
        else if (!it->second->levels.empty()) faces += it->second->levels[0].faces.size();
    }
    for (const auto& m : level.textures.materials)
        if (m.texture && !textures.contains(m.texture)) problems.push_back({{"instance", ""}, {"problem", std::format("material {}: texture {} is not in this scene", names(m.id), names(m.texture))}});
    for (const auto& g : level.geometry.geometry)
        for (const auto& mesh : g.levels)
            for (const auto slot : mesh.material_slots)
                if (slot >= level.textures.materials.size()) problems.push_back({{"instance", utf8(g.name)}, {"problem", std::format("material {} of {}", slot, level.textures.materials.size())}});
    json result{{"textures", level.textures.textures.size()},
                {"materials", level.textures.materials.size()},
                {"geometry", level.geometry.geometry.size()},
                {"instances", level.instances.instances.size()},
                {"faces_placed", faces},
                {"skeletons", level.instances.skeletons.size()},
                {"animations", level.animations.size()},
                {"lights", level.data.lights.size()},
                {"splines", level.data.splines.size()},
                {"particle_instances", level.data.particle_instances.size()},
                {"visibility_volumes", level.data.volumes.size()},
                {"navigation_graphs", level.data.graphs.size()},
                {"walk_grids", level.grids.size()},
                {"min", to_json(level.scene.bounds.min)},
                {"max", to_json(level.scene.bounds.max)}};
    if (!level.missing.empty()) result["missing_files"] = level.missing;
    result["instance_types"] = count_types(level.instances.instances, names);
    result["point_types"] = count_types(level.data.points, names);
    result["problems"] = std::move(problems);
    return result;
}

std::string export_level(const Level& level, const Names& names, std::string_view name, bool only_visible, Exporter& out) {
    const auto geometry = map_geometry(level);
    std::unordered_map<std::uint32_t, std::string> pictures;
    for (const auto& t : level.textures.textures) {
        if (t.levels.empty()) continue;
        const auto file = std::format("{}_{:07x}", utf8(t.name), t.id);
        if (auto error = out.write_png(file, t.levels[0]); !error.empty()) return error;
        pictures[t.id] = safe_name(file) + ".png";
    }
    std::string library;
    for (std::size_t i = 0; i < level.textures.materials.size(); ++i) {
        const auto& m = level.textures.materials[i];
        library += std::format("newmtl material_{}\nKd {:.3f} {:.3f} {:.3f}\n", i, (m.color & 255) / 255.f, (m.color >> 8 & 255) / 255.f, (m.color >> 16 & 255) / 255.f);
        if (const auto picture = pictures.find(m.texture); picture != pictures.end()) library += std::format("map_Kd {}\n", picture->second);
        library += '\n';
    }
    const auto stem = std::string(name);
    if (auto error = out.write_text(stem, ".mtl", library); !error.empty()) return error;
    ObjWriter obj;
    for (const auto& i : level.instances.instances) {
        const auto it = geometry.find(i.geometry);
        if (it == geometry.end() || it->second->levels.empty()) continue;
        // Triggers, spawn points and their like are boxes that the game never draws.
        const auto type = names(i.type);
        if (only_visible && (type.starts_with("Trigger") || type.starts_with("AI") || type.starts_with("Oob") || type.starts_with("Enable") || type.ends_with("Spawn") || type == "camerapoint")) continue;
        const Mesh& mesh = it->second->levels[0];
        obj.add(utf8(i.name), mesh, [&](std::size_t slot) { return slot < mesh.material_slots.size() ? std::format("material_{}", mesh.material_slots[slot]) : std::string("none"); }, &i);
    }
    if (auto error = out.write_text(stem, ".obj", std::format("mtllib {}.mtl\n", stem) + obj.text()); !error.empty()) return error;
    for (const auto& grid : level.grids) {
        if (!grid.width || !grid.depth) continue;
        Picture picture{PixelFormat::Rgba8, grid.width, grid.depth, {}, {}};
        for (std::uint32_t z = 0; z < grid.depth; ++z)
            for (std::uint32_t x = 0; x < grid.width; ++x) {
                const auto shade = static_cast<std::uint8_t>(grid.walkable(x, z) ? 255 : 40);
                picture.pixels.insert(picture.pixels.end(), {shade, shade, shade, 255});
            }
        if (auto error = out.write_png(std::format("{}_walk_y{:.0f}", stem, grid.min.y), picture); !error.empty()) return error;
    }
    return {};
}
} // namespace

int main(int argc, char** argv) {
    const Program program{"xmen-level-inspect",
                          "Loads a scene (.zit) with all files that it names, counts its content and checks the references between them.",
                          "FILE.zit|FOLDER...",
                          "write the scene as OBJ with materials and textures, and its walk grids as PNG, to FOLDER",
                          {{"--all-instances", "", "also export triggers, spawn points and other boxes that are never drawn"}}};
    const auto arguments = parse_arguments(program, argc, argv);
    if (!arguments) return arguments.error();
    Arguments files = *arguments;
    if (const auto all = collect_files(arguments->inputs)) {
        files.inputs.clear();
        for (const auto& path : *all) {
            const bool named = std::ranges::find(arguments->inputs, path) != arguments->inputs.end();
            const auto file = named || lower_extension(path) != ".zit" ? Result<MappedFile>(std::unexpected("")) : MappedFile::open(path);
            if (named || (file && identify(file->bytes(), path) == Kind::Scene)) files.inputs.push_back(path); // characters use .zit too
        }
    }
    const bool one_file = files.inputs.size() == 1;
    return for_each_file(files, [&](const fs::path& path, Bytes data) -> Result<json> {
        const auto level = load(path, data);
        if (!level) return std::unexpected(level.error());
        Names names;
        names.add_folder_of(path);
        auto result = summarize(*level, names);
        if (!arguments->export_folder.empty()) {
            Exporter exporter(one_file ? arguments->export_folder : arguments->export_folder / path.parent_path().filename() / path.stem());
            if (auto error = export_level(*level, names, path.stem().string(), !arguments->options.contains("--all-instances"), exporter); !error.empty()) return std::unexpected(error);
            result["exported_files"] = exporter.count();
        }
        return result;
    });
}
